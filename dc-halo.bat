@echo off
rem Halo: DCE launcher. Double-click: opens the window. In a terminal: dc-halo.bat status | setup | doctor | install | build | run
rem #317 first start: no Python 3 -> offers winget (Python 3.12, this user only); no dc-halo.exe -> makes it (tools/build_launcher_exe.py), then starts it.
setlocal
set "PY="
rem Run each candidate: the Microsoft Store stub and a py launcher with no Python 3 are on PATH but fail here.
rem Python 3.12 or newer (the bake and the build venv run on 3.12): an older one gets the same winget offer.
py -3 -c "import sys; sys.exit(sys.version_info < (3, 12))" >nul 2>nul && set "PY=py -3"
if not defined PY python -c "import sys; sys.exit(sys.version_info < (3, 12))" >nul 2>nul && set "PY=python"
if not defined PY if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" goto local_python
if defined PY goto have_python
where winget >nul 2>nul || goto no_winget
echo Python 3.12 or newer was not found. The launcher needs it.
echo Yes runs: winget install Python.Python.3.12 for this user, and accepts the Python licence (PSF) and the winget source terms for you.
choice /c YN /m "Install Python 3.12 now"
if errorlevel 2 goto no_python
winget install --id Python.Python.3.12 -e --scope user --accept-package-agreements --accept-source-agreements
if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" goto local_python
rem winget may have installed it for all users: the py launcher sees that one
py -3 -c "import sys; sys.exit(sys.version_info < (3, 12))" >nul 2>nul && set "PY=py -3"
if defined PY goto have_python
goto winget_elsewhere
:local_python
rem winget's Python, before this window has read the new PATH: on PATH here too, so dc-halo.exe (started from here) finds it
set "PATH=%LOCALAPPDATA%\Programs\Python\Python312;%LOCALAPPDATA%\Programs\Python\Python312\Scripts;%PATH%"
set "PY=python"
goto have_python
:no_winget
echo Python 3.12 or newer was not found. Install it from https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^),
echo then double-click this file again.
pause
exit /b 1
:winget_elsewhere
echo winget ran, but Python 3.12 is not at %LOCALAPPDATA%\Programs\Python\Python312\python.exe and py -3 does not find it.
echo Close this window and double-click dc-halo.bat again ^(a new window reads the new PATH^).
pause
exit /b 1
:no_python
echo Python 3.12 or newer is not installed. Install it from https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^),
echo then double-click this file again.
pause
exit /b 1
:have_python
if not "%~1"=="" goto run_launcher
if not exist "%~dp0dc-halo.exe" (
  echo First start: making dc-halo.exe ^(tools\build_launcher_exe.py; it needs no download^)
  %PY% "%~dp0tools\build_launcher_exe.py"
)
if exist "%~dp0dc-halo.exe" (
  start "" "%~dp0dc-halo.exe"
  exit /b 0
)
:run_launcher
if /i "%~1"=="--page" goto run_window
%PY% "%~dp0launcher\launcher.py" %*
if errorlevel 1 pause
exit /b
:run_window
rem #316c: the window (--page NAME, as the map editor opens it) starts with pythonw.exe beside the python this file resolved: no console beside it. python.exe is the fallback. pythonw is SILENT: a window that fails to open (a missing module, a bad path) shows nothing here; run 'dc-halo.bat status' (python.exe) to see the error, and dc-halo.exe keeps one in launcher-last.txt in the dc-halo-logs folder. A terminal command (status, build, ...) keeps python.exe: its output is the point.
set "PYEXE="
for /f "delims=" %%P in ('%PY% -c "import sys; print(sys.executable)"') do set "PYEXE=%%P"
if not defined PYEXE goto run_window_python
for %%F in ("%PYEXE%") do set "PYW=%%~dpFpythonw.exe"
if not exist "%PYW%" goto run_window_python
start "" "%PYW%" "%~dp0launcher\launcher.py" %*
exit /b 0
:run_window_python
%PY% "%~dp0launcher\launcher.py" %*
if errorlevel 1 pause
