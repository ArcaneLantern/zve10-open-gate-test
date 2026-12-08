# ZV-E10 full-sensor open gate test kit (firmware 2.03)

**Kit 1, `zv10kit1_v1` (build `00425605a5d51a94ae1e2d1061b7acc5`), 2026-12-08. Not yet run on any camera.**

Based on Arcane Lantern's [A7 III open gate test kit](https://github.com/ArcaneLantern/a7iii-open-gate-test). Same USB route, guard, helper library design and emulator, ported to the ZV-E10.

**Tester steps: [ZV1_TEST.md](ZV1_TEST.md).**

## What it tries

For 4K 24p and 25p, the ZV-E10's APS-C sensor (6000 x 4000) is read as a 16:9 band of 3396 rows, starting at row 342. This kit makes the same two 4K modes read more of the sensor's height and squeezes the taller picture into the stock 3840 x 2160 file. Stretch the clip vertically to see it right.

| step | what it writes | sensor rows | line time | file |
| --- | --- | --- | --- | --- |
| `dump` | nothing (read-only report) | | | |
| `test1` | the sensor timing of both 4K modes | stock (3396 from row 342) | 8 % shorter (H 791 / 758, V 1896) | looks like stock |
| `test2` | test 1 + every height after the sensor | 3708 from row 186 | as test 1 | squeezed 1.092 |
| `test3` | the sensor timing only | stock | 15 % shorter (H 730 / 701, V 2052) | looks like stock |
| `test4` | test 3 + every height after the sensor | 4020 from row 30 (the whole sensor) | as test 3 | squeezed 1.185 |
| `putback` | the 2.03 bytes again | | | |

Why the timing steps come first: the frame rate is fixed, so a taller frame needs each sensor line to be read faster. 24p at the full height needs a line about 12 % shorter than the fastest line any stock all-row mode uses. Nobody knows yet whether this sensor can do that. Tests 1 and 3 change only the timing, so a failure there is a clear answer, and tests 2 and 4 then add the picture height on top of a timing that is known to work.

Both 4K modes (23.98p and 25p) are written at once, in the NTSC and PAL tables, so the camera's TV system does not matter. Test 2 contains test 1, and test 4 contains test 3: each can go on top of its timing step. Any other pair is refused until the put back (or a battery pull).

## How it was found (bionz_x_map, BX-F016 to BX-F023)

Every stage that sets the 4K frame height was traced in the 2.03 firmware (`av-cam.bin`):

1. the sensor's row window (register list, column 11);
2. the sensor timing (ROM tables for NTSC and PAL, and the runtime table the firmware builds from them);
3. the active height in the size row and the runtime table;
4. the front end's register lists (receiver, link with its window, image, output format) and its output size;
5. the front end's drive table;
6. both camera-core records (the 64-word height rule and the vertical scaler step).

The front end's set-up and the camera core's set-up were both run in an emulator (Unicorn) with each test's bytes: every register that held a stock 4K height moves, and none is left behind. The sensor itself cannot be emulated, which is why the tests start with its timing.

## What has been checked, and what has not

- **Checked on a PC:** the helper libraries are the real ARM code, run in Unicorn against a model camera built from the 2.03 `av-cam.bin` (87 checks):
  - every step on a stock camera, landing on exactly the design's bytes;
  - put back after each, every test over every other (only 2 over 1 and 4 over 3 go through);
  - refusals for another firmware, a changed code byte, unexpected table contents and runtime rows that are not as the firmware builds them;
  - roll-back after a failed write at the start, middle and end;
  - no imports, no floating-point instructions, no system call outside the list.
- **Checked on a PC:** the runner's self-test (every USB rule, every refusal, the session order), with both emulated and canned helper results: `0 failed`.
- **Not checked:** anything on a camera. The route itself (service mode, `Jiritsu MOUNT`, the library load) is the A7 III's, and the ZV-E10's `libJiritsu.so` has the same commands, but it has not been run on a ZV-E10 yet. Whether the sensor runs at the shorter line times is the open question this kit asks.

## Windows, once

