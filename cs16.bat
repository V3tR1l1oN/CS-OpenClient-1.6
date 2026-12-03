@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if /i "%~1"=="setup" goto setup
if not "%~1"=="" (
    echo Usage: cs16.bat [setup]
    exit /b 2
)

set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
set "BUILDER=%~dp0bin\tools\CS OpenClient 1.6 Builder.exe"
if not exist "%CSC%" (
    echo The .NET Framework C# compiler is missing.
    echo Install .NET Framework 4.8, or run cs16.bat setup in a terminal.
    pause
    exit /b 1
)
if not exist "bin\tools" mkdir "bin\tools"
"%CSC%" /nologo /target:winexe /platform:x64 /codepage:65001 /win32icon:installer\cs16.ico /out:"%BUILDER%" /reference:System.Windows.Forms.dll /reference:System.Drawing.dll tools\SetupBuilder.cs
if errorlevel 1 (
    pause
    exit /b 1
)
start "" "%BUILDER%"
exit /b %ERRORLEVEL%

:setup
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build_setup.ps1"
exit /b %ERRORLEVEL%

