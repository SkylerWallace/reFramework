@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
cd build || exit /b 1
set "FLAGS=/nologo /std:c++17 /EHsc /O2 /MT /W4 /I..\third_party\rebirth_addr /I..\src"
cl %FLAGS% /c ..\third_party\rebirth_addr\rebirth_addr.cpp || exit /b 1
cl %FLAGS% ..\tests\InspectBuild.cpp ..\src\Discovery.cpp ..\src\KeyDiscovery.cpp rebirth_addr.obj /Fe:InspectBuild.exe || exit /b 1
cl %FLAGS% ..\tests\RegistrationTests.cpp ..\src\Registration.cpp /Fe:RegistrationTests.exe || exit /b 1
RegistrationTests.exe || exit /b 1
call :versionResource || exit /b 1
cl %FLAGS% /LD reFramework.res ..\src\Bootstrap.cpp ..\src\Observer.cpp ..\src\Registration.cpp Discovery.obj rebirth_addr.obj /link /OUT:D3DCompiler_43.dll || exit /b 1
cl /nologo /O2 /MT /W3 /c ..\third_party\puff\puff.c || exit /b 1
cl %FLAGS% /c ..\src\ArchiveIntegrity.cpp ..\src\BlueprintConfig.cpp ..\src\BlueprintData.cpp ..\src\BlueprintGraph.cpp ..\src\Blueprints.cpp ..\src\Controls.cpp ..\src\Runtime.cpp ..\src\Ini.cpp ..\src\Layouts.cpp ..\src\AutoArchives.cpp ..\src\Profiles.cpp ..\src\Libraries.cpp ..\src\Picker.cpp ..\src\LibraryPage.cpp ..\src\UpdateClient.cpp ..\src\Vortex.cpp ..\src\Plan.cpp ..\src\Compatibility.cpp ..\src\LegacyDiscovery.cpp ..\src\LegacyDatabase.cpp ..\src\LegacyAdapter.cpp ..\src\Manager.cpp ..\src\ArchiveService.cpp ..\src\Archives.cpp ..\src\Restart.cpp ..\src\Startup.cpp ..\src\StartupLoadout.cpp ..\src\StartupReport.cpp || exit /b 1
cl %FLAGS% /c ..\src\ManagedMerge.cpp ..\tools\CookedTable.cpp ..\tools\CookedArchive.cpp ..\tools\CookedHash.cpp || exit /b 1
set "MANAGEMENT=ArchiveIntegrity.obj puff.obj BlueprintConfig.obj BlueprintData.obj BlueprintGraph.obj Blueprints.obj ManagedMerge.obj CookedTable.obj CookedArchive.obj CookedHash.obj Controls.obj Runtime.obj Ini.obj Layouts.obj AutoArchives.obj Profiles.obj Libraries.obj Picker.obj LibraryPage.obj UpdateClient.obj Vortex.obj Plan.obj Compatibility.obj LegacyDiscovery.obj LegacyDatabase.obj LegacyAdapter.obj Manager.obj ArchiveService.obj Archives.obj Restart.obj Startup.obj StartupLoadout.obj StartupReport.obj user32.lib shell32.lib"
cl %FLAGS% ..\tools\AuthorCheck.cpp %MANAGEMENT% CheckerVersion.res windowsapp.lib /Fe:reFrameworkCheck.exe || exit /b 1
powershell.exe -NoProfile -File ..\tools\DllVersion.ps1 -Verify reFrameworkCheck.exe || exit /b 1
cl %FLAGS% ..\tools\BlueprintExport.cpp BlueprintData.obj CookedHash.obj /Fe:reFrameworkBlueprintExport.exe || exit /b 1
cl %FLAGS% ..\tests\BlueprintDataTests.cpp BlueprintData.obj /Fe:BlueprintDataTests.exe || exit /b 1
BlueprintDataTests.exe || exit /b 1
cl %FLAGS% ..\tests\CommandLookupTests.cpp /Fe:CommandLookupTests.exe || exit /b 1
CommandLookupTests.exe || exit /b 1
cl %FLAGS% ..\tests\PartyInputTests.cpp /Fe:PartyInputTests.exe || exit /b 1
PartyInputTests.exe || exit /b 1
cl %FLAGS% ..\tests\LiveSettingsTests.cpp user32.lib /Fe:LiveSettingsTests.exe || exit /b 1
LiveSettingsTests.exe || exit /b 1
cl %FLAGS% ..\src\Host.cpp %MANAGEMENT% HostVersion.res windowsapp.lib /Fe:reFrameworkHost.exe || exit /b 1
powershell.exe -NoProfile -File ..\tools\DllVersion.ps1 -Verify reFrameworkHost.exe || exit /b 1
cl %FLAGS% /LD ..\examples\Pulse\Pulse.cpp /link /OUT:reFrameworkPlugin.dll || exit /b 1
if not exist ArchiveObserver mkdir ArchiveObserver
cl %FLAGS% /LD ..\tests\DualClient.cpp /link /OUT:DualClient.dll || exit /b 1
rc.exe /nologo /fo EmbeddedClient.res ..\tests\EmbeddedClient.rc || exit /b 1
cl %FLAGS% /LD ..\tests\DualClient.cpp EmbeddedClient.res /link /OUT:EmbeddedClient.dll || exit /b 1
cl %FLAGS% /LD ..\examples\ArchiveObserver\ArchiveObserver.cpp /link /OUT:ArchiveObserver\reFrameworkPlugin.dll || exit /b 1
set "CONTROL_TEST=ControlTests-%RANDOM%-%RANDOM%"
mkdir "%CONTROL_TEST%" || exit /b 1
rem The tests and any child processes must never read the player's profiles.
set "LOCALAPPDATA=%TEMP%\reFramework-%CONTROL_TEST%"
mkdir "%LOCALAPPDATA%" || exit /b 1
powershell.exe -NoProfile -File ..\tests\AuthorCheck.ps1 -Directory "%CONTROL_TEST%\Author" || exit /b 1
cl %FLAGS% ..\tests\ControlTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%CONTROL_TEST%\ControlTests.exe" || exit /b 1
pushd "%CONTROL_TEST%" || exit /b 1
ControlTests.exe ..\..\examples\SampleMod\settings.json || exit /b 1
popd
set "INTEGRATION=%CONTROL_TEST%\End\Binaries\Win64"
mkdir "%INTEGRATION%" || exit /b 1
cl %FLAGS% ..\tests\IntegrationTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%INTEGRATION%\IntegrationTests.exe" || exit /b 1
"%INTEGRATION%\IntegrationTests.exe" ..\examples || exit /b 1
set "INTEGRITY_TEST=%CONTROL_TEST%\Integrity\End\Binaries\Win64"
mkdir "%INTEGRITY_TEST%" || exit /b 1
cl %FLAGS% ..\tests\IntegrityTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%INTEGRITY_TEST%\IntegrityTests.exe" || exit /b 1
"%INTEGRITY_TEST%\IntegrityTests.exe" || exit /b 1
set "ARCHIVE_TEST=%CONTROL_TEST%\Lifecycle\End\Binaries\Win64"
mkdir "%ARCHIVE_TEST%" || exit /b 1
cl %FLAGS% ..\tests\ArchiveTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%ARCHIVE_TEST%\ArchiveTests.exe" || exit /b 1
"%ARCHIVE_TEST%\ArchiveTests.exe" ..\examples || exit /b 1
set "SETUP_TEST=%CONTROL_TEST%\Setup\End\Binaries\Win64"
mkdir "%SETUP_TEST%" || exit /b 1
copy /y "%ARCHIVE_TEST%\ArchiveTests.exe" "%SETUP_TEST%\" >nul || exit /b 1
"%SETUP_TEST%\ArchiveTests.exe" setup || exit /b 1
"%SETUP_TEST%\ArchiveTests.exe" updated || exit /b 1
"%SETUP_TEST%\ArchiveTests.exe" disabled || exit /b 1
"%SETUP_TEST%\ArchiveTests.exe" relocated || exit /b 1
"%SETUP_TEST%\ArchiveTests.exe" reenabled || exit /b 1
cl %FLAGS% ..\tools\DataMerge.cpp CookedTable.obj CookedArchive.obj CookedHash.obj /Fe:reFrameworkMerge.exe || exit /b 1
set "COOKED_TEST=%CONTROL_TEST%\Managed\End\Binaries\Win64"
mkdir "%COOKED_TEST%" || exit /b 1
cl %FLAGS% ..\tests\CookedTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%COOKED_TEST%\CookedTests.exe" || exit /b 1
"%COOKED_TEST%\CookedTests.exe" "%CONTROL_TEST%\Cooked" || exit /b 1
powershell.exe -NoProfile -File ..\tests\DataMerge.ps1 -Directory "%CONTROL_TEST%\Merge" || exit /b 1
set "REUNION_TEST=%CONTROL_TEST%\Reunion\End\Binaries\Win64"
mkdir "%REUNION_TEST%" || exit /b 1
cl %FLAGS% ..\tests\ReunionTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%REUNION_TEST%\ReunionTests.exe" || exit /b 1
"%REUNION_TEST%\ReunionTests.exe" || exit /b 1
set "BP_TEST=%CONTROL_TEST%\Blueprint\End\Binaries\Win64"
mkdir "%BP_TEST%" || exit /b 1
cl %FLAGS% ..\tests\BlueprintTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%BP_TEST%\BlueprintTests.exe" || exit /b 1
"%BP_TEST%\BlueprintTests.exe" || exit /b 1
cl %FLAGS% ..\tests\BlueprintConfigTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%BP_TEST%\BlueprintConfigTests.exe" || exit /b 1
"%BP_TEST%\BlueprintConfigTests.exe" || exit /b 1
set "COMPAT_TEST=%CONTROL_TEST%\Compatibility\End\Binaries\Win64"
mkdir "%COMPAT_TEST%" || exit /b 1
cl %FLAGS% /LD ..\tests\LegacyExample.cpp /link /OUT:LegacyExample.asi || exit /b 1
cl %FLAGS% ..\tests\CompatibilityTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%COMPAT_TEST%\CompatibilityTests.exe" || exit /b 1
"%COMPAT_TEST%\CompatibilityTests.exe" || exit /b 1
set "PRELOADED_TEST=%CONTROL_TEST%\Preloaded\End\Binaries\Win64"
mkdir "%PRELOADED_TEST%" || exit /b 1
copy /y "%COMPAT_TEST%\CompatibilityTests.exe" "%PRELOADED_TEST%\" >nul || exit /b 1
"%PRELOADED_TEST%\CompatibilityTests.exe" preloaded || exit /b 1
set "LEGACY_TEST=%CONTROL_TEST%\Legacy\End\Binaries\Win64"
mkdir "%LEGACY_TEST%" || exit /b 1
cl %FLAGS% ..\tests\LegacyDiscoveryTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%LEGACY_TEST%\LegacyDiscoveryTests.exe" || exit /b 1
"%LEGACY_TEST%\LegacyDiscoveryTests.exe" || exit /b 1
set "VORTEX_TEST=%CONTROL_TEST%\Vortex\Game\End\Binaries\Win64"
mkdir "%VORTEX_TEST%" || exit /b 1
cl %FLAGS% ..\tests\VortexTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%VORTEX_TEST%\VortexTests.exe" || exit /b 1
"%VORTEX_TEST%\VortexTests.exe" || exit /b 1
set "ENDMODS_TEST=%CONTROL_TEST%\EndMods\Vortex\Game\End\Binaries\Win64"
mkdir "%ENDMODS_TEST%" || exit /b 1
copy /y "%VORTEX_TEST%\VortexTests.exe" "%ENDMODS_TEST%\" >nul || exit /b 1
"%ENDMODS_TEST%\VortexTests.exe" --end-mods || exit /b 1
set "EMBEDDED_TEST=%CONTROL_TEST%\Embedded\Vortex\Game\End\Binaries\Win64"
mkdir "%EMBEDDED_TEST%" || exit /b 1
copy /y "%VORTEX_TEST%\VortexTests.exe" "%EMBEDDED_TEST%\" >nul || exit /b 1
"%EMBEDDED_TEST%\VortexTests.exe" --embedded || exit /b 1
set "ADAPTER_TEST=%CONTROL_TEST%\Adapter\End\Binaries\Win64"
mkdir "%ADAPTER_TEST%" || exit /b 1
cl %FLAGS% /LD /FI..\tests\ExampleTrace.h ..\tests\LegacyExample.cpp /link /OUT:AdapterCounter.dll || exit /b 1
cl %FLAGS% ..\tests\LegacyAdapterTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%ADAPTER_TEST%\LegacyAdapterTests.exe" || exit /b 1
"%ADAPTER_TEST%\LegacyAdapterTests.exe" || exit /b 1
cl %FLAGS% /LD ..\tests\FailedStart.cpp /link /OUT:FailedStart.dll || exit /b 1
set "MANAGER_TEST=%CONTROL_TEST%\Management\End\Binaries\Win64"
mkdir "%MANAGER_TEST%" || exit /b 1
cl %FLAGS% ..\tests\ManagerTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%MANAGER_TEST%\ManagerTests.exe" || exit /b 1
set "RECOVERY_TEST=%CONTROL_TEST%\Recovery\End\Binaries\Win64"
mkdir "%RECOVERY_TEST%" || exit /b 1
copy /y "%MANAGER_TEST%\ManagerTests.exe" "%RECOVERY_TEST%\" >nul || exit /b 1
"%RECOVERY_TEST%\ManagerTests.exe" ..\examples recovery || exit /b 1
mkdir "%CONTROL_TEST%\Observer" || exit /b 1
cl %FLAGS% ..\tests\ObserverTests.cpp ..\src\Observer.cpp rebirth_addr.obj /Fe:"%CONTROL_TEST%\Observer\ff7rebirth_.exe" || exit /b 1
"%CONTROL_TEST%\Observer\ff7rebirth_.exe" || exit /b 1
set "HOST_TEST=%CONTROL_TEST%\Companion\End\Binaries\Win64"
mkdir "%HOST_TEST%\Delayed" || exit /b 1
cl %FLAGS% ..\tests\CompanionTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%HOST_TEST%\ff7rebirth_.exe" || exit /b 1
copy /y "%HOST_TEST%\ff7rebirth_.exe" "%HOST_TEST%\Delayed\Parent.exe" >nul || exit /b 1
copy /y "%HOST_TEST%\ff7rebirth_.exe" "%HOST_TEST%\Delayed\reFrameworkHost.exe" >nul || exit /b 1
"%HOST_TEST%\Delayed\Parent.exe" delayed || exit /b 1
copy /y reFrameworkHost.exe "%HOST_TEST%\" >nul || exit /b 1
"%HOST_TEST%\ff7rebirth_.exe" matched || exit /b 1
set "STARTUP_TEST=%CONTROL_TEST%\Startup\End\Binaries\Win64"
mkdir "%STARTUP_TEST%" || exit /b 1
cl %FLAGS% /LD ..\tests\AbortStartup.cpp /link /OUT:AbortStartup.dll || exit /b 1
cl %FLAGS% ..\tests\StartupTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%STARTUP_TEST%\StartupTests.exe" || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" clean || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" offline || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" skipped || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" blocked || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" abort
if not "%errorlevel%"=="3" exit /b 1
"%STARTUP_TEST%\StartupTests.exe" missing || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" safe || exit /b 1
"%STARTUP_TEST%\StartupTests.exe" restore || exit /b 1
"%MANAGER_TEST%\ManagerTests.exe" ..\examples || exit /b 1
"%MANAGER_TEST%\ManagerTests.exe" ..\examples restart || exit /b 1
echo changed>>"%MANAGER_TEST%\reFramework\Mods\Pulse\reFrameworkPlugin.dll"
"%MANAGER_TEST%\ManagerTests.exe" ..\examples restart changed || exit /b 1
set "LIBRARY_TEST=%CONTROL_TEST%\Library\Game\End\Binaries\Win64"
mkdir "%LIBRARY_TEST%" || exit /b 1
cl %FLAGS% ..\tests\LibraryTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%LIBRARY_TEST%\LibraryTests.exe" || exit /b 1
"%LIBRARY_TEST%\LibraryTests.exe" ..\examples || exit /b 1
"%LIBRARY_TEST%\LibraryTests.exe" ..\examples restart check || exit /b 1
set "LOADOUT_TEST=%CONTROL_TEST%\Loadouts\Game\End\Binaries\Win64"
mkdir "%LOADOUT_TEST%" || exit /b 1
cl %FLAGS% ..\tests\LoadoutTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%LOADOUT_TEST%\LoadoutTests.exe" || exit /b 1
"%LOADOUT_TEST%\LoadoutTests.exe" ..\examples || exit /b 1
set "PROFILE_TEST=%CONTROL_TEST%\Profiles\Game\End\Binaries\Win64"
mkdir "%PROFILE_TEST%" || exit /b 1
cl %FLAGS% ..\tests\ProfileTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%PROFILE_TEST%\ProfileTests.exe" || exit /b 1
"%PROFILE_TEST%\ProfileTests.exe" || exit /b 1
set "SHORT_TEST=%CONTROL_TEST%\Short\Game\End\Binaries\Win64"
mkdir "%SHORT_TEST%" || exit /b 1
cl %FLAGS% ..\tests\ManifestTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%SHORT_TEST%\ManifestTests.exe" || exit /b 1
"%SHORT_TEST%\ManifestTests.exe" ..\examples || exit /b 1
set "AUTO_TEST=%CONTROL_TEST%\Auto\Game\End\Binaries\Win64"
mkdir "%AUTO_TEST%" || exit /b 1
cl %FLAGS% ..\tests\AutoArchiveTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%AUTO_TEST%\AutoArchiveTests.exe" || exit /b 1
"%AUTO_TEST%\AutoArchiveTests.exe" || exit /b 1
cl %FLAGS% ..\tests\LiveReadTests.cpp /Fe:LiveReadTests.exe || exit /b 1
LiveReadTests.exe || exit /b 1
cl %FLAGS% ..\tests\MenuTests.cpp ..\src\Menu.cpp ..\src\MenuTools.cpp ..\src\Editor.cpp Plan.obj /Fe:MenuTests.exe || exit /b 1
MenuTests.exe || exit /b 1
if not exist Prototype mkdir Prototype
set "RUI=..\third_party\RebirthUI"
set "UIFLAGS=/I%RUI%\include /I%RUI%\src /DRF_SHARED_LISTS /DRUI_LIB_MAJOR=1 /DRUI_LIB_MINOR=3 /DRUI_LIB_PATCH=2"
cl %FLAGS% %UIFLAGS% /c %RUI%\src\rui_*.cpp || exit /b 1
rem Link only the objects for current sources. A deleted or renamed unit
rem can otherwise survive a successful incremental build.
(for %%S in ("%RUI%\src\rui_*.cpp") do @echo %%~nS.obj) > RebirthUI.rsp
if errorlevel 1 exit /b 1
lib /nologo /OUT:EmbeddedRebirthUI.lib @RebirthUI.rsp || exit /b 1
cl %FLAGS% %UIFLAGS% ..\tests\NativeUITests.cpp /Fe:NativeUITests.exe || exit /b 1
NativeUITests.exe || exit /b 1
cl %FLAGS% %UIFLAGS% ..\tests\SharedListsTests.cpp ..\src\SharedLists.cpp /Fe:SharedListsTests.exe || exit /b 1
SharedListsTests.exe || exit /b 1
cl %FLAGS% ..\tests\RetroFitsTests.cpp /Fe:RetroFitsTests.exe || exit /b 1
RetroFitsTests.exe || exit /b 1
if not exist SharedLists mkdir SharedLists
cl %FLAGS% %UIFLAGS% /LD ..\examples\SharedLists\SharedLists.cpp /link /OUT:SharedLists\reFrameworkPlugin.dll || exit /b 1
if not exist Equipment mkdir Equipment
cl %FLAGS% %UIFLAGS% /LD ..\examples\Equipment\Equipment.cpp /link /OUT:Equipment\reFrameworkPlugin.dll || exit /b 1
call :compileProxy "Prototype" || exit /b 1
"%INTEGRATION%\IntegrationTests.exe" ..\examples Prototype\D3DCompiler_43.dll || exit /b 1
rem Compile examples using only the standalone public header. Traced builds are for tests.
if not exist SdkSamples mkdir SdkSamples
copy /y ..\sdk\reFramework.hpp SdkSamples\reFramework.hpp >nul || exit /b 1
cl %FLAGS% /ISdkSamples /LD ..\examples\OptionalClient\OptionalClient.cpp /link /OUT:SdkSamples\OptionalClient.asi || exit /b 1
cl %FLAGS% /ISdkSamples /LD ..\examples\LiveClient\LiveClient.cpp /link /OUT:SdkSamples\LiveClient.dll || exit /b 1
cl %FLAGS% /ISdkSamples /FI..\tests\ExampleTrace.h /LD ..\examples\OptionalClient\OptionalClient.cpp /link /OUT:SdkSamples\plugin.asi || exit /b 1
cl %FLAGS% /ISdkSamples /FI..\tests\ExampleTrace.h /LD ..\examples\LiveClient\LiveClient.cpp /link /OUT:SdkSamples\reFrameworkPlugin.dll || exit /b 1
set "CPP_TEST=%CONTROL_TEST%\CppSdk\End\Binaries\Win64"
mkdir "%CPP_TEST%" || exit /b 1
cl %FLAGS% ..\tests\CppSdkTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%CPP_TEST%\CppSdkTests.exe" || exit /b 1
"%CPP_TEST%\CppSdkTests.exe" ..\examples Prototype\D3DCompiler_43.dll || exit /b 1
rem Capture dependencies of the tested release binaries while the VS tools are on PATH.
dumpbin /nologo /dependents Prototype\D3DCompiler_43.dll > D3DCompiler_43.dll.imports || exit /b 1
dumpbin /nologo /dependents reFrameworkHost.exe > reFrameworkHost.exe.imports || exit /b 1
dumpbin /nologo /dependents reFrameworkCheck.exe > reFrameworkCheck.exe.imports || exit /b 1
:dllOnly
if not exist DllOnly mkdir DllOnly
set "FLAGS=%FLAGS% /DRF_DLL_ONLY"
set "MANAGEMENT=%MANAGEMENT:Restart.obj=GameRestart.obj% CompilerChain.obj"
cl %FLAGS% /c ..\src\CompilerChain.cpp ..\src\GameRestart.cpp ..\src\Startup.cpp ..\src\AutoArchives.cpp ..\src\Libraries.cpp ..\src\Picker.cpp ..\src\Compatibility.cpp ..\src\Manager.cpp ..\src\Archives.cpp ..\src\StartupReport.cpp || exit /b 1
set "DIRECT=%CONTROL_TEST%\Direct\End\Binaries\Win64"
mkdir "%DIRECT%" || exit /b 1
cl %FLAGS% ..\tests\DllOnlyTests.cpp %MANAGEMENT% windowsapp.lib /Fe:"%DIRECT%\DllOnlyTests.exe" || exit /b 1
"%DIRECT%\DllOnlyTests.exe" || exit /b 1
cl %FLAGS% ..\tests\RestartHandoff.cpp GameRestart.obj user32.lib /Fe:"%DIRECT%\ff7rebirth_.exe" || exit /b 1
"%DIRECT%\ff7rebirth_.exe" "argument with spaces" || exit /b 1
call :compileProxy "DllOnly" || exit /b 1
cl %FLAGS% /LD ..\tests\CompilerProxy.cpp /link /OUT:CompilerProxy.dll || exit /b 1
cl %FLAGS% ..\tests\CompilerChainTests.cpp ..\src\Bootstrap.cpp %MANAGEMENT% windowsapp.lib /Fe:CompilerChainTests.exe || exit /b 1
for %%C in (absent valid safe unapproved changed extra wrong self preloaded) do (
    mkdir "%CONTROL_TEST%\Chain-%%C\End\Binaries\Win64" || exit /b 1
    copy /y CompilerChainTests.exe "%CONTROL_TEST%\Chain-%%C\End\Binaries\Win64\" >nul || exit /b 1
    "%CONTROL_TEST%\Chain-%%C\End\Binaries\Win64\CompilerChainTests.exe" %%C || exit /b 1
)
"%INTEGRATION%\IntegrationTests.exe" ..\examples DllOnly\D3DCompiler_43.dll || exit /b 1
dumpbin /nologo /dependents DllOnly\D3DCompiler_43.dll > DllOnly\D3DCompiler_43.dll.imports || exit /b 1
if defined RF_UPDATE_CONFIG (
    if not exist Updater mkdir Updater
    call :compileUpdater "Updater" "%RF_UPDATE_CONFIG%" || exit /b 1
    dumpbin /nologo /dependents Updater\reFrameworkUpdater.exe > Updater\reFrameworkUpdater.exe.imports || exit /b 1
)
if /i "%~1"=="--rehearse-updates" goto rehearse
exit /b 0

