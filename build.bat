@echo off
setlocal EnableExtensions

rem defaults
set CONFIG=Release
set ACTION=Build
set NOPAUSE=0

:parse
if "%~1"=="" goto :parsed
if /i "%~1"=="Release"    ( set CONFIG=Release  & shift & goto :parse )
if /i "%~1"=="Debug"      ( set CONFIG=Debug    & shift & goto :parse )
if /i "%~1"=="Build"      ( set ACTION=Build    & shift & goto :parse )
if /i "%~1"=="Rebuild"    ( set ACTION=Rebuild  & shift & goto :parse )
if /i "%~1"=="Clean"      ( set ACTION=Clean    & shift & goto :parse )
if /i "%~1"=="--no-pause" ( set NOPAUSE=1       & shift & goto :parse )
if /i "%~1"=="--help"     goto :help

echo Unknown argument: %~1
echo.
set RESULT=2
goto :help_end

:parsed
set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" (
  echo vswhere.exe not found. Install Visual Studio or Build Tools.
  set RESULT=3
  goto :done
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.Component.MSBuild -property installationPath`) do set VSPATH=%%i
if not defined VSPATH ( echo No MSVC toolset found. & set RESULT=3 & goto :done )
set MSBUILD=%VSPATH%\MSBuild\Current\Bin\MSBuild.exe

if not exist build\logs mkdir build\logs

"%MSBUILD%" "%~dp0camra.sln" /m /t:%ACTION% /p:Configuration=%CONFIG% /p:Platform=x64 /nologo /verbosity:minimal /fl "/flp:logfile=build\logs\%CONFIG%.log;verbosity=normal"
set RESULT=%ERRORLEVEL%

if /i not "%ACTION%"=="Clean" if "%RESULT%"=="0" (
  if not exist "dist\%CONFIG%\camra.exe" (
    echo Build reported success but %CONFIG%\camra.exe is missing.
    set RESULT=4
  )
)

:done
 if "%NOPAUSE%"=="0" pause
 exit /b %RESULT%

:help
echo Usage: build.bat [Release^|Debug] [Build^|Rebuild^|Clean] [--no-pause]
echo   build.bat                  Build Release
echo   build.bat Debug            Build Debug
echo   build.bat Release Rebuild  Rebuild Release
echo   build.bat Release Clean    Clean Release
echo   build.bat --help
echo.
echo Exit codes: 0 ok, 2 bad argument, 3 toolchain missing, 4 output missing
:help_end
goto :done
