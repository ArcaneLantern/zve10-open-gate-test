@echo off
rem SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
rem Creates windows\.venv with the two packages the launchers need (pyusb, pycryptodomex). Needs Python 3.10 or later (py launcher).
title ZV-E10 open gate kit zv10kit1_v1 - setup
cd /d "%~dp0"
echo ============================================================
echo ZV-E10 open gate kit (zv10kit1_v1), setup
echo ============================================================
echo ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern
echo Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk.
py -3 -m venv .venv || (echo Python 3 not found: install it from python.org, with the py launcher. & pause & exit /b 1)
".venv\Scripts\python.exe" -m pip install --upgrade pip
".venv\Scripts\python.exe" -m pip install -r requirements.txt
echo.
echo Done. Also needed once: the libusb-win32 driver for the camera's service device (Zadig), see README.md.
pause
