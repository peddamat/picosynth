@echo off
rem Double-click me. Installs the build tools in WSL (as root), then builds and tests on the Linux disk.
wsl.exe --cd "%~dp0.." -u root -- bash tools/cutover.sh --install && wsl.exe --cd "%~dp0.." -- bash tools/cutover.sh
if errorlevel 1 (echo. & echo FAILED. Send the output above.) else (echo. & echo OK.)
pause
