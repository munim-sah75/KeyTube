@echo off
title KeyTube helper
cd /d "%~dp0"
set PY=
where py >nul 2>nul && set PY=py -3
if not defined PY where python >nul 2>nul && set PY=python
if not defined PY goto nopy
if not exist env\Scripts\python.exe (
  echo First start: preparing. This takes a few minutes...
  %PY% -m venv env
)
if not exist env\Scripts\python.exe goto nopy
echo Checking for updates...
env\Scripts\python -m pip install -q --disable-pip-version-check -U "yt-dlp[default,deno]"
env\Scripts\python keytube_helper.py
pause
exit /b
:nopy
echo Python 3 is needed. Install it from https://www.python.org/downloads/
echo and tick "Add python.exe to PATH". Then start this file again.
pause
