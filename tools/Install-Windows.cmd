@echo off
cd /d "%~dp0"
py -3 -I install.py %*
if errorlevel 1 echo If Python 3 is unavailable, follow the manual steps in START-HERE.html.
pause
