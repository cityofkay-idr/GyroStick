# GyroStick

Nintendo Switch gyro-to-stick project.

## Current status — diagnostic v0.1

The current app is **read-only**. It shows angular velocity (rad/s), acceleration and right-stick values. It does **not** emulate a controller, intercept HID, or install a sysmodule.

Supported test sources:
- Attached Joy-Cons in handheld mode
- A detached Joy-Con pair (select LEFT/RIGHT with **X**)
- A compatible Pro Controller (player 1)

The internal console sensor (SevenSixAxis) is reserved for a later test because the API has additional initialization requirements and different data semantics.

## Build without a computer

Go to **Actions → Build GyroStick NRO**. Each push to `main` triggers a build automatically. When the run succeeds, open it and download the **GyroStick-diagnostic-nro** artifact (ZIP). Extract `GyroStick.nro`.

Build toolchain: `devkitpro/devkita64:20260219`, `libnx`, `make`.

## Install and test

1. Copy `GyroStick.nro` to `sdmc:/switch/GyroStick.nro` using SD card or a trusted file-transfer tool.
2. Launch **Homebrew Menu**, open **GyroStick**.
3. Tilt/rotate the console or Joy-Con and observe gyro X/Y/Z.
4. Move the right stick and observe its X/Y.
5. Press **X** to switch Joy-Con side (in paired mode), **Y** to rescan after connecting/disconnecting, **PLUS** to quit.
6. Report any error code and whether sensor data updates in handheld and docked modes.

For the most reliable test, launch Homebrew Menu with full application memory if supported by your setup. Avoid installing experimental sysmodules until the diagnostic stage is complete.

## Safety and limitations

- Compatible with a modded Switch running an appropriate version of Atmosphere/libnx; actual runtime functionality must be tested on hardware.
- This is not a universal gyro-to-stick solution yet.
- No files are written by the program.
- Nothing is installed into `atmosphere/contents` at this stage.
- No dependencies or firmware updates are required on the Switch.

## Credits

The build system is adapted from the official [switchbrew/switch-examples](https://github.com/switchbrew/switch-examples) application template. Future HID interception work will undergo a separate compatibility and licensing review.
