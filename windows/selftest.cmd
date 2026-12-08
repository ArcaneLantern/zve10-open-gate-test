@echo off
rem SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
rem Checks the kit against a simulated camera and lists exactly what a real run would send. No camera needed; nothing is sent.
title ZV-E10 open gate kit zv10kit1_v1 - self-test
cd /d "%~dp0"
echo ============================================================
echo ZV-E10 open gate kit (zv10kit1_v1), self-test
echo ============================================================
echo ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern
echo Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk.
if not exist ".venv\Scripts\python.exe" (
  echo Python environment missing: run setup.cmd first.
  pause
  exit /b 1
)
".venv\Scripts\python.exe" -I -B "tools\camera_tests\ZV1_open_gate\zvog.py" --selftest
echo.
".venv\Scripts\python.exe" -I -B "tools\camera_tests\ZV1_open_gate\zvog.py" test2 --dry-run
pause
