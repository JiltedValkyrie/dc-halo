@echo off
python "%~dp0launcher\launcher.py" %*
if errorlevel 1 pause
