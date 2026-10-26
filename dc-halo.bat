@echo off
rem Halo: DCE launcher. Double-click: opens the window. In a terminal: dc-halo.bat status | setup | doctor | install | build | run
set "PY="
rem Run each candidate: the Microsoft Store stub and a py launcher with no Python 3 are on PATH but fail here.
py -3 -c "import sys" >nul 2>nul && set "PY=py -3"
if not defined PY python -c "import sys; sys.exit(sys.version_info[0] < 3)" >nul 2>nul && set "PY=python"
if not defined PY (
  echo Python 3 was not found. Install it from https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^),
  echo then double-click this file again.
  pause
  exit /b 1
)
%PY% "%~dp0launcher\launcher.py" %*
if errorlevel 1 pause
