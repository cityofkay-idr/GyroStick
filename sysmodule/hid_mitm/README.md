# GyroStick: right-stick 10-pulse HID interception test

**Experimental system module, not yet hardware validated.** The test does
NOT use the gyroscope. It checks whether the game accepts an altered
right-analog-stick signal from Atmosphère HID MITM.

## What it does

- Starts at Atmosphère boot via one empty `boot2.flag`.
- In a running game, **press ZL + ZR + X** together.
- On a NEW button press it produces **exactly 10 finite X-positive pulses**:
  +16000 out of 32767 right-stick range for 70 ms, followed by the original
  physical stick for 70 ms; repeats ten times (1.4 seconds total).
- No permanent stick offset or toggle. After the sequence, the normal
  right-stick input is immediately copied again.
- Release the combination, then press it again to repeat ten pulses.
  Holding it continuously does not retrigger.
- **10-minute limit:** measured monotonically starting with the first hooked
  game's HID input tick. When the limit expires, test pulses are disabled for
  the remainder of that boot. The HID proxy process remains alive to avoid
  breaking an active game's service session; only the injection stops.
- Physical left stick, buttons, and other right-stick axis are unchanged.
- This is a proof of interception for Handheld / Player 1 JoyDual / FullKey
  HID input rings. Different game configurations may not respond.

The derived MITM and atomic shared-memory copying are adapted from
[Console Gyro Bridge](https://github.com/Pianist13r/console-gyro-bridge)
at `4ebc2d8338565ef8a72de9c606e9ac280ba2ace4`, under GNU GPLv3.
The original software remains credited in the complete generated source.

## Install (after checking your SD recovery path)

1. Download the successful GitHub Actions artifact
   `GYROSTICK-HID-MITM-10-PULSE-TEST` and extract it on Android.
2. Through ftpd / Total Commander, copy the **contents of the artifact's
   `atmosphere` folder**, merging with the existing SD `/atmosphere`
   folder. **Do not overwrite the entire `contents` directory.**
3. The expected files are:

   `/atmosphere/contents/4200000047595354/exefs.nsp`

   `/atmosphere/contents/4200000047595354/flags/boot2.flag` (empty)
4. Perform a full Switch reboot into Atmosphère and start a game using the
   normal right stick. Press `ZL+ZR+X`; watch for ten brief rightward motions.
   Release all three buttons, press again to repeat if desired.

No `arm-once`, `disabled` file, extra launcher, GUI, or overlay.

## Risks and recovery

A finite output pulse does not make a **system-wide HID MITM** intrinsically
safe: if the module crashes or hangs while publishing a sample, the final
published data may remain stale, and the software 10-minute timer may fail.
Automatic tests cannot establish runtime compatibility with HOS 22.5.0 and
Atmosphère 1.11.2. Only install if you know how to access and edit the SD card
without relying on the running system / ftpd.

**To permanently disable:** with independent SD access (Hekate SD or card
reader), delete **only**
`/atmosphere/contents/4200000047595354/flags/boot2.flag` then reboot.
Alternatively remove the entire `4200000047595354` folder. Do not remove
other modules. A forced shutdown via POWER is a last resort; it does not itself
guarantee a clean recovery from a crashing boot-time MITM.

Do **not** run simultaneously with any other `hid` MITM (e.g. sys-con or
Console Gyro Bridge). This is an experimental module, not a verified release.

## Internal logic

The real HID shared memory is never written. The game's process receives a
private HID memory view. Original samples are copied with validated guard
words, the X offset is applied to private sample data during each 70ms ON
window, and original data are re-published during each OFF window and after
expiry. The core pulse schedule is tested independently with UBSan/ASan,
including ten pulses exactly, release-to-retrigger, hold behavior, timeout,
and monotonic-clock regression. Private-ring mutation has its own
ASan/UBSan test. The remaining gyro-to-stick mapping code is not enabled.
