# GyroStick v0.8 — Russian Tesla UI + precise slow aiming

GyroStick intercepts a game's private Nintendo Switch HID right-stick
samples, converting physical gyro movement into the game's analog input.
The real physical stick has complete priority whenever moved; the gyro
and optional lateral accelerometer run only while it is centered.

## What changed from v0.7

- **Fixed a double low-speed deadzone.** The v0.7 sensor threshold
  (default 18 milliradians/second) discarded precise turns below roughly
  1 degree/second. The new default is **3 mrad/s**, approximately
  0.17 degrees/second, adjustable in **1 mrad/s increments near zero**.
- **Game anti-deadzone is applied after smoothing at its full configured
  value**, not scaled back down to nearly zero for slow turns. This lets
  an authentic slow gyro signal cross a game's analog-stick deadzone.
  The compensation is radial and bounded by the real stick range.
- Adaptive EMA filtering reduces low-speed smoothing time to <= 8 ms
  even when a higher smoothing value is selected. Falling below the
  gyro deadzone immediately stops the camera, with no smoothing tail.
- Default output anti-deadzone: 4800 (about 14.6% of full stick);
  adjustable from 0 to 16000. **Different games require different
  thresholds**, so start low and increase until slow motion registers.
- Russian names and live numeric values in the Tesla Overlay. Numeric
  labels initially show the ACTUAL stored setting, not the nearest
  slider step; changing a step updates both number and saved setting.
- Sideways acceleration is now OFF by default for isolated, stable
  precision aiming. Players can re-enable it independently.
- The versioned settings ABI is still **v4**, preserving existing
  saved values from v0.7. **Existing v4 values are NOT overwritten by
  the new defaults.** Use the overlay's "Сброс настроек" once to load
  the new recommended defaults, then enable motion control again.

## Russian settings

- **Гироскоп X / Гироскоп Y:** base horizontal / vertical sensitivity
- **Ускорение поворота:** more speed when rotating the console faster
- **Мёртвая зона (мрад/с):** sensor noise rejection, now fine at 0..10
- **Порог игры:** compensates the game's own joystick deadzone
- **Сглаживание:** EMA smoothing; the module now reduces it at low speed
- **Задержка ввода:** optional sensor input delay
- **Захват стика:** physical right-stick takeover threshold
- **Скорость стика:** physical stick speed gain
- **Возврат гироскопа:** optional wait after releasing the physical stick
- **Ускорение рывка:** optional angular-acceleration boost
- **Боковое управление / Ось бокового / Инверсия бокового:**
  accelerometer-based sideways gestures
- **Скорость бокового / Порог бокового / Сглаж. бокового:**
  lateral movement controls

## Slow-aim calibration

1. In a game, first disable **Боковое управление** to isolate the gyro.
2. Set **Мёртвая зона** to 2–4 mrad/s. If the camera drifts at rest,
   raise it by 1 mrad/s until it stops.
3. Start **Порог игры** at 4800. Rotate the console very slowly. If the
   game's view stays still, increase it one step (800) at a time until
   the smallest deliberate turn reliably moves the view. Use the minimum
   such value. Too high gives jerky start/stop.
4. Try **Сглаживание** 0–10ms if small movements feel sluggish.
5. Adjust **Гироскоп X/Y** for overall turning speed and
   **Ускорение поворота** separately for fast sweeps.

The gyro senses *angular velocity*, not absolute angle; the game
still imposes its own stick deadzone, response curve and maximum turn
speed. The sideways accelerometer responds to acceleration, not
constant-speed translation, which cannot be reliably reconstructed
without a tracked position reference.

## Installation

Download the successful **GYROSTICK-v0.8-RU-MICRO-AIM** artifact
from GitHub Actions. Inside it:

- `atmosphere/contents/4200000047595354/exefs.nsp`
- `atmosphere/contents/4200000047595354/flags/boot2.flag`
- `switch/.overlays/GyroStick.ovl`
- GPL source code and license.

Copy/replace ONLY `exefs.nsp` and `GyroStick.ovl` if upgrading.
Keep the existing `boot2.flag`; do not remove all
`atmosphere/contents`. Fully reboot Atmosphère.

**ZL+ZR+X** toggles motion control; it does *not* launch an overlay.
Open Tesla with its own configured shortcut (typically
L + D-Pad Down + R3), then choose GyroStick.

For a hard HID proxy failure, remove ONLY
`atmosphere/contents/4200000047595354/flags/boot2.flag`
using independent SD access and reboot.

## Implementation and testing

- Native Joy-Con/handheld right-side SixAxis sensor, optional SevenSix
  fallback; no modification to the game's own executable.
- All injected samples are written to a per-client private HID view,
  never to Nintendo's real HID shared memory.
- Host tests include 0.004 rad/s input (0.229 degrees/second),
  deadzone suppression, direction reversal, immediate stop,
  radial analog gate, physical-stick priority and sideways-input cases.
- Sanitizers and cross-compilation are verified in CI, **not yet
  measured on real Nintendo Switch for this v0.8 release**.

Based on GPL-3.0 Console Gyro Bridge at pinned commit
`4ebc2d8338565ef8a72de9c606e9ac280ba2ace4`;
Tesla Overlay based on libtesla. Modified source and license
are distributed together with the build.
