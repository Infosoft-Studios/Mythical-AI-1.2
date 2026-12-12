@echo off
setlocal EnableExtensions

rem ============================================================
rem Mythical AI - Roblox Studio MCP Launcher
rem ============================================================

title Mythical AI - Roblox MCP

rem Locate Roblox's official MCP launcher.
set "ROBLOX_MCP=%LOCALAPPDATA%\Roblox\mcp.bat"

rem ------------------------------------------------------------
rem Check whether Roblox MCP exists
rem ------------------------------------------------------------

if not exist "%ROBLOX_MCP%" (
    echo.
    echo [MYTHICAL MCP] ERROR
    echo.
    echo Roblox Studio MCP could not be found.
    echo.
    echo Expected:
    echo %ROBLOX_MCP%
    echo.
    echo Make sure Roblox Studio is installed and updated.
    echo Also make sure Studio MCP is enabled.
    echo.
    pause
    exit /b 1
)

rem ------------------------------------------------------------
rem Start connection
rem ------------------------------------------------------------

echo.
echo ================================================
echo                 MYTHICAL AI
echo ================================================
echo.
echo Roblox Studio MCP
echo.
echo [MYTHICAL MCP] Roblox MCP launcher found.
echo [MYTHICAL MCP] Starting MCP bridge...
echo.

rem IMPORTANT:
rem Use CALL because we're launching another .bat file.
rem Without CALL, control would not return here normally.

call "%ROBLOX_MCP%"

set "MCP_EXIT=%ERRORLEVEL%"

rem ------------------------------------------------------------
rem Handle MCP shutdown / failure
rem ------------------------------------------------------------

if not "%MCP_EXIT%"=="0" (
    echo.
    echo [MYTHICAL MCP] Connection closed with an error.
    echo [MYTHICAL MCP] Exit code: %MCP_EXIT%
    echo.
    exit /b %MCP_EXIT%
)

echo.
echo [MYTHICAL MCP] Roblox MCP session ended normally.
echo.

exit /b 0
