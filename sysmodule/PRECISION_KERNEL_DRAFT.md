# Precision kernel — draft, not built

Parent: b8c813f567d9d83d7aa31aa7c7a3c020ffb0b12c.
No changes to installed v0.12, main or the experimental release branch.

## Data flow
* Native HID turns/s -> rad/s (2*pi); SevenSix follows the pinned Console Gyro Bridge test contract. Native delta_time and SevenSix timestamp differences supply dt, wall time supplies freshness and bounded fallback. Only new reports accepted; missed/restarted reports reset filter history.
* GamepadMotionHelpers v10, MIT, exact vendored header from tree f1a76007ec058122a4bb6f19c816c6c0c7b7f12a. The stillness calibrator works in deg/s and g, accepts a candidate after confidence threshold; do not learn while ZL or physical stick is active. Retain prior accepted bias. The first uncalibrated session uses zero bias provisionally. Constant yaw below the guard is physically indistinguishable from sensor bias, so absolute guarantees are impossible.
* JoyShockMapper GetSmoothedGyro and cutoff/recovery, MIT, pinned commit 980dc52c09fbdfb3378b04a8a1895ea3157c29e1; adapted time-weighted vector history, immediate high-speed path, then smooth radial noise cutoff, then gains. Default fast bypass threshold 5 deg/s (engineering starting point, not measured for Astroneer).
* Vector compensation L2 circle or Linf square, not independent boosts on nonzero axes. Preserves commanded direction before game's unknown transfer function. Square boundary is not a true inverse of arbitrary independent-axis curves.
* Normal and ZL share input filter; gain/AD selected independently. Mouse retains previous numerical path; no additional mouse work in this revision.
* No new settings ABI or changes to profile data compared with parent. Old gain numbers divided by 2*pi temporarily at runtime; sensor threshold now uses genuine mrad/s. Full migration, labels and tuning deferred. Same numerical gain does NOT guarantee identical behavior with changed filtering/compensation.
* Future regression: sysmodule/tests/test_precision_kernel.cpp. Native integration and hardware validation still pending. No console build or compiler execution authorized.

## Validation
Source-level review and independent executable mathematical model are distinct from testing compiled C/C++. No claim that uncompiled native tests passed.
