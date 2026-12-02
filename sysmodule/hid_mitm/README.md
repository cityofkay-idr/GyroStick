# GyroStick HID MITM — EXPERIMENTAL / DO NOT INSTALL YET

This is an **experimental true HID IPC interception** build derived from
[Console Gyro Bridge](https://github.com/Pianist13r/console-gyro-bridge),
pinned to commit \`4ebc2d8338565ef8a72de9c606e9ac280ba2ace4\`.

It is subject to **GPL-3.0**. The build artifact contains all patched source
and the GPL license. It does NOT contain a \`boot2.flag\`.

## What this prototype actually does

- Hooks the real \`hid\` service via Atmosphère's SM MITM.
- Reads the *real* NPAD controller rings and mirrors them into a game-only
  shared memory view, preserving original button and left-stick state.
- A **deliberate small constant probe (+6500 X, 0 Y)** can be added to the
  right stick of player 1 or Handheld in that **copy**.
- Changes to the sample happen in a validated scratch copy *before atomic
  publication*. The real system HID shared memory is never changed.
- At shutdown it re-publishes original right-stick values (passthrough).
- This proof of interception does **not yet use real gyro for input**. A
  gyro-to-stick mathematical core exists separately in \`sysmodule/core\`.
  Hardware SixAxis activation in games without native motion support is
  still pending, along with its failsafe review.

## Safety controls (test mode)

- **Default:** no change to the right stick.
- **Enable:** hold \`L+R+ZL+ZR+MINUS\` for 1.5 seconds (raw physical inputs).
- **Kill:** hold \`L+R+ZL+ZR+PLUS\` for 0.8 seconds. This permanently disables
  the probe until a full reboot and a new one-shot authorization.
- **Timeout:** irreversible disable at 10 minutes from first hooked game's
  input-processing tick; the timer cannot be reset by toggling a game.
- The HID MITM *service process* remains alive after timeout/kill, to avoid
  invalidating game HID sessions. The probe is removed.
- A one-shot \`sdmc:/config/gyrostick/arm-once\` is checked and **deleted
  before the module installs the MITM**. If the console is forcibly restarted,
  injection cannot automatically re-arm on next boot.

### Limitations of these protections

The 10-minute timer is software, checked by a HID worker. If the worker
freezes, or the module crashes while holding a stale input ring, the timeout
or button chord may not execute. Neither is a hard hardware watchdog.
**Emergency procedure:** hold the console's POWER button approximately
12 seconds for a forced shutdown; restart in Atmosphère. Because the one-shot
token was consumed before installing MITM, the module exits without hooking.
If the next boot fails, remove only
\`/atmosphere/contents/4200000047595354/flags/boot2.flag\` on the SD card
from Hekate/SD reader before rebooting.

Do not install multiple HID MITM modules concurrently, such as \`sys-con\`
or \`Console Gyro Bridge\`. Do not replace any \`atmosphere/contents\` directory.

## Installation gate

**Do not put this artifact on the Switch yet.** A green GitHub Actions compile
result validates *only build and host tests*, not boot safety or compatibility
with HOS 22.5.0 / Atmosphère 1.11.2. We need to inspect the build, confirm
service-list and startup behavior, and prepare explicit rollback instructions
before first hardware deployment.

Build with \`bash sysmodule/hid_mitm/build_experimental.sh\` in the pinned
devkitPro environment. The generated directory
\`sysmodule/hid_mitm/out/package\` contains the compiled exefs and full
modified corresponding source.

## Technical anchors

- Official libnx \`HidNpadCommonState.analog_stick_r\` is the right-stick
  value in each style-specific HID NPAD ring.
- \`gyro::mirror_ring\` copies native HID samples with guard validation and
  republishes a private sequence; GyroStick adds its proof signal to this
  private scratch state.
- The targeted rings are Handheld/Player1-JoyDual/Player1-FullKey.
- Existing module motion fallback is disabled in this experiment so that
  only original HID sensor requests are forwarded.

This design may not work for some games; actual compatibility remains unverified.
