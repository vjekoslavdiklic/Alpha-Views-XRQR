@echo off
rem Opens the folder where the model files go
if not exist "%LOCALAPPDATA%\AlphaViewsXR" mkdir "%LOCALAPPDATA%\AlphaViewsXR"
explorer "%LOCALAPPDATA%\AlphaViewsXR"
