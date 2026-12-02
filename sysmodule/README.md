# GyroStick Stage 2 — Right-stick HID interception

Status: **CORE READY / EXPERIMENTAL HID MITM BUILDS / NOT TESTED ON SWITCH**

## Evidence from v0.4 console test (2026-12-02)

The local CSV demonstrated successful handheld and detached Joy-Con readings:
- 3,229 samples over 197.8 s, four named phases, all initialization/read errors zero
- Handheld (NPAD style 2) transitioned to a paired detached controller (NPAD style 4)
- In paired mode the diagnostic acquired two SixAxisSensor handles
- Fused SevenSix continued through the transition
- Physical right stick remained X=Y=0 during this session, so stick motion mapping has not been verified in a game
- No raw CSV is committed to this public repository

Both **Joy-Con units** have their own motion sensors; this is different from sensors in analog sticks.

## Why HID MITM instead of a virtual controller

A separate Hiddbg virtual controller can occupy another player slot, leaving the
real handheld stick unchanged. Instead, this project intends to deliver a
process-scoped **HID shared memory view** to the game.

Reference architecture:
- [Console Gyro Bridge HID MITM](https://github.com/Pianist13r/console-gyro-bridge)
- [libnx HID shared memory definitions](https://github.com/switchbrew/libnx/blob/master/nx/include/switch/services/hid.h)
- [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere)

The Console Gyro Bridge is GPL-3.0; if any of its code is copied or adapted,
the appropriate license and attribution must be included. The current
`sysmodule/core` is original, independently implemented mapping logic.

## Current implementation — Motion Control v0.7

- The physical right analog stick has absolute priority. While used, both
  gyro rotation and sideways-acceleration emulation are disabled.
- When the stick returns to center, motion input takes over immediately by
  default. No additive blend with physical stick.
- Stronger independent gyro X/Y sensitivities up to 1,000,000 units/(rad/s),
  plus nonlinear fast-turn boost (0..300%).
- Sideways acceleration gestures with gravity baseline removal and normalized
  g units, adjustable axis X/Y/Z, inversion, deadzone, smoothing and gain.
  This responds to acceleration, not tracked translation position.
- Tesla settings are in an included GyroStick.ovl. Opening Tesla requires its
  own launcher hotkey; ZL+ZR+X **only toggles motion input**.
- No 10-minute cutoff. Old configuration version 3 is not compatible; new
  version 4 defaults apply.
- Host sensor and safety tests use AddressSanitizer/UBSan; the real gyro
  version must still be validated in-game before calling it hardware proven.
- Emergency rollback: remove only the GyroStick module's
  flags/boot2.flag with independent SD card access.

For current controls, installation and licensing see
[hid_mitm/README.md](hid_mitm/README.md).
