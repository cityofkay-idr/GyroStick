# GyroStick

Nintendo Switch gyro-to-stick project.

## Current status — logging diagnostic v0.3

**Read-only homebrew.** It does not intercept game HID, emulate controllers, install a system module, or transmit information over the network.

Displays and **records both motion streams simultaneously**:

- Controller: Joy-Con / Pro Controller SixAxis angular velocity X/Y/Z (rad/s), acceleration, controller style, sample number and availability.
- Console-associated SevenSixAxis: fused motion array fields \`unk_x18[3..5]\`, sample number, stream initialization/read error codes and "at rest" state.
- Right-stick X/Y position, relative elapsed milliseconds, and named test phases.

**Important:** SevenSixAxis is *not* a verified isolated raw tablet IMU readout. It combines console/controller motion information. Logging both streams allows us to test whether they react independently, but does not in itself prove the origin of a fused sample.

## Build / Download

Open [GitHub Actions](https://github.com/cityofkay-idr/GyroStick/actions/workflows/build.yml). Select the newest **successful** Build GyroStick NRO run. Download the **GyroStick-diagnostic-nro** artifact (ZIP), extract \`GyroStick.nro\`.

Build uses devkitPro/devkitA64 and libnx.

## Installation

Copy \`GyroStick.nro\` to \`sdmc:/switch/GyroStick.nro\` (replacing previous versions), then launch via Homebrew Menu, preferably with full application memory.

The app automatically starts a fresh, uniquely named session file:

\`sdmc:/switch/GyroStick/logs/gyro_YYYYMMDD_HHMMSS_000.csv\`

If the clock is invalid, filenames use \`no_clock\` with a numeric suffix. Existing session files are **never deliberately overwritten**.

- **A:** stop and save the current recording, or start a new file if stopped.
- **L:** advance the test-phase marker: \`STILL\` → \`BOTH_MOVE\` → \`TABLET_ONLY\` → \`JOYCON_ONLY\` → repeat.
- **X:** change Joy-Con side where the connected controller style supports it.
- **Y:** rescan controller.
- **B:** restart fused console motion stream.
- **PLUS:** exit normally, flush and close the file.

Recording samples approximately every 50–60 ms (around 17–20 Hz, depending on rendering and filesystem), up to **6000 rows or 2 MiB** per session, whichever comes first (usually around 5 minutes). Flushes at least every 1 second and on phase/event changes. On the screen, the **Log** status and row count indicate whether data is saved. The CSV contains event rows (START, phase changes, reconnection, error-related actions, NORMAL_EXIT) alongside samples. A write failure prints \`WRITE ERROR\` and the numeric error code, and stops recording.

## Suggested test procedure

1. Launch app; see **Log: RECORDING** and increasing **rows**.
2. **STILL:** keep console + Joy-Cons still for ~10 seconds.
3. Press **L** → **BOTH_MOVE:** gently rotate the entire handheld console for ~10 seconds.
4. Detach Joy-Cons; leave them on a table. Press **Y** to rescan, then **L** → **TABLET_ONLY**, and rotate only the tablet for ~10 seconds. If disconnected controls do not let you press buttons, choose the phase *before* detaching.
5. Press **L** → **JOYCON_ONLY:** hold the tablet still and move only the paired Joy-Con/Pro Controller for ~10 seconds.
6. Press **PLUS** to close the session.
7. Use an SD-card reader or USB/FTP homebrew tool to retrieve the file and attach the **CSV** to the ChatGPT conversation. You do not need to copy numbers manually.

If the Homebrew Menu environment prevents SevenSix initialization or SD writes, report the visible hexadecimal / decimal error codes. A single diagnostic run is not proof that this fused stream comes from a separate console sensor.

## Safety

- No network upload; sharing the CSV is a manual decision.
- No HID hooks, input remapping, sysmodule, firmware updates, or memory patches.
- Never remove the SD card while the console is writing. Finish with PLUS first.
- SevenSix VR mode is attempted as in the official libnx sample and restored on normal exit. Abnormal termination may prevent cleanup.

## References

- [switchbrew libnx HID](https://github.com/switchbrew/libnx/blob/master/nx/include/switch/services/hid.h)
- [switchbrew SevenSix example](https://github.com/switchbrew/switch-examples/tree/master/hid/sevensixaxis)
- [Console Gyro Bridge (community field mapping)](https://github.com/Pianist13r/console-gyro-bridge)
