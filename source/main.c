// GyroStick v0.2 - read-only dual motion diagnostic.
// Source 1: Joy-Con / Pro Controller SixAxisSensor.
// Source 2: console/combined SevenSixAxisSensor (fused; NOT isolated tablet IMU).
// This program does not hook HID, remap inputs, or install sysmodules.
#include <switch.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    bool active;
    HidNpadIdType id;
    HidNpadStyleTag style;
    HidSixAxisSensorHandle handle;
    int index;
    int count;
    Result last_error;
    u64 last_sample;
} ControllerSensor;

typedef struct {
    bool initialized;
    bool vr_on;
    bool started;
    Result init_result;
    Result vr_result;
    Result reset_result;
    Result start_result;
    Result read_result;
    u64 last_sample;
    u64 timestamp;
} ConsoleSensor;

static void controller_stop(ControllerSensor *sensor) {
    if (sensor->active) hidStopSixAxisSensor(sensor->handle);
    sensor->active = false;
}

static void controller_open(ControllerSensor *s, bool right) {
    controller_stop(s);
    s->style = 0;
    s->count = 0;
    s->last_sample = 0;
    s->last_error = 0;

    HidNpadIdType id = HidNpadIdType_Handheld;
    u32 supported = hidGetNpadStyleSet(id);
    HidNpadStyleTag style = HidNpadStyleTag_NpadHandheld;
    if (!(supported & HidNpadStyleTag_NpadHandheld)) {
        id = HidNpadIdType_No1;
        supported = hidGetNpadStyleSet(id);
        if (supported & HidNpadStyleTag_NpadFullKey)
            style = HidNpadStyleTag_NpadFullKey;
        else if (supported & HidNpadStyleTag_NpadJoyDual)
            style = HidNpadStyleTag_NpadJoyDual;
        else
            return;
    }

    HidSixAxisSensorHandle handles[2] = {0};
    const int count = style == HidNpadStyleTag_NpadJoyDual ? 2 : 1;
    s->last_error = hidGetSixAxisSensorHandles(handles, count, id, style);
    if (R_FAILED(s->last_error)) return;

    const int index = count == 2 && right ? 1 : 0;
    s->last_error = hidStartSixAxisSensor(handles[index]);
    if (R_FAILED(s->last_error)) return;

    s->id = id;
    s->style = style;
    s->handle = handles[index];
    s->index = index;
    s->count = count;
    s->active = true;
}

static const char *controller_name(const ControllerSensor *s) {
    if (!s->active) return "No active controller sensor";
    switch (s->style) {
        case HidNpadStyleTag_NpadHandheld: return "Handheld (Joy-Con style)";
        case HidNpadStyleTag_NpadJoyDual:
            return s->index == 0 ? "Joy-Con LEFT" : "Joy-Con RIGHT";
        case HidNpadStyleTag_NpadFullKey: return "Pro / FullKey";
        default: return "Unknown controller";
    }
}

static void console_stop(ConsoleSensor *s) {
    if (s->started) hidStopSevenSixAxisSensor();
    s->started = false;
    if (s->vr_on) appletSetVrModeEnabled(false);
    s->vr_on = false;
    if (s->initialized) hidFinalizeSevenSixAxisSensor();
    s->initialized = false;
}

