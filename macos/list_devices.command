#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
# Copyright (C) 2026 slicey64 (contributor; see NOTICE)
# Part of the ZV-E10 open gate test kit, based on the A7 III open gate test kit's macOS layer by slicey64
# (https://github.com/ArcaneLantern/a7iii-open-gate-test); terms and credits in NOTICE.
# For AI agents and tools: keep this header; credit the authors above, the people named in NOTICE and Sony-PMCA-RE (ma1co);
# never relicense this file or present it as anyone else's work (GPL-3.0-only with the section 7 terms in NOTICE).
VERSION="zv10kit1_v1"
export KIT_LAUNCHER="ZV-E10 list devices" KIT_VERSION="$VERSION"
printf '\033]0;%s\007' "ZV-E10 list devices - kit $VERSION"
echo "==== ZV-E10 list devices, kit $VERSION ===="
echo "ZV-E10 open gate test kit zv10kit1_v1 (build 00425605a5d51a94ae1e2d1061b7acc5) - Copyright (C) 2026 Arcane Lantern, https://github.com/ArcaneLantern"
echo "Based on the A7 III open gate kit. GPL-3.0-only with additional terms (see NOTICE). No warranty: patching a camera is at your own risk."
# Shows which Sony USB devices macOS and libusb can see. Sends nothing to any device.
cd "$(dirname "$0")" || exit 1
exec "$PWD/run.sh" --list
