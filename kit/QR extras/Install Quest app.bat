@echo off
rem Installs Equipment QR Tracker on the Quest over USB and opens it. Shows the real error if it fails.
setlocal
set "APK=%~dp0EquipmentQRTracker.apk"
set "ADB="
for %%P in ("%ProgramFiles%\Meta VR Developer Hub\resources\bin\adb.exe" "%LOCALAPPDATA%\Programs\Meta VR Developer Hub\resources\bin\adb.exe" "%ProgramFiles%\Meta Quest Developer Hub\resources\bin\adb.exe" "%LOCALAPPDATA%\Programs\Meta Quest Developer Hub\resources\bin\adb.exe" "%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe" "%APPDATA%\SideQuest\platform-tools\adb.exe") do if not defined ADB if exist %%P set "ADB=%%~P"
if not defined ADB for /f "delims=" %%P in ('where adb 2^>nul') do if not defined ADB set "ADB=%%P"
if not defined ADB (
  echo Could not find adb. Drag adb.exe into this window and press Enter.
  set /p "ADB=adb.exe: "
)
set "ADB=%ADB:"=%"
echo Using %ADB%
echo.
echo Connected devices. Yours must end with "device".
echo If it says "unauthorized", put the headset on and allow USB debugging.
"%ADB%" devices
echo Installing...
"%ADB%" -d install -r -g "%APK%"
if errorlevel 1 (
  echo.
  echo NOT INSTALLED. Copy the text above.
  echo If it says UPDATE_INCOMPATIBLE, run this, then try again:
  echo   "%ADB%" -d uninstall local.avxr.qr
  goto end
)
echo.
echo Installed. Opening it in the headset...
"%ADB%" -d shell am start -n local.avxr.qr/.MainActivity
:end
echo.
pause
