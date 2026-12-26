@echo off
setlocal
set "PY=C:\Users\congb\.workbuddy\binaries\python\envs\default\Scripts\python.exe"
if not exist "%PY%" set "PY=python"
"%PY%" "%~dp0server.py" --open
pause
