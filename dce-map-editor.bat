@echo off
rem dce-map-editor: Halo DC map, gameplay and cutscene editor (UE5-style viewport). Needs: python -m pip install PySide6-Essentials PyOpenGL numpy pillow
cd /d "%~dp0"
set "PY="
where py >nul 2>nul && set "PY=py -3"
if not defined PY (where python >nul 2>nul && set "PY=python")
if not defined PY (
  echo Python 3 was not found. Install it from https://www.python.org/downloads/ and tick "Add python.exe to PATH".
  pause
  exit /b 1
)
%PY% -c "import PySide6, numpy, PIL" >nul 2>nul
if errorlevel 1 (
  echo dce-map-editor needs a few Python packages. Install them with:
  echo.
  echo     python -m pip install PySide6-Essentials PyOpenGL numpy pillow
  echo.
  pause
  exit /b 1
)
%PY% -m tools.mapeditor %*
if errorlevel 1 pause
