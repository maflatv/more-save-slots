@echo off
rem Builds dinput8.dll (x86 proxy) for the vanilla game.
rem   build.bat           release build in bin\ (the one the installer embeds)
rem   build.bat instalar  test build (MSS_TEST) in bin\test\, copied to the vanilla test copy (isaac_vanilla)
setlocal
set "ROOT=%~dp0"
set "VS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools"
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
set "OUT=%ROOT%bin"
set "OBJ=%ROOT%build"
set "DEF="
if /i "%~1"=="instalar" (
  set "OUT=%ROOT%bin\test"
  set "OBJ=%ROOT%build\test"
  set "DEF=/DMSS_TEST"
)
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /c /O2 /MD /EHs /std:c++17 /utf-8 /W3 /DNOMINMAX %DEF% /Fo"%OBJ%\proxy.obj" "%ROOT%src\proxy.cpp" || exit /b 1
link /nologo /DLL /DEF:"%ROOT%src\dinput8.def" /OUT:"%OUT%\dinput8.dll" "%OBJ%\proxy.obj" user32.lib gdi32.lib opengl32.lib gdiplus.lib shlwapi.lib ole32.lib || exit /b 1
echo Built: %OUT%\dinput8.dll
if /i "%~1"=="instalar" (
  copy /y "%OUT%\dinput8.dll" "%ROOT%..\..\..\isaac_vanilla\dinput8.dll" >nul || exit /b 1
  echo Installed in isaac_vanilla\dinput8.dll
)
endlocal
