@echo off
setlocal
cd /d "%~dp0"

rem ---- make sure we are in the firmware project ----
if not exist "platformio.ini" goto wrongplace
if not exist "src\main.cpp" goto wrongplace
if not exist "_ble_toggle\src\ble_sync.cpp" goto missing

echo Adding the Bluetooth on/off switch to Settings...
echo.

rem ---- warn if you edited these files since the update zip ----
set CHANGED=0
call :check ble_sync.cpp 166DB07927FFC0AC2F0EC6D2F265A741B6D2F34097A81C236877EFE3F94581DA
call :check ble_sync.h CDA61AF0898AD612AEF4BC321728A99C7BA25B0A50D7352F1D09F89C43C45F90
call :check settings_ui.cpp D0A4DA1FD60C4BA93C149B091ED7B07DAFC28FBBC250B9973B7C1F5776E0B01C

if "%CHANGED%"=="1" goto askoverwrite
goto install

:askoverwrite
echo.
echo The files listed above are different from the ones I started from.
echo Your old versions are saved in the backup folder, but they will be replaced.
choice /c YN /m "Install anyway"
if errorlevel 2 goto cancel

:install
set "BK=backup_before_ble_toggle"
if not exist "%BK%" mkdir "%BK%"
for %%F in (ble_sync.cpp ble_sync.h settings_ui.cpp) do (
  if exist "src\%%F" copy /y "src\%%F" "%BK%\%%F" >nul
  copy /y "_ble_toggle\src\%%F" "src\%%F" >nul
)
echo.
echo Done. Build and upload from PlatformIO, then open Settings and choose Bluetooth.
echo Your old files are in %BK%. You can delete the _ble_toggle folder and this file now.
pause
exit /b 0

:check
set "GOT="
for /f "delims=" %%H in ('powershell -NoProfile -Command "(Get-FileHash -Algorithm SHA256 -LiteralPath 'src\%~1').Hash" 2^>nul') do set "GOT=%%H"
if /i not "%GOT%"=="%~2" (
  echo   differs: src\%~1
  set CHANGED=1
)
exit /b 0

:wrongplace
echo Put this file and the _ble_toggle folder in your firmware project folder,
echo the one that contains platformio.ini and the src folder, then run it again.
pause
exit /b 1

:missing
echo The _ble_toggle folder is missing. Unzip everything, keeping apply.bat and _ble_toggle together.
pause
exit /b 1

:cancel
echo Cancelled. Nothing was changed.
pause
exit /b 1
