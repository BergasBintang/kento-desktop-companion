@echo off
rem Builds bin\Kento.exe with the Microsoft C++ compiler (Visual Studio Build Tools).
rem Set VSTOOLS if they are installed somewhere else. Exit Kento before rebuilding.
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if "%VSTOOLS%"=="" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSTOOLS=%%i"
call "%VSTOOLS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || goto failed
if not exist bin mkdir bin
if not exist obj mkdir obj
rc /nologo /i fonts /fo obj\resources.res src\resources.rc || goto failed
rem The Windows headers still use an older coroutine header, which newer compilers refuse without the _SILENCE setting.
cl /nologo /std:c++17 /utf-8 /EHsc /W3 /O1 /GL /MT /MP /DUNICODE /D_UNICODE /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS /Foobj\ /Febin\Kento.exe ^
   src\*.cpp obj\resources.res ^
   /link /SUBSYSTEM:WINDOWS /LTCG ^
   user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib shlwapi.lib advapi32.lib ^
   wlanapi.lib iphlpapi.lib winhttp.lib powrprof.lib taskschd.lib oleaut32.lib winsqlite3.lib d2d1.lib dwrite.lib windowscodecs.lib windowsapp.lib bcrypt.lib || goto failed
rc /nologo /fo obj\popup-helper.res helper\popup-helper.rc || goto failed
cl /nologo /std:c++17 /utf-8 /W3 /O1 /MT /DUNICODE /D_UNICODE /Foobj\ /Febin\KentoHelper.exe helper\popup-helper.cpp obj\popup-helper.res /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib || goto failed
exit /b 0

:failed
exit /b 1
