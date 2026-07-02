@echo off
REM Builds the CyberVFD agent into .\dist as a single framework-dependent .exe.
REM No administrator rights needed. Run this once (and after any code change).
cd /d "%~dp0"

dotnet publish -c Release -r win-x64 --self-contained false ^
    -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true ^
    -o dist

echo.
if exist "%~dp0dist\CyberVfdAgent.exe" (
    echo Published to: %~dp0dist\CyberVfdAgent.exe
    echo Run it as administrator, or run install.bat to auto-start it at logon.
) else (
    echo Build failed - see messages above.
)
echo.
pause
