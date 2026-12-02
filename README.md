# GyroStick — Nintendo Switch Motion Diagnostic

**v0.4: read-only, visual diagnostics.** Does not inject analog-stick input or install a sysmodule.

## Download

[Latest successful GitHub Actions run](https://github.com/cityofkay-idr/GyroStick/actions/workflows/build.yml): download \`GyroStick-diagnostic-nro\` from **Artifacts**, extract \`GyroStick.nro\`, and copy to \`sdmc:/switch/GyroStick.nro\` over FTP.

## What's on the screen

- **STEP 1/4** always shows the currently selected test. Press **L** to advance; the confirmation stays visible for about 2 seconds.
- **[1] Controller** and **[2] Controller** are independent physical SixAxis handles when available. In paired Joy-Con style, the left and right Joy-Cons can produce separate readings. If one is unavailable, it displays **OFFLINE**, not invented zeros.
- **[3] Console/FUSED SEVENSIX** is a separate **fused** stream. Its values are **not confirmed to be an isolated raw tablet gyroscope**.
- **Rotate** and **Motion** bars show filtered magnitude. Gyroscope X/Y/Z is in rad/s. Controller **Accel X/Y/Z** is raw acceleration from libnx; it includes gravity and motion. \`|Accel|\` is the magnitude of acceleration.
- **|AngAccel|** is angular acceleration in rad/s², **estimated** as the time derivative of the angular velocity, low-pass filtered for display. This is not a separate physical sensor. Under vibration, numerical differentiation may be noisy.

**Controls:** \`L\` next phase; \`A\` stop/save recording or start a new one; \`X\` or \`Y\` rescan controllers; \`B\` restart fused stream; \`+\` exit. Both controllers are shown simultaneously when possible: no need to switch Joy-Con sides.

### Four test phases

1. **STILL**: leave console and Joy-Con still ~10 seconds.
2. **BOTH_MOVE**: rotate tablet with Joy-Cons attached ~10 seconds.
3. **TABLET_ONLY**: leave detached Joy-Con still and move tablet ~10 seconds.
4. **JOYCON_ONLY**: leave tablet still and move detached Joy-Con ~10 seconds.

Try attaching and removing Joy-Cons several times, allowing a second for automatic rescanning. Note that **handheld** and **detached** controllers have different supported NPAD styles. If a detached Joy-Con is unpaired or has not been recognized as an active controller, its motion cannot be read through SixAxis yet.

## CSV log

On application startup a fresh session starts in:

\`sdmc:/switch/GyroStick/logs/gyro_YYYYMMDD_HHMMSS_NNN.csv\`

Files are not overwritten. The logger flushes periodically and on exit; stop with \`+\` before transferring. Logs include separate fields for both controller sensors, acceleration, angular acceleration, right-stick values, fused data, phase markers, errors and sample numbers. Default sample rate is ~16–20 Hz. Each session caps at 6000 rows or 2 MiB.

**Privacy:** Logs are local; no network transmission occurs. To analyze a test, retrieve its CSV using FTP and attach it to the conversation.

## Caveats

- Fused SevenSix fields are not rigorously documented. We will not interpret these values as a raw console gyro until independently verified.
- On normal exit, any VR mode set for SevenSix is disabled; crash or abnormal termination may prevent cleanup.
- This version has not yet been validated on actual Switch hardware beyond the earlier v0.3 test, even if the GitHub build succeeds.

## References

- [libnx HID API](https://github.com/switchbrew/libnx/blob/master/nx/include/switch/services/hid.h)
- [switchbrew SixAxis/SevenSix example](https://github.com/switchbrew/switch-examples/tree/master/hid/sevensixaxis)
- [Console Gyro Bridge](https://github.com/Pianist13r/console-gyro-bridge)
