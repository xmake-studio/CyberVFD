@echo off
REM Removes the "CyberVFD Agent" scheduled task and stops any running instance.
REM Double-click: it re-launches itself elevated (UAC prompt).
setlocal

net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

schtasks /End /TN "CyberVFD Agent" >nul 2>&1
schtasks /Delete /TN "CyberVFD Agent" /F
taskkill /F /IM CyberVfdAgent.exe >nul 2>&1

echo.
echo Removed scheduled task "CyberVFD Agent".
echo.
pause
