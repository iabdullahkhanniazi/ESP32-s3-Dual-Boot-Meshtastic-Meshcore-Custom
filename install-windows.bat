@echo off
cd /d "%~dp0"
where py >nul 2>nul && (py -3 install.py %* & goto end)
where python >nul 2>nul && (python install.py %* & goto end)
echo Python is missing. Install it from https://www.python.org/downloads and run this again.
:end
pause
