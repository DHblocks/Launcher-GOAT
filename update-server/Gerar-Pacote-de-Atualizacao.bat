@echo off
setlocal
pushd "%~dp0.."

set "CMAKE_EXE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
if not exist "%CMAKE_EXE%" (
    set "CMAKE_EXE="
    for /f "delims=" %%I in ('where.exe cmake.exe 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%I"
)
if not defined CMAKE_EXE (
    echo CMake nao foi encontrado. Instale/configure o CMake usado pelo projeto.
    goto :failed
)

echo Configurando a build Release...
"%CMAKE_EXE%" --preset qt-mingw-release
if errorlevel 1 goto :failed

echo Compilando o Goat Launcher...
"%CMAKE_EXE%" --build --preset qt-mingw-release
if errorlevel 1 goto :failed

where.exe python.exe >nul 2>nul
if errorlevel 1 (
    where.exe py.exe >nul 2>nul
    if errorlevel 1 (
        echo Python nao foi encontrado. Instale Python 3 para empacotar a atualizacao.
        goto :failed
    )
    py -3 "%~dp0publish_release.py"
) else (
    python "%~dp0publish_release.py"
)
if errorlevel 1 goto :failed

echo.
echo Pacote pronto em "%~dp0releases".
echo Envie update.json e GoatLauncher-<versao>.zip como assets da Release estavel no GitHub.
pause
popd
exit /b 0

:failed
echo.
echo A geracao do pacote falhou. Leia a mensagem acima e corrija o problema.
pause
popd
exit /b 1
