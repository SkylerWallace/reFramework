"""Fast, offline checks for unintended dependencies on other mod loaders."""

import json
import os
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
BRIDGE = ("bridges", "ue4ss")
GENERATED = {".git", ".vs", "build", "out", "__pycache__"}

# Match dependency declarations, not comments, diagnostics, or runtime detection.
NATIVE = re.compile(
    r'^[ \t]*#\s*(?:include\s*[<"]|pragma\s+comment\s*\(\s*lib\s*,\s*")'
    r'[^">\n]*(?:ue4ss|CppUserModBase\.hpp)',
    re.IGNORECASE | re.MULTILINE,
)
CMAKE = re.compile(
    r"^[ \t]*(?:find_package|find_library|target_link_libraries|link_libraries|"
    r"target_include_directories|include_directories)\s*\([^)]*\b(?:re-)?ue4ss\b",
    re.IGNORECASE | re.MULTILINE,
)
BUILD_SCRIPT = re.compile(
    r"^[ \t]*(?!(?:rem\b|::|#)).*?\bue4ss\.lib\b",
    re.IGNORECASE | re.MULTILINE,
)
MSBUILD = re.compile(
    r"<(?:AdditionalDependencies|AdditionalIncludeDirectories|ProjectReference|Import)\b"
    r"[^<]*ue4ss",
    re.IGNORECASE,
)


def dependency_rule(relative_path: Path):
    parts = tuple(part.lower() for part in relative_path.parts)
    if parts[:2] == BRIDGE:
        return None

    suffix = relative_path.suffix.lower()
    if suffix in {".h", ".hpp", ".hh", ".hxx", ".inl", ".c", ".cc", ".cpp", ".cxx", ".ixx"}:
        return NATIVE
    if parts[-1] == "cmakelists.txt" or suffix == ".cmake":
        return CMAKE
    if suffix in {".cmd", ".bat", ".ps1"}:
        return BUILD_SCRIPT
    if suffix in {".vcxproj", ".props", ".targets"}:
        return MSBUILD
    return None


# The independent host must be able to refer to legacy package names.
# Only build dependencies and required startup providers violate the gate.
LOADERS = r"(?:FF7RML|ReunionModLoader|FFVIIHook|GameInstanceLoader)"
INSTANCE = re.compile(
    r"^\s*GameInstanceClass\s*=\s*[^;\n]*/FF7RML/", re.IGNORECASE | re.MULTILINE
)


def requires_loader(path: Path, source: str) -> bool:
    if path.suffix.lower() in {".uplugin", ".uproject"}:
        return any(
            re.fullmatch(LOADERS, plugin["Name"], re.IGNORECASE)
            and plugin.get("Enabled", True) and not plugin.get("Optional", False)
            for plugin in json.loads(source).get("Plugins", [])
        )
    if path.suffix.lower() == ".ini":
        return bool(INSTANCE.search(source))
    rule = dependency_rule(path)
    if rule is None:
        return False
    pattern = rule.pattern.replace("ue4ss", LOADERS).replace(r"|CppUserModBase\.hpp", "")
    return bool(re.search(pattern, source, rule.flags))


class DependencyRuleTests(unittest.TestCase):
    def test_reunion_gate_distinguishes_use_from_detection(self):
        for file, source in [
            ("src/core.cpp", '#include "FF7RML/Provider.h"'),
            ("Build.cmd", "link FFVIIHook.lib"),
            ("CMakeLists.txt", "find_package(GameInstanceLoader REQUIRED)"),
            ("Engine.ini", "GameInstanceClass=/FF7RML/BP_Instance.BP_Instance_C"),
            ("Core.uplugin", '{"Plugins":[{"Name":"FF7RML","Enabled":true}]}'),
        ]:
            with self.subTest(file=file):
                self.assertTrue(requires_loader(Path(file), source))
        self.assertFalse(requires_loader(Path("src/core.cpp"), 'Detect(L"/FF7RML/Classes");'))
        self.assertFalse(requires_loader(Path("Core.uplugin"),
                                         '{"Plugins":[{"Name":"FF7RML","Optional":true}]}'))

    def test_rejects_direct_dependencies(self):
        cases = [
            ("include/api.h", "#include <UE4SS/UE4SS.hpp>"),
            ("src/mod.cpp", '#include "Mod/CppUserModBase.hpp"'),
            ("src/mod.cpp", '#pragma comment(lib, "UE4SS.lib")'),
            ("CMakeLists.txt", "find_package(UE4SS REQUIRED)"),
            ("cmake/core.cmake", "target_link_libraries(core PRIVATE\n  UE4SS::UE4SS)"),
            ("Build.cmd", "link /DLL framework.obj UE4SS.lib"),
            ("core.vcxproj", "<AdditionalDependencies>UE4SS.lib</AdditionalDependencies>"),
        ]
        for path, declaration in cases:
            with self.subTest(path=path, declaration=declaration):
                self.assertRegex(declaration, dependency_rule(Path(path)))

    def test_allows_optional_bridge_and_runtime_detection(self):
        self.assertIsNone(dependency_rule(Path("bridges/ue4ss/mod.cpp")))
        self.assertIsNone(dependency_rule(Path("bridges/ue4ss/CMakeLists.txt")))
        self.assertNotRegex('GetModuleHandleW(L"UE4SS.dll");', NATIVE)
        self.assertNotRegex('// #include "UE4SS.hpp"', NATIVE)
        self.assertNotRegex('#include <windows.h> // optional UE4SS detection', NATIVE)
        self.assertNotRegex("if(EXISTS bridges/ue4ss)\nadd_subdirectory(bridges/ue4ss)\nendif()", CMAKE)


def project_files():
    for folder, directories, names in os.walk(ROOT):
        directories[:] = [name for name in directories if name.lower() not in GENERATED]
        for name in names:
            yield Path(folder) / name


class StandaloneTests(unittest.TestCase):
    def test_no_required_reunion_or_bootstrap_loader(self):
        for path in project_files():
            relative = path.relative_to(ROOT)
            if not dependency_rule(relative) and path.suffix.lower() not in {".ini", ".uplugin", ".uproject"}:
                continue
            with self.subTest(file=relative):
                self.assertFalse(requires_loader(relative, path.read_text(encoding="utf-8-sig")))

    def test_no_direct_ue4ss_dependency_outside_bridge(self):
        checked = 0
        errors = []
        for path in project_files():
            relative = path.relative_to(ROOT)
            rule = dependency_rule(relative)
            if rule is None:
                continue
            checked += 1
            source = path.read_text(encoding="utf-8-sig")
            for match in rule.finditer(source):
                line = source.count("\n", 0, match.start()) + 1
                errors.append(f"{relative}:{line}")

        self.assertGreater(checked, 0, "Expected standalone native sources and build declarations")
        self.assertTrue((ROOT / "Build.cmd").is_file(), "Standalone build entry point missing")
        if errors:
            self.fail("Move direct UE4SS dependencies into bridges/ue4ss/:\n" + "\n".join(errors))