:compileUpdater
rc.exe /nologo /i . /d RF_UPDATER /fo UpdaterVersion.res ..\src\reFramework.rc || exit /b 1
cl %FLAGS% /FI"%~2" ..\src\UpdateHost.cpp %MANAGEMENT% UpdaterVersion.res windowsapp.lib /Fe:"%~1\reFrameworkUpdater.exe" || exit /b 1
powershell.exe -NoProfile -File ..\tools\DllVersion.ps1 -Verify "%~1\reFrameworkUpdater.exe" || exit /b 1
exit /b 0

:compileProxy
cl %FLAGS% %UIFLAGS% /DREFRAMEWORK_MCM /LD reFramework.res ..\src\SharedLists.cpp ..\src\LiveSettings.cpp ..\src\BlueprintActor.cpp ..\src\NativeUI.cpp ..\src\ArchiveRoutes.cpp EmbeddedRebirthUI.lib ..\src\Bootstrap.cpp ..\src\Observer.cpp ..\src\Registration.cpp ..\src\Widgets.cpp ..\src\Menu.cpp ..\src\MenuTools.cpp ..\src\MenuKeys.cpp ..\src\Editor.cpp ..\src\StartupMenu.cpp %MANAGEMENT% KeyDiscovery.obj Discovery.obj rebirth_addr.obj windowsapp.lib /link /OUT:"%~1\D3DCompiler_43.dll" || exit /b 1
powershell.exe -NoProfile -File ..\tools\DllVersion.ps1 -Verify "%~1\D3DCompiler_43.dll" || exit /b 1
exit /b 0

