#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
# ZV-E10 (firmware 2.03) kit zv10kit1_v1, step putback: PUT BACK: the 2.03 bytes again wherever a test changed them.
# Changes the camera's RAM until a restart, a battery pull or open_gate_putback.command.
# Camera: USB Connection = Mass Storage, Still/Movie/S&Q button on photo (stills) mode, connected. See ZV1_TEST.md.
cd "$(dirname "$0")" || exit 1
printf '\033]0;ZV-E10 open gate kit zv10kit1_v1 - put back\007'
echo "============================================================"
echo "ZV-E10 open gate kit (zv10kit1_v1), step putback"
echo "============================================================"
echo "ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern"
echo "Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk."
read -r -p "Firmware version shown in the camera's menu (Setup, Version), e.g. 2.03: " FWV
echo "The results go to windows/camera_private (newest ZV1 folder ending in _putback). Zip that folder and send it back."
exec /bin/bash "$PWD/run.sh" putback --go --firmware-shown "$FWV" "$@"
