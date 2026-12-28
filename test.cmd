@echo off
rem Builds and runs the tests in tests\, side by side. They work in a temporary folder and never touch
rem the real Desktop or settings. Kento may keep running. Name tests to run only those: test.cmd folders
rem Set KENTO_SMALL_DISK to the root of a small spare disk to also run the full-disk tests (they fill it).
setlocal enabledelayedexpansion
cd /d "%~dp0"
if "%~1"=="--one" goto one
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if "%VSTOOLS%"=="" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSTOOLS=%%i"
call "%VSTOOLS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || goto failed
if exist obj\test rmdir /s /q obj\test
mkdir obj\test || goto failed

rem Everything but bar.cpp, which holds the program's start. A test includes the source it tests,
rem so the linker leaves the library's copy of that one out.
set SOURCES=
for %%f in (src\*.cpp) do if /i not "%%~nxf"=="bar.cpp" set "SOURCES=!SOURCES! %%f"
rem The Windows headers still use an older coroutine header, which newer compilers refuse without the _SILENCE setting.
set "FLAGS=/nologo /std:c++17 /utf-8 /EHsc /W3 /Od /MT /DUNICODE /D_UNICODE /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS"
cl %FLAGS% /MP /c /Foobj\test\ %SOURCES% || goto failed
lib /nologo /out:obj\test\kento.lib obj\test\*.obj || goto failed

set "TESTS=%*"
if "%TESTS%"=="" for %%f in (tests\*_test.cpp) do (
    set "NAME=%%~nf"
    set "TESTS=!TESTS! !NAME:_test=!"
)
for %%t in (%TESTS%) do start "" /b cmd /c call "%~f0" --one %%t
:wait
ping -n 2 127.0.0.1 >nul
for %%t in (%TESTS%) do if not exist obj\test\%%t.result goto wait
set FAILED=
for %%t in (%TESTS%) do (
    type obj\test\%%t.log
    set /p RESULT=<obj\test\%%t.result
    if not "!RESULT!"=="passed" set "FAILED=!FAILED! %%t"
)
if not "%FAILED%"=="" (
    echo FAILED:%FAILED%
    goto failed
)
echo All tests passed.
exit /b 0

:failed
exit /b 1

:one
rem Builds and runs one test. Its result file is renamed into place, so it is never seen half written.
set RESULT=failed
mkdir obj\test\%2
cl %FLAGS% /Foobj\test\%2\ /Feobj\test\%2\%2_test.exe tests\%2_test.cpp /link /SUBSYSTEM:CONSOLE obj\test\kento.lib ^
   user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib shlwapi.lib advapi32.lib ^
   wlanapi.lib iphlpapi.lib winhttp.lib powrprof.lib taskschd.lib oleaut32.lib winsqlite3.lib d2d1.lib dwrite.lib windowscodecs.lib windowsapp.lib bcrypt.lib > obj\test\%2.log 2>&1 ^
   && obj\test\%2\%2_test.exe >> obj\test\%2.log 2>&1 && set RESULT=passed
>obj\test\%2.tmp echo %RESULT%
ren obj\test\%2.tmp %2.result
exit /b 0