:versionResource
powershell.exe -NoProfile -File ..\tools\DllVersion.ps1 || exit /b 1
rc.exe /nologo /i . /fo reFramework.res ..\src\reFramework.rc || exit /b 1
rc.exe /nologo /i . /d RF_HOST /fo HostVersion.res ..\src\reFramework.rc || exit /b 1
rc.exe /nologo /i . /d RF_CHECKER /fo CheckerVersion.res ..\src\reFramework.rc || exit /b 1
exit /b 0

:rehearse
rem Test keys, the offline updater, and the fixture DLLs stay in an isolated lab.
setlocal
set "LAB=UpdateLab-%RANDOM%-%RANDOM%"
mkdir "%LAB%" || exit /b 1
node ..\tools\update.cjs key "%LAB%\lab.pem" || exit /b 1
cl %FLAGS% ..\tests\UpdateGame.cpp %MANAGEMENT% windowsapp.lib /Fe:"%LAB%\ff7rebirth_.exe" || exit /b 1
node ..\tools\update.cjs lab "%LAB%\lab.pem.pub" 1.0.0 "%CD%\%LAB%\config.h" || exit /b 1
call :compileUpdater "%LAB%" "%CD%\%LAB%\config.h" || exit /b 1
for %%v in (1.0.0 1.0.1) do (
    mkdir "%LAB%\%%v" || exit /b 1
    set "RF_FILE_VERSION=%%v"
    call :versionResource || exit /b 1
    call :compileProxy "%LAB%\%%v" || exit /b 1
)
python -B ..\tests\rehearse_update.py "%LAB%" || exit /b 1
node ..\tests\vortex_update.cjs "%LAB%" || exit /b 1
echo Signed update tests passed in %LAB%.
exit /b 0
