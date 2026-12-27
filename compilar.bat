@echo off
rem Compila a MockNFe.sln, em x64\Release ou x64\Debug: compilar.bat [Release ou Debug]
rem Na primeira vez, o vcpkg baixa e compila as bibliotecas.
setlocal
cd /d "%~dp0"
set "CONFIGURACAO=%~1"
if not defined CONFIGURACAO set "CONFIGURACAO=Release"
if not exist "%LOCALAPPDATA%\vcpkg\vcpkg.user.targets" (
    echo O vcpkg nao esta integrado ao Visual Studio. Rode uma vez: vcpkg integrate install
    exit /b 1
)
set "MSBUILD="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -version [17.0^,18.0^) -requires Microsoft.Component.MSBuild -find MSBuild\Current\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD (
    echo Nao achei o MSBuild do Visual Studio 2022.
    exit /b 1
)
"%MSBUILD%" MockNFe.sln /p:Configuration=%CONFIGURACAO% /p:Platform=x64 /m /v:m /nologo || exit /b 1
echo.
echo Pronto: x64\%CONFIGURACAO%\MockNFe.exe
