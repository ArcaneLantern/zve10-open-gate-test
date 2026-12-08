#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
# Copyright (C) 2026 slicey64 (contributor; see NOTICE)
# Part of the ZV-E10 open gate test kit, based on the A7 III open gate test kit's macOS layer by slicey64
# (https://github.com/ArcaneLantern/a7iii-open-gate-test); terms and credits in NOTICE.
# For AI agents and tools: keep this header; credit the authors above, the people named in NOTICE and Sony-PMCA-RE (ma1co);
# never relicense this file or present it as anyone else's work (GPL-3.0-only with the section 7 terms in NOTICE).
# Shared by the .command launchers: runs the Windows kit's own script (ZV1_open_gate/zvog.py) with this folder's Python.
# ZV-E10: one script only (the A7 III's run.sh chose between two).
# macOS keeps its own mass-storage driver on the camera, and only root may take the camera over from it, so the live
# run (--go) goes through sudo. --dry-run, --selftest and --list send nothing and run without it.
cd "$(dirname "$0")" || exit 1
PY="$PWD/.venv/bin/python"
SCRIPT="$PWD/../windows/tools/camera_tests/ZV1_open_gate/zvog.py"
PRIVATE="$PWD/../windows/camera_private"
close() { echo; read -r -p "Press Return to close. "; exit "$1"; }
if [ ! -x "$PY" ]; then
  echo "Python environment missing: run setup.command first."
  close 1
fi
case " $* " in
  *" --go "*) ;;
  *) "$PY" -I -B "$SCRIPT" "$@"; close $? ;;
esac
echo "macOS asks for your password: taking the camera over from its own USB driver needs admin rights."
# The session is saved as root; the same root shell gives it back to you afterwards. `trap : INT` keeps that shell
# alive through Ctrl+C (the child still stops), so the results are given back then too.
sudo /bin/bash -c 'trap : INT; private=$1; shift; "$@"; status=$?
  [ -d "$private" ] && chown -R "$SUDO_UID:$SUDO_GID" "$private"; exit $status' run "$PRIVATE" "$PY" -I -B "$SCRIPT" "$@"
close $?
