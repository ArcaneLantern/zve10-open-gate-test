@echo off
rem SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
rem ZV-E10 (firmware 2.03) kit zv10kit1_v1, step test2: TEST 2: test 1 plus 312 more sensor rows through the whole chain: 9 percent more height in the 4K file.
rem Changes the camera's RAM until a restart, a battery pull or open_gate_putback.cmd. Stretch the clip vertically by 1.092 to see it right.
rem Camera: USB Connection = Mass Storage, Still/Movie/S and Q button on photo (stills) mode, connected. See ZV1_TEST.md.
title ZV-E10 open gate kit zv10kit1_v1 - test 2
cd /d "%~dp0"
echo ============================================================
echo ZV-E10 open gate kit (zv10kit1_v1), step test2
echo ============================================================
echo ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern
echo Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk.
if not exist ".venv\Scripts\python.exe" (
  echo Python environment missing: run setup.cmd first.
  pause
  exit /b 1
)
set /p FWV=Firmware version shown in the camera's menu (Setup, Version), e.g. 2.03: 
".venv\Scripts\python.exe" -I -B "tools\camera_tests\ZV1_open_gate\zvog.py" test2 --go --firmware-shown %FWV% %*
echo.
echo The results are in windows\camera_private (newest ZV1 folder ending in _test2). Zip that folder and send it back.
pause
