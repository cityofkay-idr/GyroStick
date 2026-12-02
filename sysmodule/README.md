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

## Current implementation — Dual Control v0.6

The game receives a private HID shared memory view. The interceptor patches
only its right-stick X/Y coordinates.

- **Only the stick:** while the physical right stick is moved past the
  takeover threshold, gyro output is OFF and physical stick speed is adjusted
  by its own gain percentage.
- **Only the gyro:** as soon as the right stick returns to center, gyro output
  takes over. Default release wait is 0ms; optional debouncing and hysteresis
  prevent noisy boundaries.
- **Never mixed:** there is no additive velocity and no partial blending.
  Gyro sensitivity and physical-stick speed are independent settings.
- The gyro has its own deadzone, smoothing, delay, anti-deadzone and optional
  angular-acceleration boost. Its motion source is native SixAxis with
  SevenSix fallback.
- **No ten-minute timeout**. ZL+ZR+X switches the mode ON/OFF, and Tesla
  `GyroStick.ovl` allows tuning while playing.
- Config and status use validated version 3 structures. Earlier settings
  are ignored and defaults are loaded.
- The original handheld v0.4 diagnostic NRO remains separate.

**Hardware status:** the previous ten-pulse HID injection worked on the user's
Switch. This new dual-input runtime has passed host tests and cross-compilation,
but must still be checked on actual HOS 22.5.0 / Atmosphère 1.11.2.

Recovery: remove only
`atmosphere/contents/4200000047595354/flags/boot2.flag` with independent
SD access and reboot. Do not install multiple HID MITM modules concurrently.

See [`hid_mitm/README.md`](hid_mitm/README.md) for exact files, controls,
source mapping and rollback instructions.
