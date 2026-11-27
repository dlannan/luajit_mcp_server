@echo off
setlocal EnableDelayedExpansion

call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64

set TARGET=server_luajit.dll
set DEPLOYDIR=..\bin\
set OUT=.\build

set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Release

set BUILDDIR=.\build\examples\%CONFIG%\
if not exist "%OUT%" mkdir "%OUT%"

cmake -B build
cmake --build build --config %CONFIG%

xcopy %BUILDDIR%server_luajit.dll %DEPLOYDIR%server_luajit.dll /Y
xcopy %BUILDDIR%server_luajit.exp %DEPLOYDIR%server_luajit.exp /Y
xcopy %BUILDDIR%server_luajit.lib %DEPLOYDIR%server_luajit.lib /Y

echo.
echo Built:
echo   %DEPLOYDIR%\%TARGET%
echo.

endlocal
exit