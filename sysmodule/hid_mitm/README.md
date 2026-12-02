# GyroStick Fine Aim v0.5 — HID MITM + Tesla overlay

**First integrated gyro-to-stick build.** The previous 10-pulse test is replaced with
continuous gyro-assisted right-stick aiming. The HUD/overlay is a separate
`GyroStick.ovl` file. The module keeps working after closing the overlay.

## Use

- **ZL + ZR + X:** toggle gyro assistance ON/OFF while in a game.
  Press and release to toggle; holding does not continuously toggle.
- The native right stick always works. Large right-stick input progressively
  suppresses gyro assistance (configurable physical-stick threshold).
- Rotate the console or chosen Joy-Con to make small aiming adjustments.
- **Tesla overlay:** open the normal Tesla Menu, choose *GyroStick*.
  Tesla Menu and nx-ovlloader must already be installed.
- The test-mode **10-minute window** from the first game HID tick is retained;
  at expiry assistance turns off until reboot. The MITM service stays resident
  rather than killing existing game HID sessions.
- Default assistance state is OFF. Reboot does not start injecting stick input
  until you toggle it on, unless an enabled state was explicitly saved in the
  overlay settings.

## Sources

Three choices in the Tesla overlay: **Auto**, **Joy-Con**, **Console**.

- Joy-Con/Handheld: uses live native SixAxis right-side ring; the module
  requests sampling using the game's HID AppletResourceUserId.
- Console: uses the SevenSix transfer-memory path adapted from
  Console Gyro Bridge. These are fused console motion values, **not
  verified raw tablet-only IMU samples**.
- Auto: first tries native SixAxis; if fresh samples are unavailable,
  tries SevenSix.

Motion axes are currently mapped with gyro **Y** -> horizontal stick X,
gyro **X** -> vertical stick Y. Use Invert X/Y to correct direction.
These default axes and scale must be checked in actual games.

## Tesla controls

- Gyro assist enable
- Sensor source: Auto / Joy-Con / Console
- X and Y sensitivity, inversion
- Gyro deadzone (angular speed below it is ignored)
- Game anti-deadzone (compensates game's built-in analog stick deadzone)
- Smoothing time (milliseconds)
- Input delay (milliseconds, 0 means no intentional delay)
- Physical right-stick priority gate
- Angular-acceleration speed boost
- Reset defaults
- Shows runtime status (ON/OFF, source, whether fresh motion was read)

Settings are stored at `sdmc:/config/gyrostick/settings.bin` using a versioned
fixed-size structure and FNV checksum. A malformed file is ignored. The
module periodically reloads the file without restarting the game and writes
`status.bin` for the overlay. This build does **not** attempt orientation
from accelerometer alone: accelerometer data is read from Joy-Con SixAxis but
cursor movement is driven by angular velocity, with optional angular-
acceleration-based boost. Inferring pointer velocity by integrating raw
linear acceleration would drift badly.

## Installation

1. Download the GitHub Actions artifact `GYROSTICK-GYRO-AIM-TESLA-TEST`.
2. Extract it and copy/merge the archive's `atmosphere` folder into your
   existing SD card's `/atmosphere`. The module lives at
   `atmosphere/contents/4200000047595354/exefs.nsp`, and `flags/boot2.flag`
   enables its startup. This **replaces** the prior ten-pulse version.
3. Copy `switch/.overlays/GyroStick.ovl` to that path on SD.
4. If Tesla Menu and nx-ovlloader are absent, install them separately from
   their official compatible releases; the `.ovl` alone cannot run them.
5. Fully reboot into Atmosphère. Open a game, press ZL+ZR+X to enable,
   aim using console motion, and open Tesla Overlay to tune settings.

## Limitations and rollback

- No real-hardware compatibility test of this new combined build has occurred
  yet; HOS 22.5.0 / Atmosphère 1.11.2 must be verified on device.
- A successful GitHub cross-compile is not proof HID input works in games.
- The 10-minute cutoff is software; a frozen sysmodule can also freeze its
  timer. An HID MITM is a privileged integration.
- Never simultaneously install multiple `hid` MITMs, such as Console Gyro
  Bridge or sys-con.
- To disable, delete only
  `atmosphere/contents/4200000047595354/flags/boot2.flag` with independent
  SD access (Hekate or card reader), then reboot.
- Avoid replacing the whole `atmosphere/contents` folder.

This project builds a derivative HID MITM based on
[Console Gyro Bridge](https://github.com/Pianist13r/console-gyro-bridge)
pinned at `4ebc2d8338565ef8a72de9c606e9ac280ba2ace4`,
distributed with GPL-3.0 license and complete source. The overlay uses
[libtesla](https://github.com/WerWolv/libtesla), GPL.
