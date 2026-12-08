# ZV-E10 kit 1: tester steps (firmware 2.03)

Thank you for testing. This kit has **never run on a camera**: you are the first. Everything it does was checked in the
2.03 firmware files and in an emulator on a PC, and that is all. Read this page once before you start.

## What it changes, and how to undo it

- Every step changes only the camera's **working memory (RAM)**. Nothing is flashed.
- **Battery out for ten seconds** puts every byte back. So does `open_gate_putback` and any restart.
- Switching the camera off and on is **not** enough: on this camera family that is a suspend, and RAM stays as it was. Take the battery out.
- If a test is too much for the camera, the expected outcome is that it restarts itself, or shows an error and needs a battery pull. Either way it comes back stock.

## Set up once

1. Camera firmware must be **2.03** (MENU, Setup, Version). The kit refuses anything else.
2. On the PC, do the "Windows, once" or "macOS" steps in [README.md](README.md). Run `selftest` first: it must end with `0 failed`.

## Camera settings (check every one)

1. **File Format: XAVC S 4K. Record Setting: 24p** (NTSC camera) **or 25p** (PAL camera). 4K 30p is a cropped mode the tests do not change, and HD is another mode again.
2. **SteadyShot: Off** (movie), and **Distortion Comp.: Off** if the lens offers it. Both crop and warp the picture, which hides what we want to see.
3. **USB Connection: Mass Storage.**
4. Before you connect USB, press the **Still/Movie/S&Q** button until the camera is in **photo** mode. Apply every step in photo mode, then switch to movie afterwards. The 4K mode reads the changed tables when movie starts.
5. Tripod, the same framing for every clip, pointing at something with straight horizontal and vertical edges (a door frame, a bookshelf, a window).

## The run

Each part starts with **battery out for ten seconds**. Run each launcher from `windows` (or `macos`), type `2.03` when asked, and `YES` for the steps that write.

**Part 0: reference.** Battery out, camera on, movie mode, record **5 seconds** at 24p or 25p. Name the clip `stock`. Then photo mode, connect USB, run `open_gate_dump`.

**Part 1: test 1 (timing only, 8 % shorter sensor line).**
1. Battery out. Camera on, photo mode, connect USB, run `open_gate_test1`. It should end with `Outcome: DONE`.
2. Unplug USB. Switch to movie. Watch the screen for 10 seconds, then record **10 seconds**: still for 3 seconds, then pan slowly. Name the clip `test1`.
3. The picture should look **exactly like stock**. Write down anything else: stripes, a frozen picture, a black screen, an error, a restart.
4. Back to photo mode, connect USB, run `open_gate_dump`, then `open_gate_putback`.
5. **If the camera restarted, froze or showed an error in test 1: stop here** and send the results. Tests 2 to 4 need test 1's timing to work.

**Part 2: test 2 (312 more rows).** As part 1 with `open_gate_test2`, clip `test2`. The picture should show **a little more at the top and bottom** than `stock` and look squashed: it is the taller picture squeezed into the 16:9 file. Stretch it vertically by 1.092 to see it right.

**Part 3: test 3 (timing only, 15 % shorter sensor line).** As part 1 with `open_gate_test3`, clip `test3`. Again it should look exactly like stock. **If it fails, skip part 4.**

**Part 4: test 4 (the whole sensor height).** As part 1 with `open_gate_test4`, clip `test4`. The picture should show **the whole 3:2 sensor**, squeezed. Stretch it vertically by 1.185.

**Last:** battery out, camera on, photo mode, USB, run `open_gate_dump` once more. It should say `VERDICT READY (stock)`.

## What to send back

- The `windows/camera_private` folder (zip it). Every `ZV1_...` folder in it.
- The clips (`stock`, `test1` .. `test4`), straight off the card.
- One line per part on what the screen showed while recording and after.
- Your TV system (24p or 25p) and the lens.

Serial numbers are not copied: the helper drops the CPU serial line, and MAC-address-like text in the logs is blanked.

## If something goes wrong

- **A step says `NOT DONE`:** nothing was written. The line after it says why. Usually another test is still applied: battery out and start the part again.
- **A step stops with "no libusb driver yet":** do the Zadig step for the service device (README.md) and run it again.
- **The camera does not come back after a restart:** battery out for ten seconds. Every change is in RAM.
- **`!! UNDO INCOMPLETE`:** battery out now. The helper could not put back what it had started to write.