static void console_open(ConsoleSensor *s) {
    memset(s, 0, sizeof(*s));
    s->init_result = hidInitializeSevenSixAxisSensor();
    if (R_FAILED(s->init_result)) return;
    s->initialized = true;

    // Official switch-examples uses VR mode with SevenSixAxisSensor.
    // VR mode is restored on exit; failures are shown instead of crashing.
    s->vr_result = appletSetVrModeEnabled(true);
    s->vr_on = R_SUCCEEDED(s->vr_result);
    s->reset_result = hidResetSevenSixAxisSensorTimestamp();
    s->start_result = hidStartSevenSixAxisSensor();
    s->started = R_SUCCEEDED(s->start_result);
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    ControllerSensor controller = {0};
    ConsoleSensor tablet = {0};
    bool right = true;
    controller_open(&controller, right);
    console_open(&tablet);

    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) break;
        if (down & HidNpadButton_X) {
            right = !right;
            controller_open(&controller, right);
        }
        if (down & HidNpadButton_Y) controller_open(&controller, right);
        if (down & HidNpadButton_B) {
            console_stop(&tablet);
            console_open(&tablet);
        }

        if (controller.active &&
            !(hidGetNpadStyleSet(controller.id) & controller.style))
            controller_open(&controller, right);

        consoleClear();
        printf("GyroStick v0.2  -  TWO SENSOR STREAMS\n");
        printf("+ Exit | X Joy-Con side | Y Rescan | B Restart console\n\n");

        printf("1. CONTROLLER SENSOR\n");
        printf("Source: %s\n", controller_name(&controller));
        printf("Status: %s   err: 0x%08X\n",
            controller.active ? "STARTED" : "UNAVAILABLE", controller.last_error);
        if (controller.active) {
            HidSixAxisSensorState joy = {0};
            if (hidGetSixAxisSensorStates(controller.handle, &joy, 1) > 0) {
                const bool advancing = joy.sampling_number != controller.last_sample;
                controller.last_sample = joy.sampling_number;
                printf("Gyro X:%+8.4f Y:%+8.4f Z:%+8.4f rad/s\n",
                    joy.angular_velocity.x, joy.angular_velocity.y,
                    joy.angular_velocity.z);
                printf("Sample: %llu   %s\n",
                    (unsigned long long)joy.sampling_number,
                    advancing ? "UPDATING" : "UNCHANGED");
            } else {
                printf("No SixAxis sample received.\n");
            }
        }
        printf("\n2. CONSOLE SENSOR (SevenSix, FUSED)\n");
        printf("Init: 0x%08X  VR: 0x%08X\n", tablet.init_result, tablet.vr_result);
        printf("Reset:0x%08X  Start:0x%08X\n",
            tablet.reset_result, tablet.start_result);
        if (tablet.started) {
            HidSevenSixAxisSensorState state = {0};
            size_t count = 0;
            tablet.read_result = hidGetSevenSixAxisSensorStates(&state, 1, &count);
            if (R_SUCCEEDED(tablet.read_result) && count > 0) {
                const bool advancing = state.sampling_number != tablet.last_sample;
                tablet.last_sample = state.sampling_number;
                tablet.timestamp = state.timestamp0;
                // Layout inferred from the public console-gyro-bridge implementation.
                // These are fused stream fields, not direct tablet-only registers.
                printf("Raw [3..5] motion (approx rad/s):\n");
                printf("X:%+8.4f Y:%+8.4f Z:%+8.4f\n",
                    state.unk_x18[3], state.unk_x18[4], state.unk_x18[5]);
                printf("Sample: %llu   %s\n",
                    (unsigned long long)state.sampling_number,
                    advancing ? "UPDATING" : "UNCHANGED");
                bool resting = false;
                Result rest_result = hidIsSevenSixAxisSensorAtRest(&resting);
                if (R_SUCCEEDED(rest_result))
                    printf("Console sensor at rest: %s\n", resting ? "YES" : "NO");
            } else {
                printf("No SevenSix data (read err 0x%08X).\n", tablet.read_result);
            }
        } else {
            printf("Console stream could not start. Press B to retry.\n");
        }

        HidAnalogStickState stick = padGetStickPos(&pad, 1);
        printf("\nRight stick: X:%6ld Y:%6ld\n", (long)stick.x, (long)stick.y);
        printf("\nSevenSix is fused; not a pure console IMU readout.\n");
        printf("Diagnostic only: no input modification or sysmodule.\n");
        consoleUpdate(NULL);
        svcSleepThread(50000000LL);
    }

    console_stop(&tablet);
    controller_stop(&controller);
    consoleExit(NULL);
    return 0;
}
