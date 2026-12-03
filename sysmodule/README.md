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

## Current implementation — GyroStick v0.9 (experimental)

New controls: game stick anti-deadzone 0..32000 with 80-unit fine steps,
extra threshold margin, circular/per-axis response modes, dynamic
gravity-adaptive yaw mapping, stationary gyro offset calibration and
live sensor/virtual-stick telemetry. Previous v4 settings are migrated
and physical right-stick priority is unchanged. Local orientation
remains the default until testing confirms adaptive behavior for a
particular console orientation.

**The current version is not yet verified on hardware.** It is an
experimental build and the v0.8 files should be kept as a fallback.
See [hid_mitm/README.md](hid_mitm/README.md) for full controls,
calibration instructions, limitations, and uninstall/rollback procedure.

## Current implementation — GyroStick v0.8 RU Precision

GyroStick supplies a game-specific private Nintendo HID right-stick view.
Physical right-stick input is exclusive when moved; otherwise motion from
native SixAxis/SevenSix gyro drives aim.

v0.8 restores very slow controlled movement by reducing the default
sensor deadzone from 18 to 3 mrad/s, providing precise 1 mrad/s Tesla
steps, and applying calibrated game anti-deadzone AFTER smoothing.
Slow-speed filtering is adaptive (<=8ms even if a longer time constant is
selected), with an immediate stop below the noise gate.

The overlay has Russian labels and live numeric slider readings.
Physical stick priority, large gyro gain range, optional lateral acceleration
and permanent operation without ten-minute timeout are preserved.

The saved settings format remains v4; previously saved configurations will
not automatically receive new defaults. Use the Russian reset option to
load new recommended defaults (3 mrad/s sensor gate, game gate 4800,
12ms smoothing, sideways input OFF). Any analog game's own
deadzone/maximum speed still determines the last part of the response.

Cross-compiled with sanitizers and integration tests; real-world validation
of this exact build must still be carried out.

See [hid_mitm/README.md](hid_mitm/README.md) for controls and rollback.
