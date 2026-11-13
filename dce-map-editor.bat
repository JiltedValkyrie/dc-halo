@echo off
rem dce-map-editor: Halo DC map, gameplay and cutscene editor (UE5-style viewport).
rem #317 first start: a missing Python package (PySide6-Essentials, PyOpenGL, numpy, pillow) is offered ONCE as one pip install, then the editor starts.
setlocal
cd /d "%~dp0"
set "PY="
rem (call: so a stand-in py.bat in the test returns here; harmless for the real py.exe) Run each candidate: the Microsoft Store stub and a py launcher with no Python 3 are on PATH but fail here.
call py -3 -c "import sys" >nul 2>nul && set "PY=py -3"
if not defined PY call python -c "import sys; sys.exit(sys.version_info[0] < 3)" >nul 2>nul && set "PY=python"
if not defined PY (
  echo Python 3 was not found. Run dc-halo.bat first ^(it offers to install Python 3.12 or newer^), or install it from https://www.python.org/downloads/
  echo ^(tick "Add python.exe to PATH"^), then double-click this file again.
  pause
  exit /b 1
)
call %PY% -c "import PySide6, OpenGL, numpy, PIL" >nul 2>nul
if not errorlevel 1 goto have_packages
echo dce-map-editor needs a few Python packages: PySide6-Essentials, PyOpenGL, numpy and pillow.
set "ANS="
set /p "ANS=Install them now with pip (python -m pip install PySide6-Essentials PyOpenGL numpy pillow)? [Y/N] "
if /i not "%ANS%"=="Y" goto no_packages
call %PY% -m pip install PySide6-Essentials PyOpenGL numpy pillow
call %PY% -c "import PySide6, OpenGL, numpy, PIL" >nul 2>nul
if not errorlevel 1 goto have_packages
echo The packages could not be installed. Install them by hand with:
echo.
echo     python -m pip install PySide6-Essentials PyOpenGL numpy pillow
echo.
pause
exit /b 1
:no_packages
echo Not installed. dce-map-editor cannot start without them; double-click this file again when you want them.
pause
exit /b 1
:have_packages
call %PY% -m tools.mapeditor %*
if errorlevel 1 pause
