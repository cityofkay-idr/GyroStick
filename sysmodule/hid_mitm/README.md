# GyroStick v0.9 — Deadzone 32k, orientation and calibration (experimental)

**Goal:** convert the stock Nintendo Switch controller gyro to virtual right
analog-stick motion even when a game does not support gyroscope aiming.
This is an Atmosphère HID MITM extension; the game is not modified.

## v0.9 changes from v0.8

- Expanded **Порог игры (AD)** from 0..16000 to **0..32000** of the
  32767-per-axis stick range.
- Russian controls **Порог грубо** (1600-unit increments), **Порог точно**
  (80-unit increments) and **Запас порога** (0..4000, extra margin beyond
  the game's deadzone; effective floor capped at 32600).
- Optional **Форма порога**: **Круг** (radial; recommended) or **По осям**
  (square / independent axis gates). Some games use a circular deadzone,
  others separate X/Y thresholds. Axis mode may create stronger diagonal
  starts and should be used only when required.
- Configurable **Ориентация**: **Обычный** (unchanged local Y/X axes),
  **Адаптивный** (player-space yaw from gyro Y/Z with gravity direction
  and relaxed yaw projection) or **По гравитации** (world-space yaw).
  Gravity is estimated with gyro propagation and accelerometer correction.
  Local mode remains the safe default; try adaptive when a console's
  flat/upright posture changes the perceived horizontal yaw response.
- **Калибровать гироскоп**: press A in the overlay with motion enabled,
  then hold the controller **still** while ~32 samples are collected
  over >=250 ms. Measurements with significant angular motion or changing
  gravity are rejected. The calibrated gyro offset is preserved across
  ZL+ZR+X toggles and brief sensor gaps, but not a full reboot or sensor
  source change. If you move during calibration it may remain pending.
  This is *gyro bias correction*, not an absolute camera-angle reset.
- Live telemetry (updated about once per second): **Скорость датчика**
  (mrad/s), **Радиус стика** (0..32767), **Калибровка** status.
  Use telemetry to distinguish absent sensor signal from a game's stick
  deadzone/response-curve restrictions.
- v5 settings ABI; verified migration of existing **v4** settings on
  read, preserving user sensitivity/deadzone values. New v5 options
  initialize safely without silently resetting existing preferences.

## Calibration and tuning

1. Open a game and enable GyroStick. In Tesla → GyroStick, turn
   **Боковое управление** OFF while diagnosing gyro issues.
2. With **Мёртвая зона** at 2–4 mrad/s, **Сглаживание** 0–10 ms, first
   choose **Форма порога: Круг**.
3. Set **Порог грубо** until a very slow purposeful movement reliably
   moves the camera. Reduce it to the smallest working value. Tune
   **Порог точно** in 80-unit increments and **Запас порога** in 200-unit
   increments if the game's response starts/stops at the threshold.
4. Try **Ориентация: Адаптивный** if turning the console upright or
   face-up produces very different behavior. Revert to **Обычный**
   if gravity tracking causes inconsistent direction in your posture.
5. Select **Калибровать гироскоп** while in game and hold the console
   stationary until **Калибровка: Готово** appears.
6. A stick output near 32000 produces nearly full-speed camera motion
   even for tiny gyro inputs; it is not a precision improvement in
   games with smaller actual deadzones. Keep the minimum reliable AD.

**Important physical limits:** The virtual right stick maximum is 32767
per axis. A game's own response curve or minimum turn speed cannot be
removed simply by scaling; too high an anti-deadzone can cause sudden,
quantized motion. Gyroscope calibration removes *rate sensor bias*, not
game deadzones or the game camera's fixed speed steps. Positional
translation cannot be derived reliably from accelerometer alone.

## Files and operation

- `atmosphere/contents/4200000047595354/exefs.nsp`
- `atmosphere/contents/4200000047595354/flags/boot2.flag`
- `switch/.overlays/GyroStick.ovl`

On upgrade, copy **exefs.nsp** and **GyroStick.ovl** only; keep the
existing boot2.flag. Fully reboot Atmosphère.

**ZL+ZR+X** toggles motion control. Open Tesla with the configured
Tesla hotkey, usually L + D-Pad Down + R3.

### Recovery

If the experimental HID MITM prevents controller operation, use
independent SD card access and remove ONLY the
`atmosphere/contents/4200000047595354/flags/boot2.flag`, then reboot.
Do not delete the parent Atmosphère contents directory.

The module is built and tested through cross-compilation, ASan/UBSan,
and synthetic gyro stream tests. Its new v0.9 orientation and
calibration behavior still require actual handheld validation.

Modified source and GNU GPL-3.0 license included with the artifact.
The underlying HID code is derived from the pinned Console Gyro Bridge
GPL-3.0 source at 4ebc2d8338565ef8a72de9c606e9ac280ba2ace4.
The overlay is based on libtesla.
