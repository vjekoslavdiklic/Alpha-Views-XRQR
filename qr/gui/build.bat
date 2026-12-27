@echo off
rem Builds "Equipment Tracker.exe" into the kit folder, with the .NET Framework compiler that comes with Windows.
setlocal
cd /d "%~dp0"
set CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe
"%CSC%" /nologo /optimize+ /target:winexe /platform:anycpu /win32icon:tracker.ico /out:"..\..\kit\Equipment Tracker.exe" /r:System.Windows.Forms.dll /r:System.Drawing.dll EquipmentTracker.cs Model.cs
exit /b %ERRORLEVEL%
