# GyroStick Motion Control v0.7 — HID MITM + Tesla Overlay

Continuous right-stick emulation: the physical right stick has absolute
priority. Moving it disables both motion sources; returning to center
immediately enables gyro + optional lateral acceleration input.

## In-game controls and Tesla

- ZL + ZR + X enables/disables motion control. It has **never opened Tesla**;
  it is a HID-module toggle, not an overlay launch command.
- Open Tesla via its own shortcut (normally L + D-Pad Down + R3), then choose
  GyroStick to tune settings.
- Motion output never mixes with physical stick input.
- Gyro angular rotation and optional lateral acceleration can work together
  when the stick is centered.
- No ten-minute timer. A boot2.flag remains the emergency startup-off switch.
- Motion input starts OFF on each boot.

## Expanded speed

- Horizontal and vertical gyro sensitivity: 1,000..1,000,000 stick units
  per radian/second, each independent. Old maximum was 100,000.
- Fast-turn boost: 0..300%. Multiplies angular-velocity sensitivity during
  larger, faster movements.
- Separate angular-acceleration boost remains available.
- Anti-deadzone, gyro deadzone, smoothing and input delay remain adjustable.
- Hardware right-stick output is limited to ±32767. A game's analog-look
  maximum cannot be exceeded by multiplying sensitivity indefinitely;
  increase the in-game Look Sensitivity if needed.

## Sideways movement by accelerometer

- Toggle sideways acceleration ON/OFF, default ON.
- Adjustable speed 0..400,000 stick units per g, default 70,000.
- Sideways deadzone 0..400 mg, default 90 mg.
- Adjustable axis X/Y/Z, inversion and smoothing (0..200ms).
- A slowly updated gravity baseline is subtracted from acceleration, and
  the result normalized to g to accommodate different data scales.
- The lateral response contributes to camera X **only in motion mode**,
  never when physical stick has priority.

**Physical limitation:** A gyroscope measures rotation; the accelerometer
measures acceleration including gravity, not sideways position. Movement
at constant speed is not detectable, and braking causes acceleration in
the reverse direction. Lateral aiming is therefore a configurable
short-gesture control, not accurate inertial tracking of the console in space.

## Installation

1. Download the successful GyroStick v0.7 GitHub Actions artifact.
2. Replace only the existing
   /atmosphere/contents/4200000047595354/exefs.nsp file on Switch SD.
   Keep /atmosphere/contents/4200000047595354/flags/boot2.flag.
3. Replace /switch/.overlays/GyroStick.ovl with the file from the archive.
4. Reboot fully into Atmosphère. ZL+ZR+X toggles motion; use Tesla shortcut
   to open the settings window.

Config version 4 intentionally rejects older version 3 settings and loads
stronger default sensitivities. The module reloads valid config without
rebooting the game.

If playing No Man's Sky, note that the game already supports its own
gyro controls. Disable the native in-game motion option if you want
to test GyroStick alone.

## Recovery and limits

Compiled and tested in CI, but this integrated high-gain/acceleration build
is not yet physically verified on HOS 22.5.0 / Atmosphère 1.11.2.
A broken system HID proxy may prevent normal controller/FTP operation.
Remove only /atmosphere/contents/4200000047595354/flags/boot2.flag using
independent SD access (Hekate or card reader), and reboot. Do not install
multiple simultaneous HID MITMs.

Based on the GPL-3.0 source of Console Gyro Bridge at pinned commit
4ebc2d8338565ef8a72de9c606e9ac280ba2ace4, built with libtesla.
Complete corresponding modified sources included in the build artifact.
