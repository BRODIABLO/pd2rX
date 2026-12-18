@echo off
setlocal
if "%~2"=="" (
    echo Usage: build.cmd SDK_INCLUDE_DIR OUTPUT_DIR
    exit /b 2
)
if not exist "%~1\D2RLPlugin\resource.h" exit /b 2
if not exist "%~2" mkdir "%~2" || exit /b 1
set "sdk=%~f1"
pushd "%~2" || exit /b 1
rc /nologo /i "%sdk%" /fo exit.res "%~dp0plugin.rc" || goto failed
cl /nologo /std:c++20 /MT /O2 /W4 /WX /EHsc /LD /I"%sdk%" "%~dp0exit.cpp" exit.res /link /Brepro /OUT:d2rl-ruffneckk-pd2rx-exit-art.dll || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
