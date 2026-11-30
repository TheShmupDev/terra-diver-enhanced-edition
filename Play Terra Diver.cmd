@echo off
setlocal
cd /d "%~dp0"
python port.py play %*
if errorlevel 1 pause
