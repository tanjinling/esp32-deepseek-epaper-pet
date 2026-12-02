@echo off
setlocal
chcp 65001 >nul
set "PYTHONIOENCODING=utf-8"
set "PYTHONUTF8=1"
set "PATH=C:\Program Files\Git\cmd;%PATH%"
set "PIO=%USERPROFILE%\.platformio\penv\Scripts\platformio.exe"
if not exist "%PIO%" (
    echo pioarduino was not found.
    pause
    exit /b 1
)
git --version
if errorlevel 1 (
    echo Git for Windows was not found.
    pause
    exit /b 1
)
cd /d "%~dp0"
"%PIO%" run --environment esp32-s3-cam --target upload %*
set "RESULT=%ERRORLEVEL%"
pause
exit /b %RESULT%
