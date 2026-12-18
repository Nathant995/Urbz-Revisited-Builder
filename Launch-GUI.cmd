@echo off
setlocal
cd /d "%~dp0"
py -3 -I -c "import tkinter,sys;assert sys.version_info >= (3,10)" >nul 2>&1
if errorlevel 1 goto fallback
py -3 -I "%~dp0Builder.py"
goto finish
:fallback
python -I -c "import tkinter,sys;assert sys.version_info >= (3,10)" >nul 2>&1
if errorlevel 1 goto missing
python -I "%~dp0Builder.py"
:finish
if errorlevel 1 pause
exit /b
:missing
echo Install Python 3.10 or newer with Tcl/Tk or run Build.ps1 directly.
pause
exit /b 1
