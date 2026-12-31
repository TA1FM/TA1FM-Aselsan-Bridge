@echo off
setlocal
cd /d "%~dp0disasm\sim"
set "FW=../../CIKTI/TA1FM-DERMAN_V0-42_STABLE.HEX"
node test_derman.js "%FW%" || goto hata
node test_tx.js "%FW%" || goto hata
echo Testler tamamlandi.
pause
exit /b 0
:hata
echo Test basarisiz. Node.js ve HEX dosyasini kontrol edin.
pause
exit /b 1
