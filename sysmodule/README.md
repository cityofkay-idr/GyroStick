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

## Implementation gates

1. **Complete — pure data transform:** `sysmodule/core/stick_core.h/.c` takes
   a *copy* of controller state and optional fresh motion input. A disabled
   mode is an exact passthrough. A valid enabled mode modifies only the right
   analog stick, with bounded values and a configurable physical-stick blend.
   Unit tests include ASan/UBSan.
2. **Experimental build / hardware verification pending — HID MITM:** game-process filter, original
   service/session forwarding, domain/clone correctness, fail-closed
   behavior, preservation of all real input. Do not install during this gate
   until startup and exit behavior has been reviewed against HOS 22.5.0
   and Atmosphère 1.11.2.
3. **Experimental implementation / hardware verification pending — copy publication:** clone HID LIFO rings with stable
   sampling guards and coherent sequence numbers. Preserve all button and
   left-stick bytes; patch right-stick coordinates only in a *private
   process-owned view*, before publishing the copied sample.
4. **Pending — first game test:** run the ten-pulse hotkey in a game,
   then add real gyro mapping with calibration and selectable Joy-Con/console
   sensor. Must implement a way to disable the module without a game running
   and retain an SD-card rollback path for a broken system-module startup.

## Safety boundaries

- DO NOT write to the kernel's real HID shared memory.
- Build does not install anything onto the user's Switch. The artifact
  includes a boot flag, so copying it to SD is an intentional opt-in action.
- NEVER treat a successful C compile or unit test as proof that a MITM
  system module can boot safely on real firmware.
- If the source is stale, absent, NaN, or disabled, preserve the original
  right stick and reset the filter.
- `sysmodule/core` is **not a deployable sysmodule**. The existing NRO in
  `source/` remains diagnostic-only.

## First real HID MITM proof: ten-step test

`hid_mitm/` builds a GPLv3-derived MITM service from pinned Console Gyro
Bridge sources. The game receives a private view of the original HID shared
memory. Only `HidNpadCommonState.analog_stick_r.x` is temporarily adjusted
in that view.

**Current test: press ZL + ZR + X once in a game to generate exactly ten
+16000 X pulses (70ms on, 70ms neutral); release and press again to repeat.**
Each series lasts 1.4 seconds. After the ten pulses, the native right stick
is passed through. No persistent enable toggle, one-shot token or overlay.
The 10-minute window starts with the first game's HID worker tick; at expiry
injection stops until reboot. The resident HID proxy continues transparently.

The build artifact includes an empty `boot2.flag` to make installation a
single folder copy, and remains **unverified on actual HOS 22.5.0 /
Atmosphère 1.11.2 hardware**. Any system-level HID MITM may fail in a way
that a software timer cannot recover. For rollback, remove the module's
`flags/boot2.flag` with independent SD-card access and reboot.

See [`hid_mitm/README.md`](hid_mitm/README.md) for precise install, test
and removal instructions. The actual gyro-to-stick code in `core/` exists
but is not yet wired into this HID interception test.
