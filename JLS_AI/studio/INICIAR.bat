@echo off
setlocal
cd /d "%~dp0"
title JLShell AI Studio 3.0
where node >nul 2>&1
if errorlevel 1 (
  echo.
  echo ERRO: Node.js nao encontrado.
  echo Instale o Node.js 18+ em https://nodejs.org
  echo.
  pause
  exit /b 1
)
echo.
echo  JLShell AI Studio 3.0 - Ollama Cloud
echo  Nao feche esta janela enquanto usar o chat.
echo  Abrindo no navegador...
echo.
start "" /B powershell -NoProfile -WindowStyle Hidden -Command "Start-Sleep -Seconds 2; Start-Process http://127.0.0.1:3000"
node server.js
if errorlevel 1 (
 echo.
 echo Verifique se a porta 3000 esta ocupada.
)
pause
