@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
title TA1FM Aselsan Bridge - BIN
set "LOG=%CD%\derleme.log"
set "OUT=%CD%\BIN"
set "CLI="
set "VER="
set "OPT="
set "STAGE="
set "RC=1"
set "STARTED=%TIME%"
> "%LOG%" echo TA1FM Aselsan Bridge - %DATE% %TIME%
if not exist "AselsanBridge.ino" goto missing
if not exist "src\bridge_version.h" goto missing
for /f "tokens=1,2,3" %%A in (src\bridge_version.h) do if "%%A"=="#define" if "%%B"=="IGATE_SURUM" set "VER=%%~C"
if not defined VER goto missing
set "TAG=%VER%"
for /f "tokens=1,* delims=-" %%A in ("%VER%") do if not "%%B"=="" set "TAG=%%B"
set "BASE=TA1FM_Aselsan_%TAG%"
for /f "delims=" %%I in ('where arduino-cli.exe 2^>nul') do if not defined CLI set "CLI=%%I"
if not defined CLI if exist "%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" set "CLI=%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI if exist "%LocalAppData%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" set "CLI=%LocalAppData%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI goto nocli
set "TMPDIR=%LOCALAPPDATA%\TA1FM\BridgeBuild"
if not exist "%TMPDIR%" mkdir "%TMPDIR%"
if not exist "%TMPDIR%" goto ioerr
set "TEMP=%TMPDIR%"
set "TMP=%TMPDIR%"
set "NEW=%TMPDIR%\out-%RANDOM%-%RANDOM%"
mkdir "%NEW%" || goto ioerr
set "STAGE=%NEW%"
if /i "%~1"=="temiz" set "OPT=--clean"
if /i "%~1"=="--clean" set "OPT=--clean"
echo TA1FM Aselsan Bridge %VER% - ESP32 Dev Module - Minimal SPIFFS
if defined OPT echo Temiz derleme basladi...
if not defined OPT echo Onbellekli derleme basladi...
echo Baslangic: %STARTED%
echo Surum: %VER% >> "%LOG%"
"%CLI%" version >> "%LOG%" 2>&1
"%CLI%" compile %OPT% --verbose --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs --output-dir "%STAGE%" "%CD%" >> "%LOG%" 2>&1
if errorlevel 1 goto compileerr
findstr /i /c:"Sketch uses" /c:"Global variables" "%LOG%"
set "APP=%STAGE%\AselsanBridge.ino.bin"
set "MERGE=%STAGE%\AselsanBridge.ino.merged.bin"
if not exist "%APP%" goto nofiles
if not exist "%MERGE%" goto nofiles
for %%F in ("%APP%") do set "APPBYTES=%%~zF"
for %%F in ("%MERGE%") do set "MERGEBYTES=%%~zF"
if %APPBYTES% LEQ 0 goto nofiles
if %APPBYTES% GTR 1966080 goto nofiles
if %MERGEBYTES% LEQ %APPBYTES% goto nofiles
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%" goto ioerr
set "OTA=%OUT%\%BASE%_OTA.bin"
set "FULL=%OUT%\%BASE%_merged.bin"
copy /b /y "%APP%" "%OTA%.tmp" >nul || goto ioerr
copy /b /y "%MERGE%" "%FULL%.tmp" >nul || goto ioerr
fc /b "%APP%" "%OTA%.tmp" >nul || goto ioerr
fc /b "%MERGE%" "%FULL%.tmp" >nul || goto ioerr
move /y "%OTA%.tmp" "%OTA%" >nul || goto ioerr
move /y "%FULL%.tmp" "%FULL%" >nul || goto ioerr
echo.
echo BASARILI - %VER%
echo OTA     %APPBYTES% bayt - "%OTA%"
echo MERGED  %MERGEBYTES% bayt - "%FULL%"
>> "%LOG%" echo OK: %BASE%_OTA.bin %APPBYTES% / %BASE%_merged.bin %MERGEBYTES%
set "RC=0"
goto done
:missing
echo AselsanBridge.ino veya src\bridge_version.h icindeki IGATE_SURUM bulunamadi.
goto done
:nocli
echo Arduino CLI bulunamadi. Arduino IDE kurulumunu kontrol edin.
goto done
:compileerr
echo Derleme basarisiz. Ayrintilar derleme.log dosyasinda.
findstr /i /c:"error:" /c:"exit status" "%LOG%"
goto done
:nofiles
echo OTA veya merged dosyasi eksik ya da boyut gecersiz.
dir /b "%STAGE%\*.bin" >> "%LOG%" 2>&1
goto done
:ioerr
echo Dosya islemi basarisiz. Klasor izinlerini ve acik BIN dosyalarini kontrol edin.
:done
if defined STAGE if exist "%STAGE%" rmdir /s /q "%STAGE%"
if not "%RC%"=="0" echo HATA - BIN klasorundeki eski dosyalari bu derleme icin kullanmayin.
echo Bitis: %TIME% - Karta yukleme yapilmadi.
>> "%LOG%" echo Bitis: %TIME% Sonuc: %RC%
pause
exit /b %RC%
