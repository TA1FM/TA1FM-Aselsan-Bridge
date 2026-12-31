@echo off
setlocal
where py >nul 2>&1
if errorlevel 1 (
 python -X utf8 -B "%~dp0yedek_kontrol.py" "%~f1"
) else (
 py -3 -X utf8 -B "%~dp0yedek_kontrol.py" "%~f1"
)
set "RC=%ERRORLEVEL%"
pause
exit /b %RC%
