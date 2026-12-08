@echo off
rem SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
rem ZV-E10 (firmware 2.03) kit zv10kit1_v1, step dump: READ-ONLY: kernel facts, logs, where av-cam is, what the design's bytes hold, the tables. Changes nothing.
rem Camera: USB Connection = Mass Storage, Still/Movie/S and Q button on photo (stills) mode, connected. See ZV1_TEST.md.
title ZV-E10 open gate kit zv10kit1_v1 - step dump
cd /d "%~dp0"
echo ============================================================
echo ZV-E10 open gate kit (zv10kit1_v1), step dump
echo ============================================================
echo ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern
echo Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk.
if not exist ".venv\Scripts\python.exe" (
  echo Python environment missing: run setup.cmd first.
  pause
  exit /b 1
)
set /p FWV=Firmware version shown in the camera's menu (Setup, Version), e.g. 2.03: 
".venv\Scripts\python.exe" -I -B "tools\camera_tests\ZV1_open_gate\zvog.py" dump --go --firmware-shown %FWV% %*
echo.
echo The results are in windows\camera_private (newest ZV1 folder ending in _dump). Zip that folder and send it back.
pause
