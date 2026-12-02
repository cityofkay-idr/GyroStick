# GyroStick

Nintendo Switch gyro-to-stick project.

## Current status — dual diagnostic v0.2

Read-only homebrew. **No remapping, no HID interception, no sysmodule installation.**

Displays two streams **simultaneously**:

1. **Joy-Con / Pro Controller:** SixAxis angular velocity X/Y/Z and sampling number.
2. **Console-associated SevenSixAxis stream:** fused motion data (fields 3–5) and sampling number, plus initialization result codes and at-rest status.

**Important:** The SevenSixAxis stream combines console and controller sensor information. It is *not* guaranteed to be an independent raw console IMU readout. The field mapping is inferred from a community implementation and should be validated experimentally. The console has its own physical IMU, but accessing that data in isolation may require a different method.

The official switchbrew SevenSixAxis sample enables VR mode. This diagnostic follows that procedure when starting the stream and restores the mode on normal exit. If a given Homebrew Menu context rejects the request, the error is displayed without installing anything.

## Download / Build

Open [GitHub Actions](https://github.com/cityofkay-idr/GyroStick/actions/workflows/build.yml). Select the most recent successful **Build GyroStick NRO** run and download its **GyroStick-diagnostic-nro** artifact (ZIP). Extract \`GyroStick.nro\`.

The workflow uses devkitPro/devkitA64 and libnx to build an NRO on GitHub. No computer compiler setup is required.

## Install / Test

1. Copy \`GyroStick.nro\` to \`sdmc:/switch/GyroStick.nro\`.
2. Launch through Homebrew Menu, preferably using full application memory.
3. Observe **both** controller and fused-console sections at once.
4. Rotate the whole console with Joy-Cons attached: record values and whether sample numbers increment.
5. Detach Joy-Cons and keep them stationary while moving the tablet alone; check whether the SevenSix sample changes (a useful first separation test).
6. For docked mode, check Joy-Con / Pro Controller; note the docked tablet cannot readily be moved for an isolated sensor test.
7. Record any displayed error codes if the stream fails.

Controls: **X** switch Joy-Con side (when dual style is available), **Y** rescan controller, **B** reinitialize fused console stream, **PLUS** exit.

## Known limitations and safeguards

- Console SevenSix reports a combined/fused motion stream, not independently proven isolated tablet gyroscope values.
- Direct gyro readings from the right Joy-Con when attached in Handheld style are limited by the libnx single-handle API; detached JoyDual permits separate handles.
- A Homebrew Menu instance launched in applet mode may limit some HID/VR calls; if a stream fails, try application-memory launch.
- VR mode is enabled only during the running diagnostic if the system accepts the request, and normally disabled on exit.
- All error codes and stale vs updating samples are displayed.
- The app does not change inputs, install modules, or update firmware.

## References

- [switchbrew libnx hid.h](https://github.com/switchbrew/libnx/blob/master/nx/include/switch/services/hid.h)
- [Official switch-examples SevenSixAxis](https://github.com/switchbrew/switch-examples/tree/master/hid/sevensixaxis)
- [Console Gyro Bridge, community field mapping](https://github.com/Pianist13r/console-gyro-bridge)
