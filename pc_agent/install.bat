@echo off
REM Registers "CyberVFD Agent" as a hidden, elevated scheduled task that starts at
REM logon. Double-click this file: it re-launches itself elevated (UAC prompt).
setlocal

REM --- self-elevate ---
net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

cd /d "%~dp0"
set "EXE=%~dp0dist\CyberVfdAgent.exe"
if not exist "%EXE%" (
    echo dist\CyberVfdAgent.exe not found - run publish.bat first.
    echo.
    pause
    exit /b 1
)

REM Console apps flash a window when the scheduler launches them; this tiny VBS
REM launcher starts the agent fully hidden (window style 0).
set "VBS=%~dp0run-hidden.vbs"
> "%VBS%" echo CreateObject("WScript.Shell").Run """%EXE%"" --quiet", 0, False

REM Build the task definition as XML so we can allow it to run on battery (schtasks
REM defaults to AC-only, which would stop it whenever the laptop is unplugged).
set "XML=%TEMP%\cybervfd_task.xml"
(
echo ^<?xml version="1.0"?^>
echo ^<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task"^>
echo   ^<RegistrationInfo^>^<Description^>CyberVFD system-monitor agent^</Description^>^</RegistrationInfo^>
echo   ^<Triggers^>^<LogonTrigger^>^<Enabled^>true^</Enabled^>^</LogonTrigger^>^</Triggers^>
echo   ^<Principals^>^<Principal id="Author"^>
echo     ^<UserId^>%USERDOMAIN%\%USERNAME%^</UserId^>
echo     ^<LogonType^>InteractiveToken^</LogonType^>
echo     ^<RunLevel^>HighestAvailable^</RunLevel^>
echo   ^</Principal^>^</Principals^>
echo   ^<Settings^>
echo     ^<MultipleInstancesPolicy^>IgnoreNew^</MultipleInstancesPolicy^>
echo     ^<DisallowStartIfOnBatteries^>false^</DisallowStartIfOnBatteries^>
echo     ^<StopIfGoingOnBatteries^>false^</StopIfGoingOnBatteries^>
echo     ^<StartWhenAvailable^>true^</StartWhenAvailable^>
echo     ^<ExecutionTimeLimit^>PT0S^</ExecutionTimeLimit^>
echo     ^<Enabled^>true^</Enabled^>
echo     ^<RestartOnFailure^>^<Interval^>PT1M^</Interval^>^<Count^>999^</Count^>^</RestartOnFailure^>
echo   ^</Settings^>
echo   ^<Actions Context="Author"^>
echo     ^<Exec^>^<Command^>wscript.exe^</Command^>^<Arguments^>"%VBS%"^</Arguments^>^</Exec^>
echo   ^</Actions^>
echo ^</Task^>
) > "%XML%"

schtasks /Create /TN "CyberVFD Agent" /XML "%XML%" /F
del "%XML%" >nul 2>&1

echo.
echo Starting the agent now...
schtasks /Run /TN "CyberVFD Agent"
echo.
echo Done. The agent will start hidden at every logon. Remove with uninstall.bat.
echo.
pause