1. Install Python 3.10 or later from python.org, with the "py launcher".
2. Run `windows/setup.cmd`.
3. Run `windows/selftest.cmd`. It needs no camera and must end with `0 failed`. It also prints every packet a real run would send.
4. Install the libusb-win32 driver for the camera with [Zadig](https://zadig.akeo.ie):
   - Connect the camera (Mass Storage). In Zadig: Options → List All Devices, pick the camera, choose libusb-win32, Replace Driver.
   - The first run switches the camera to service mode, where it shows up as a new device, probably `054C:0336`. It does not stay there long enough to do this by hand. So beforehand, in Zadig: Device → Create New Device, any name, USB ID `054C` `0336`, libusb-win32, Install Driver.
   - `windows/list_devices.cmd` shows what Windows and libusb see. It sends nothing.

## macOS

1. Python 3.9 or later (Xcode Command Line Tools work too: `xcode-select --install`).
2. Drag `macos/setup.command` into a Terminal window and press Return. Then `macos/selftest.command` the same way.
3. The launchers ask for your password for the real runs: only root can take the camera over from macOS's own USB driver. No driver install is needed.

## What one session sends

Each step is one service session. In order:

1. The service-mode switch and login, with PMCA-RE's public keys.
2. `READ_HASP`, then `Jiritsu MOUNT 00 00`.
3. A known-answer read of `DeviceInfo.xml`. If it is not the 2.03 file, nothing more is sent.
4. Checks: no `libJit.so` and no result file are left over, and the camera is not busy.
5. The pinned helper library is written to `/tmp/jiritsu/libJit.so`, and the camera loads it once.
6. The library is deleted, and a read confirms it is gone.
7. The helper's result is read, saved and deleted.
8. Always: `Jiritsu MOUNT 00 01` (unmount), then the stop request.

The guard refuses any other packet before a byte is sent.

The known answer is the same file on the A7 III, so it proves the route, not the model. The helper proves the model: it writes nothing unless `av-cam`'s header and three code ranges in RAM equal the ZV-E10 2.03 file. It also checks that every byte it touches is the 2.03 byte or a test's byte. It reads each write back, and if anything fails it puts back everything it wrote.

## Please send back

The newest folders in `windows/camera_private` (zipped), the clips, and one line per step on what the screen showed. See [ZV1_TEST.md](ZV1_TEST.md).

## Licence and credit

Copyright (C) 2026 Arcane Lantern — https://github.com/ArcaneLantern

Licensed under the GNU General Public License, version 3 only (GPL-3.0-only), with additional terms under section 7. See [LICENSE](LICENSE) and [NOTICE](NOTICE). This kit is based on Arcane Lantern's A7 III open gate test kit.

If you use this work, or anything taken from it (code, designs, patch sites and values, helper libraries, findings), including a port to another camera:

- keep the copyright line and the link above, and the LICENSE and NOTICE files;
- credit **Arcane Lantern** with a link to https://github.com/ArcaneLantern, in your source, your README and where your program shows its legal notices;
- mark your changes, and don't present this work, or a work based on it, as your own original work or claim copyright in it;
- keep the licence: a work based on this one stays GPL-3.0-only with the NOTICE terms, so it can't be relicensed (MIT, Apache or closed source);
- don't use the name Arcane Lantern, or our contributors' names, to promote your work or in its name: "based on Arcane Lantern's work" with the link is the credit to give.

Contributors keep the copyright in their own contributions (see NOTICE). Thank you to:

- slicey64 (brennan), for the A7 III kit's macOS layer, which this kit's macOS layer is based on;
- Maximapple, for keeping the device serial number out of the session log.

Not affiliated with Sony. This kit comes with ABSOLUTELY NO WARRANTY; patching a camera is at your own risk.

### Third-party code and what the kit carries

- `windows/tools/third_party/sony-pmca-re` holds the unmodified USB transport files of [Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE) by ma1co (MIT licence), pinned by checksum (`PINNED.json`).
- The `CT1_usb_first_contact` scripts are the guarded USB layer of the A7 III kit, unchanged (`PROVENANCE.json`).
- No Sony firmware file is included. The helper (`zvog_design.h`, `og_zve10_v1.json`, and the libraries built from them) carries the 2.03 contents of the small tables it checks and changes: the four sensor window bytes and their rows, two timing rows per TV system, the size words, the 4K front-end lists, the drive table and the two camera-core records. It also carries checksums of three code ranges and 16 pages.
- `helper/emu_zvog.py` needs the 2.03 `av-cam.bin`, which you must supply yourself (`ZVOG_AVCAM`). Without it, the self-test uses canned helper results.
