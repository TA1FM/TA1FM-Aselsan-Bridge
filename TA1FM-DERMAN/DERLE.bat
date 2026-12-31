@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>&1
if errorlevel 1 (
  python -X utf8 -B derle.py
) else (
  py -3 -X utf8 -B derle.py
)
if errorlevel 1 (
 echo Derleme hatasi. Eski dosyalari kullanmayin.
 pause
 exit /b 1
)
echo CIKTI klasoru hazir. Telsize yazma yapilmadi.
pause
