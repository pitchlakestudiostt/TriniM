@echo off
rem -------------------------------------------------------------------------
rem  TriniM server bootstrap.
rem  Place this file in the same folder as trinim-server.exe and server.cfg,
rem  then double-click or invoke from a terminal.
rem -------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

if not exist "trinim-server.exe" (
  echo [trinim] trinim-server.exe not found next to start.bat. Did the ZIP extract fully?
  pause
  exit /b 1
)

if not exist "server.cfg" (
  if exist "server.cfg.example" (
    echo [trinim] server.cfg not found — copying server.cfg.example as a starting point.
    copy /y "server.cfg.example" "server.cfg" > nul
  ) else (
    echo [trinim] server.cfg missing. Create one or restore server.cfg.example.
    pause
    exit /b 1
  )
)

echo [trinim] starting server...
"trinim-server.exe" +exec server.cfg
set EC=%errorlevel%

if %EC% neq 0 (
  echo.
  echo [trinim] server exited with code %EC%. Scroll up for the log.
  pause
)

exit /b %EC%
