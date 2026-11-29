@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File E:\X68_DEV\scripts\x68.ps1 "export PATH=/mingw64/bin:/usr/bin:$PATH; cd /e/X68_DEV/projects/mandel-win11 && make && make check"
if errorlevel 1 (
  echo Build failed.
  pause
  exit /b 1
)
echo Built: %~dp0mandel-win11.exe
