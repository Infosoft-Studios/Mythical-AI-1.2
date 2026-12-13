@echo off
setlocal EnableExtensions EnableDelayedExpansion

if /I "%~1"=="--stdio" goto MCP_STDIO

title Mythical AI - Roblox MCP Watchdog

rem ============================================================
rem Mythical AI
rem Roblox Studio MCP Watchdog
rem
rem Checks the Roblox Studio process every 3 minutes.
rem Starts Roblox's official MCP launcher when Studio is present.
rem ============================================================


rem ============================================================
rem CONFIG
rem ============================================================

set "CHECK_INTERVAL=180"

set "ROBLOX_MCP=%LOCALAPPDATA%\Roblox\mcp.bat"

set "STUDIO_PROCESS=RobloxStudioBeta.exe"

set "MCP_STARTED=0"

goto WATCHDOG

:MCP_STDIO
set "ROBLOX_MCP_SERVER=%~dp0..\..\roblox_mcp.exe"

if not exist "%ROBLOX_MCP_SERVER%" (
    >&2 echo [Mythical Roblox MCP] roblox_mcp.exe was not found.
    exit /b 1
)

"%ROBLOX_MCP_SERVER%"
exit /b %ERRORLEVEL%

:WATCHDOG

rem ============================================================
rem HEADER
rem ============================================================

cls

echo ============================================================
echo                    MYTHICAL AI
echo ============================================================
echo.
echo Roblox Studio MCP Watchdog
echo.
echo Check interval: 3 minutes
echo.


rem ============================================================
rem CHECK ROBLOX MCP INSTALLATION
rem ============================================================

if not exist "%ROBLOX_MCP%" (

    echo [MCP] ERROR
    echo.
    echo Roblox Studio MCP launcher was not found.
    echo.
    echo Expected location:
    echo %ROBLOX_MCP%
    echo.
    echo Update Roblox Studio and make sure the Studio MCP
    echo functionality is available.
    echo.

    pause

    exit /b 1
)


echo [MCP] Roblox MCP launcher found.
echo [MCP] %ROBLOX_MCP%
echo.


rem ============================================================
rem WATCH LOOP
rem ============================================================

:WATCH


rem ------------------------------------------------------------
rem CHECK ROBLOX STUDIO PROCESS
rem ------------------------------------------------------------

tasklist /FI "IMAGENAME eq %STUDIO_PROCESS%" 2>NUL ^
    | find /I "%STUDIO_PROCESS%" >NUL


if errorlevel 1 (

    rem --------------------------------------------------------
    rem STUDIO NOT RUNNING
    rem --------------------------------------------------------

    echo [%TIME%] [STUDIO] No active Roblox Studio session found.


    if "!MCP_STARTED!"=="1" (

        echo [%TIME%] [MCP] Studio session disappeared.
        echo [%TIME%] [MCP] Waiting for Studio to return.

        set "MCP_STARTED=0"

    )


    goto WAIT_INTERVAL
)


rem ============================================================
rem STUDIO FOUND
rem ============================================================

echo [%TIME%] [STUDIO] Roblox Studio session detected.


rem ============================================================
rem START MCP IF NEEDED
rem ============================================================

if "!MCP_STARTED!"=="0" (

    echo [%TIME%] [MCP] Starting Roblox Studio MCP...
    echo.


    rem --------------------------------------------------------
    rem IMPORTANT:
    rem
    rem The official Roblox Studio MCP speaks over stdio.
    rem Therefore we launch it as its own process here.
    rem --------------------------------------------------------

    start "Mythical Roblox MCP" ^
        cmd.exe /c ^
        ""%ROBLOX_MCP%""


    if errorlevel 1 (

        echo [%TIME%] [MCP] Failed to launch Roblox MCP.

        set "MCP_STARTED=0"

    ) else (

        echo [%TIME%] [MCP] MCP launcher started.
        echo [%TIME%] [MCP] Waiting for Studio/client handshake.

        set "MCP_STARTED=1"

    )

) else (

    echo [%TIME%] [MCP] MCP launcher was already started by Mythical.

)


rem ============================================================
rem WAIT
rem ============================================================

:WAIT_INTERVAL

echo.
echo [%TIME%] [WATCHDOG] Rechecking Studio in 3 minutes...
echo.


timeout /t %CHECK_INTERVAL% /nobreak >NUL


goto WATCH
