@echo off
cd /d "%~dp0"
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
rc /nologo /I ../clock/include flight.rc || exit /b 1
cl /nologo /std:c++20 /EHsc /O2 /MT /W4 /LD /I../clock/include flight.cpp flight.res /link /OUT:cathedral-flight.dll || exit /b 1
dumpbin /exports cathedral-flight.dll
if errorlevel 1 exit /b 1
if /i "%~1"=="test" (
    cl /nologo /std:c++20 /EHsc /O2 /MT /W4 /I../clock/include cathedral_flight_test.cpp || exit /b 1
    cathedral_flight_test.exe || exit /b 1
)
