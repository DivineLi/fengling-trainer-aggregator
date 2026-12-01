@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist "dist\原生版\风灵月影聚合器.exe" (
  echo 正在构建原生程序，请稍候…
  call "build.cmd"
  if errorlevel 1 goto failed
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "package.ps1"
  if errorlevel 1 goto failed
)
start "" "dist\原生版\风灵月影聚合器.exe"
exit /b 0
:failed
echo 构建失败，请核对原生构建环境。详细步骤见 README.md。
pause
exit /b 1

