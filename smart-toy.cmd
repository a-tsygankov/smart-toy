@echo off
rem One command for the models, the simulators, the tests and the deployment.
rem Usage: .\smart-toy help        Guide: docs\commands.md
setlocal
where node >nul 2>nul
if errorlevel 1 (
  echo smart-toy needs Node.js 22.19 or newer. Install it with: winget install OpenJS.NodeJS.LTS 1>&2
  exit /b 1
)
node "%~dp0cli\bin.mjs" %*
exit /b %errorlevel%
