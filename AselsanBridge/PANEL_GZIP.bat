@echo off
cd /d "%~dp0"
where py >nul 2>&1
if errorlevel 1 (python tools\web2h.py) else (py -3 tools\web2h.py)
if errorlevel 1 echo Python 3 ve tools klasorunu kontrol edin.
pause
