@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B -m unittest discover -s tests -v || exit /b 1
call Build.cmd || exit /b 1
echo Automated checks passed. Prototype DLL is in build\Prototype.
exit /b 0
