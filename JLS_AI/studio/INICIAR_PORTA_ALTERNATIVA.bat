@echo off
setlocal
cd /d "%~dp0"
set PORT=3300
title JLShell AI Studio 3.0 - Porta 3300
where node >nul 2>&1
if errorlevel 1 (
 echo Node.js nao encontrado. Instale em https://nodejs.org
 pause
 exit /b 1
)
start "" /B powershell -NoProfile -WindowStyle Hidden -Command "Start-Sleep -Seconds 2; Start-Process http://127.0.0.1:3300"
node server.js
pause
