# Alternate authoring-only build for the matching prebuilt RebirthEngineV5
# Win64 Development editor where UBT cannot rebuild SwarmInterface.
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Engine,
    [Parameter(Mandatory)] [string] $Plugin,
    [Parameter(Mandatory)] [string] $VcVars
)
$ErrorActionPreference = 'Stop'
$ed = (Resolve-Path -LiteralPath $Engine).Path
$VcVars = (Resolve-Path -LiteralPath $VcVars).Path
$module = Join-Path $Plugin 'Source\RFProviderEditor'
$lab = Join-Path $Plugin 'Intermediate\Authoring'
$out = Join-Path $Plugin 'Binaries\Win64'
$it = Join-Path $Engine 'Intermediate\Build\Win64\UE4Editor'
$null = New-Item -ItemType Directory $lab
$null = New-Item -ItemType Directory -Path $out -Force
# Match the editor module import libraries and preprocessor defaults for this
# custom toolchain only. Do not use these settings for a game binary.
$deps = (@"
Core CoreUObject Engine UnrealEd AssetRegistry Kismet KismetCompiler BlueprintGraph
Slate SlateCore EditorStyle InputCore Projects ApplicationCore RHI RenderCore Renderer
DeveloperSettings PhysicsCore NetCore MeshDescription EngineSettings ImageWrapper
EngineMessages Json JsonUtilities GameplayTags GraphEditor ClassViewer ToolMenus
AssetTools ContentBrowser SourceControl PropertyEditor AnimationCore Landscape
UnrealEdMessages Serialization MaterialShaderQualitySettings AudioPlatformConfiguration
AudioMixerCore PakFile TraceLog SandboxFile UMG PropertyPath Sequencer WidgetDesigner
FieldNotification AnimationBlueprintEditor SceneOutliner AdvancedPreviewScene
MovieSceneTools UMGEditor AIModule MovieScene MovieSceneTracks CinematicCamera
AudioExtensions NavigationSystem TimeManagement TypedElementFramework ChaosCore Chaos
Voronoi GeometryCore PhysicsUtilities ClothingSystemRuntimeInterface TargetPlatform
TextureCompressor DerivedDataCache MeshUtilities MaterialUtilities
WorkspaceMenuStructure SlateReflector InternationalizationSettings DDC
AutomationController Foliage DesktopPlatform OutputLog MediaAssets MeshBuilder
StaticMeshDescription NiagaraCore Asio BinkMediaPlayer EditorSubsystem
FunctionalTesting MeshUtilitiesCommon MeshMergeUtilities MessageLog
MeshReductionInterface
"@) -split '\s+'
$defines = (@"
WITH_PUSH_MODEL=1 UBT_COMPILED_PLATFORM=Windows UBT_COMPILED_TARGET=Editor WIN32=1
_WIN64=1 UNICODE _UNICODE __UNREAL__ IS_PROGRAM=0 UE_EDITOR=1 WITH_EDITOR=1
WITH_EDITORONLY_DATA=1 WITH_ENGINE=1 WITH_COREUOBJECT=1 WITH_PLUGIN_SUPPORT=1
WITH_APPLICATION_CORE=1 WITH_PERFCOUNTERS=1 WITH_UNREAL_DEVELOPER_TOOLS=1
WITH_UNREAL_TARGET_DEVELOPER_TOOLS=1 WITH_EXTRA_IOSTORE_FEATURES=1 WITH_ACCESSIBILITY=1
WITH_CEF3=1 WITH_LIVE_CODING=1 UE_BUILD_DEVELOPMENT=1 UE_BUILD_SHIPPING=0
UE_BUILD_TEST=0 UE_BUILD_DEBUG=0 UE_BUILD_MINIMAL=0 UE_GAME=0 IS_MONOLITHIC=0
IS_ENGINE_MODULE=0 WITH_HOT_RELOAD=1 USE_STATS_WITHOUT_ENGINE=0 PLATFORM_WINDOWS=1
PLATFORM_MICROSOFT=1 PLATFORM_64BITS=1 WINDOWS_USE_FEATURE_PITCH=0 WINVER=0x0601
_WIN32_WINNT=0x0601 WIN32_LEAN_AND_MEAN NOMINMAX WITH_OGGVORBIS=1 WITH_PHYSX=1
WITH_APEX=1 WITH_NVCLOTH=1 WITH_CHAOS=0 PHYSICS_INTERFACE_PHYSX=1 WITH_PHYSX_COOKING=1
WITH_NAVMESH_SEGMENT_LINKS=1 WITH_RECAST=1 WITH_ICU=1 WITH_FREETYPE=1
WITH_SLATE_DEBUGGING=1 UE_TRACE_ENABLED=1 UNREAL_DEVELOPER_TOOLS=1 UE_ENABLE_ICU=1
UE_BUILD_DEVELOPMENT_WITH_DEBUGGAME=0 WITH_SERVER_CODE=1
UE_MODULE_NAME=RFProviderEditor UE_PLUGIN_NAME=RFProviderEditor
UE_ENABLE_INCLUDE_ORDER_DEPRECATED_IN_5_1=1 RFPROVIDEREDITOR_API=DLLEXPORT NDEBUG
_CRT_SECURE_NO_WARNINGS _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING _SILENCE_ALL_MS_EXT_DEPRECATION_WARNINGS
"@) -split '\s+'
$incs=@($lab,"$ed\Source\Runtime\Net\Core\Public","$ed\Source","$ed\Source\Runtime","$ed\Source\Editor","$ed\Source\Developer")
$all=Get-ChildItem "$ed\Source\Runtime","$ed\Source\Editor","$ed\Source\Developer","$ed\Source\Runtime\Experimental","$ed\Source\Runtime\Online" -Directory -ErrorAction SilentlyContinue
foreach ($d in $deps) {
 $defines+=($d.ToUpperInvariant()+'_API=DLLIMPORT')
 $dirs=$all |Where-Object Name -eq $d
 foreach($dir in $dirs){foreach($sub in 'Public','Classes'){if(Test-Path "$($dir.FullName)\$sub"){$incs+="$($dir.FullName)\$sub"}}}
 if(Test-Path "$it\Inc\$d"){$incs+="$it\Inc\$d"}
}
Set-Content "$lab\defs.h" -Encoding ascii -Value ($defines | ForEach-Object {'#define '+$_.Replace('=',' ')})
Set-Content "$lab\cl.rsp" -Encoding ascii -Value ('/nologo /std:c++17 /permissive- /MD /LD /EHsc /Zc:wchar_t /Zc:__cplusplus /W0 /bigobj /GR- /Od /Zp8 /FI"defs.h"')
Add-Content "$lab\cl.rsp" -Encoding ascii -Value ($incs|ForEach-Object {'/I"'+$_+'"'})
Add-Content "$lab\cl.rsp" -Encoding ascii -Value ('"'+$module+'\RFProviderEditor.cpp" /link /OUT:"'+$out+'\UE4Editor-RFProviderEditor.dll"')
Add-Content "$lab\cl.rsp" -Encoding ascii -Value ($deps|ForEach-Object {if(Test-Path "$it\Development\$_\UE4Editor-$_.lib"){'"'+$it+'\Development\'+$_+'\UE4Editor-'+$_+'.lib"'}})
@"
@echo off
cd /d "%~dp0"
call "$VcVars" >nul
if errorlevel 1 exit /b 1
cl @cl.rsp > result.log 2>&1
"@ |Set-Content -Encoding ascii "$lab\compile.cmd"
@{BuildId=(Get-Content "$ed\Binaries\Win64\UE4Editor.modules" -Raw|ConvertFrom-Json).BuildId;Modules=@{RFProviderEditor='UE4Editor-RFProviderEditor.dll'}} |ConvertTo-Json |Set-Content "$out\UE4Editor.modules" -Encoding ascii

& "$lab\compile.cmd"
if ($LASTEXITCODE) {
    Get-Content "$lab\result.log" -Tail 10
    throw "Could not compile RFProviderEditor. See $lab\result.log"
}

