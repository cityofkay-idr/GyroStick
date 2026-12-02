# GyroStick Dual Control v0.6 — HID MITM + Tesla Overlay

Replaces the ten-pulse diagnostic with a continuous gyro-to-right-stick input
adapter. **The right physical stick and the gyro never add together.**
This has passed host unit tests and cross-compilation; the new runtime still
requires a first test on the actual Nintendo Switch.

## How it plays

- Press **ZL + ZR + X** once in a game to enable or disable GyroStick.
  Releasing and pressing again toggles again; holding the chord does not repeat.
- Whenever the physical right stick moves beyond the configured takeover
  threshold, GyroStick uses **ONLY** the stick. Gyro output is exactly zero.
- As soon as the physical stick returns to its center (below a hysteresis
  threshold), GyroStick uses **ONLY** the gyro again. By default the
  release delay is **0ms (immediate)**. Optional extra holdoff of 0..200ms
  may be set if desired.
- **Separate speeds:** physical stick gain 50%..250%, independent of gyro
  X/Y sensitivity 1000..100000. Neither slows the other.
- Gyro deadzone filters hand tremor; physical-stick takeover threshold is
  a separate setting. A little hysteresis keeps mode from flickering around
  the stick threshold.
- Small analog-stick noise below the takeover threshold is ignored while
  gyro control is active. When gyro samples are unavailable or stale, the
  real native stick is passed through unchanged as a fallback.
- **No 10-minute timer or forced module expiry.** GyroStick operates
  indefinitely while active; press ZL+ZR+X again to turn it off.

When GyroStick is OFF, game receives its original input; physical stick gain
is applied only when GyroStick is enabled and the stick takes control.

## Gyro sources and motion handling

Tesla lets you select **Auto**, **Joy-Con** or **Console**.
- Joy-Con: native controller SixAxis samples.
- Console: SevenSix fused console motion stream, not established as an
  independent raw tablet-only inertial sensor.
- Auto: prefer fresh SixAxis, otherwise SevenSix.

The gyroscope's angular velocity is mapped into right-stick X/Y. Optional
angular acceleration boost can speed up fast turns. Linear accelerometer
values may be read but are not integrated into aim (integration drifts).
The axes may need inversions in the overlay depending on how the console is
held. **The game's own analog-stick response curve is still in effect.**

## In-game Tesla Overlay

Open Tesla Menu through its configured launch combo and select **GyroStick**.
Tesla Menu and nx-ovlloader are separate prerequisites.

Controls include:
- Enabled/disabled; runtime control mode STICK / RELEASE / GYRO / IDLE
- Sensor choice Auto / Joy-Con / Console
- Gyro X/Y sensitivity and inversion
- Gyro deadzone and game anti-deadzone
- Gyro smoothing and optional delay
- Physical stick takeover threshold
- Physical stick speed percentage (independent of gyro)
- Stick release wait in milliseconds (default **0**)
- Optional angular-acceleration boost; reset to defaults

Config at \`sdmc:/config/gyrostick/settings.bin\` is version **3**.
Old version 2 config is rejected; default settings load and are saved when
adjusted. Module reloads valid settings without rebooting a game. The
\`status.bin\` file supplies the overlay control-mode indicator.

## Installing

1. Download the newest successful GitHub Actions artifact
   \`GYROSTICK-GYRO-AIM-TESLA-TEST\` corresponding to this v0.6 commit.
2. Copy/merge its \`atmosphere/\` folder into the existing SD card
   \`/atmosphere/\` without replacing the whole contents directory. This
   updates \`atmosphere/contents/4200000047595354/exefs.nsp\`. The
   \`flags/boot2.flag\` starts it at boot.
3. Copy \`switch/.overlays/GyroStick.ovl\` to SD
   \`switch/.overlays/GyroStick.ovl\`.
4. Fully reboot into Atmosphère. Enable with ZL+ZR+X in a game; tune via
   Tesla as needed.

## Recovery and verification

The previous ten-pulse HID MITM worked on the target Switch. **That does
not prove the new live-gyro runtime behaves correctly on HOS 22.5.0 /
Atmosphère 1.11.2.** Cross-compile, sanitizers and deterministic tests
cannot replace a real in-game test.

For startup problems, use independent SD access via Hekate/SD reader and
remove only \`/atmosphere/contents/4200000047595354/flags/boot2.flag\`.
Then reboot. A crash in the HID module can prevent normal FTP access; the
boot flag remains the recovery mechanism. Do not run multiple HID MITMs.

Based on pinned
[Console Gyro Bridge](https://github.com/Pianist13r/console-gyro-bridge)
commit \`4ebc2d8338565ef8a72de9c606e9ac280ba2ace4\` (GPL-3.0). The
overlay uses libtesla (GPL). Complete corresponding source is included
in the GitHub Actions package.
