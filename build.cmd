@echo off
setlocal
cd /d "%~dp0"
if not "%~1"=="" set "OPENRAC_SDK=%~1"
if not defined OPENRAC_SDK set "OPENRAC_SDK=%CD%\.sdk\openrac-mod-sdk-1.42.1"
if not exist "%OPENRAC_SDK%\cmake\OpenRACModConfig.cmake" (
    echo Set OPENRAC_SDK to your unpacked SDK 1.42.1 folder or pass its path to build.cmd.
    exit /b 1
)
cmake -S . -B build -A x64 -DOPENRAC_SDK="%OPENRAC_SDK%"
if errorlevel 1 exit /b 1
cmake --build build --config Release
if errorlevel 1 exit /b 1
python "%OPENRAC_SDK%\tools\package_mod.py" build/package/early_bolt_multiplier -o dist
if errorlevel 1 exit /b 1
endlocal
