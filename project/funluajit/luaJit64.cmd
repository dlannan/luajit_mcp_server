@echo off
setlocal EnableDelayedExpansion

set SAMPLE=%~1
if "%SAMPLE%"=="" set SAMPLE=sample01

bin\Windows\x64\luajit.exe byt3d\byt3d_simple.lua %SAMPLE%