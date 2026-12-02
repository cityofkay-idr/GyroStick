// GyroStick v0.3 - non-invasive dual motion diagnostic with local CSV logs.
// Controller SixAxis plus fused SevenSix (NOT an independent console IMU).
// No HID interception, controller emulation, sysmodule, or network access.
#include <switch.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "logger.h"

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
    int count = style == HidNpadStyleTag_NpadJoyDual ? 2 : 1;
    s->last_error = hidGetSixAxisSensorHandles(handles, count, id, style);
    if (R_FAILED(s->last_error)) return;

    int index = count == 2 && right ? 1 : 0;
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

    // Follow libnx's official SevenSix example; undo VR mode on normal exit.
    s->vr_result = appletSetVrModeEnabled(true);
    s->vr_on = R_SUCCEEDED(s->vr_result);
    s->reset_result = hidResetSevenSixAxisSensorTimestamp();
    s->start_result = hidStartSevenSixAxisSensor();
    s->started = R_SUCCEEDED(s->start_result);
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    ControllerSensor controller = {0};
    ConsoleSensor tablet = {0};
    DiagnosticLogger logger = {0};
    const char *phases[] = {
        "STILL", "BOTH_MOVE", "TABLET_ONLY", "JOYCON_ONLY"
    };
    unsigned phase_index = 0;
    bool right = true;

    controller_open(&controller, right);
    console_open(&tablet);
    logger_start(&logger);  // Always try to record a new session at app startup.

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) break;

        if (down & HidNpadButton_A) {
            if (logger.file) {
                logger_event(&logger, "MANUAL_STOP");
                logger_stop(&logger);
            } else {
                logger_start(&logger); // New unique file, never overwrite old data.
            }
        }
        if (down & HidNpadButton_L) {
            phase_index = (phase_index + 1) % 4;
            static const char *events[] = {
                "PHASE_STILL", "PHASE_BOTH_MOVE",
                "PHASE_TABLET_ONLY", "PHASE_JOYCON_ONLY"
            };
            logger_event(&logger, events[phase_index]);
        }
        if (down & HidNpadButton_X) {
            right = !right;
            controller_open(&controller, right);
            logger_event(&logger, "TOGGLE_CONTROLLER_SENSOR");
        }
        if (down & HidNpadButton_Y) {
            controller_open(&controller, right);
            logger_event(&logger, "RESCAN_CONTROLLER");
        }
        if (down & HidNpadButton_B) {
            console_stop(&tablet);
            console_open(&tablet);
            logger_event(&logger, "RESTART_FUSED_STREAM");
        }
        if (controller.active &&
            !(hidGetNpadStyleSet(controller.id) & controller.style)) {
            controller_open(&controller, right);
            logger_event(&logger, "CONTROLLER_DISCONNECTED");
        }

        DiagnosticSample sample = {0};
        sample.phase = phases[phase_index];
        sample.controller_id = controller.active ? (u32)controller.id : 0;
        sample.controller_style = (u32)controller.style;
        sample.joy_index = controller.index;
        sample.joy_active = controller.active;
        sample.joy_error = controller.last_error;

        if (controller.active) {
            sample.joy_count = hidGetSixAxisSensorStates(
                controller.handle, &sample.joy, 1);
            if (sample.joy_count) {
                sample.joy_updated = sample.joy.sampling_number != controller.last_sample;
                controller.last_sample = sample.joy.sampling_number;
            }
        }

        sample.console_initialized = tablet.initialized;
        sample.console_started = tablet.started;
        sample.init_error = tablet.init_result;
        sample.vr_error = tablet.vr_result;
        sample.reset_error = tablet.reset_result;
        sample.start_error = tablet.start_result;
        if (tablet.started) {
            size_t total = 0;
            tablet.read_result = hidGetSevenSixAxisSensorStates(
                &sample.fused, 1, &total);
            sample.read_error = tablet.read_result;
            if (R_SUCCEEDED(tablet.read_result) && total > 0) {
                sample.fused_count = total;
                sample.fused_updated =
                    sample.fused.sampling_number != tablet.last_sample;
                tablet.last_sample = sample.fused.sampling_number;
            }
            bool at_rest = false;
            Result rest = hidIsSevenSixAxisSensorAtRest(&at_rest);
            sample.rest_valid = R_SUCCEEDED(rest);
            sample.at_rest = at_rest;
        }

        HidAnalogStickState stick = padGetStickPos(&pad, 1);
        sample.stick_x = stick.x;
        sample.stick_y = stick.y;
        logger_sample(&logger, &sample);

        consoleClear();
        printf("GyroStick v0.3 - DUAL SENSOR + CSV LOG\n");
        printf("+ exit | A log on/off | L phase | X side\n");
        printf("Y rescan Joy-Con | B restart console stream\n");
        printf("Log: %s  rows: %u  err: %d\n",
            logger_status(&logger), logger.rows, logger.error_code);
        printf("File: %s\n", logger.filename[0] ? logger.filename : "(not created)");
        printf("Phase: %s\n\n", sample.phase);

        printf("1. CONTROLLER: %s\n", controller_name(&controller));
        printf("Status: %s   error: 0x%08X\n",
            sample.joy_active ? "STARTED" : "UNAVAILABLE", sample.joy_error);
        if (sample.joy_count) {
            printf("Gyro X:%+8.4f Y:%+8.4f Z:%+8.4f rad/s\n",
                sample.joy.angular_velocity.x, sample.joy.angular_velocity.y,
                sample.joy.angular_velocity.z);
            printf("Sample: %llu   %s\n",
                (unsigned long long)sample.joy.sampling_number,
                sample.joy_updated ? "UPDATING" : "UNCHANGED");
        } else {
            printf("No SixAxis sample.\n");
        }

        printf("\n2. CONSOLE / FUSED SEVENSIX\n");
        printf("Init:0x%08X  VR:0x%08X\n", sample.init_error, sample.vr_error);
        printf("Reset:0x%08X  Start:0x%08X\n",
            sample.reset_error, sample.start_error);
        if (sample.fused_count) {
            // Community-inferred field order, not raw isolated tablet IMU.
            printf("Raw[3..5] X:%+8.4f Y:%+8.4f Z:%+8.4f\n",
                sample.fused.unk_x18[3], sample.fused.unk_x18[4],
                sample.fused.unk_x18[5]);
            printf("Sample: %llu   %s\n",
                (unsigned long long)sample.fused.sampling_number,
                sample.fused_updated ? "UPDATING" : "UNCHANGED");
        } else {
            printf("No SevenSix sample. Read err:0x%08X\n", sample.read_error);
        }
        if (sample.rest_valid)
            printf("At rest: %s\n", sample.at_rest ? "YES" : "NO");

        printf("\nRight stick: X:%6ld Y:%6ld\n",
            (long)sample.stick_x, (long)sample.stick_y);
        printf("CSV path: sdmc:/switch/GyroStick/logs/\n");
        printf("Fused stream != verified tablet-only gyro.\n");
        consoleUpdate(NULL);
        svcSleepThread(50000000LL);
    }

    logger_event(&logger, "NORMAL_EXIT");
    logger_stop(&logger);
    console_stop(&tablet);
    controller_stop(&controller);
    consoleExit(NULL);
    return 0;
}
