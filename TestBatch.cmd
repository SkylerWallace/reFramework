@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B -m unittest discover -s tests -v || exit /b 1
call Build.cmd %1 || exit /b 1
echo Automated checks passed. Player DLL is in build\DllOnly.
exit /b 0
