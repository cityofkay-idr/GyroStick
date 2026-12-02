// GyroStick v0.1 — non-invasive Joy-Con / Pro Controller gyro diagnostics.
// No HID interception and no changes to game input.
#include <switch.h>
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
} GyroSource;

static void stop_sensor(GyroSource *s) {
    if (s->active) hidStopSixAxisSensor(s->handle);
    s->active = false;
}

static const char *source_name(const GyroSource *s) {
    if (s->style == HidNpadStyleTag_NpadHandheld) return "Handheld Joy-Con";
    if (s->style == HidNpadStyleTag_NpadJoyDual)
        return s->index == 0 ? "Joy-Con pair LEFT" : "Joy-Con pair RIGHT";
    if (s->style == HidNpadStyleTag_NpadFullKey) return "Pro Controller / FullKey";
    return "No sensor";
}

static void discover_sensor(GyroSource *s, bool right_sensor) {
    stop_sensor(s);
    s->style = 0;
    s->count = 0;
    s->last_error = 0;

    HidNpadIdType id = HidNpadIdType_Handheld;
    u32 style_set = hidGetNpadStyleSet(id);
    HidNpadStyleTag style = HidNpadStyleTag_NpadHandheld;

    if (!(style_set & HidNpadStyleTag_NpadHandheld)) {
        id = HidNpadIdType_No1;
        style_set = hidGetNpadStyleSet(id);
        if (style_set & HidNpadStyleTag_NpadFullKey) {
            style = HidNpadStyleTag_NpadFullKey;
        } else if (style_set & HidNpadStyleTag_NpadJoyDual) {
            style = HidNpadStyleTag_NpadJoyDual;
        } else {
            return;
        }
    }

    HidSixAxisSensorHandle handles[2] = {0};
    int count = style == HidNpadStyleTag_NpadJoyDual ? 2 : 1;
    Result rc = hidGetSixAxisSensorHandles(handles, count, id, style);
    s->last_error = rc;
    if (R_FAILED(rc)) return;

    int index = (count == 2 && right_sensor) ? 1 : 0;
    rc = hidStartSixAxisSensor(handles[index]);
    s->last_error = rc;
    if (R_FAILED(rc)) return;

    s->id = id;
    s->style = style;
    s->handle = handles[index];
    s->index = index;
    s->count = count;
    s->active = true;
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    GyroSource gyro = {0};
    bool right_sensor = true; // The right Joy-Con is the preferred aiming source.
    discover_sensor(&gyro, right_sensor);

    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);

        if (down & HidNpadButton_Plus) break;
        if (down & HidNpadButton_X) {
            right_sensor = !right_sensor;
            discover_sensor(&gyro, right_sensor);
        }
        if (down & HidNpadButton_Y)
            discover_sensor(&gyro, right_sensor);

        // React to docking, undocking, and controller reconnections.
        if (gyro.active && !(hidGetNpadStyleSet(gyro.id) & gyro.style))
            discover_sensor(&gyro, right_sensor);

        consoleClear();
        printf("GyroStick v0.1 - diagnostic ONLY\n");
        printf("PLUS: exit   X: select Joy-Con   Y: rescan\n\n");
        printf("Source: %s\n", source_name(&gyro));
        printf("Sensor: %s  handle: 0x%08X\n",
               gyro.active ? "running" : "unavailable",
               gyro.active ? gyro.handle.type_value : 0);
        printf("Last start error: 0x%08X\n\n", gyro.last_error);

        HidAnalogStickState stick = padGetStickPos(&pad, 1);
        printf("Right stick X:%6ld   Y:%6ld\n\n", (long)stick.x, (long)stick.y);

        if (gyro.active) {
            HidSixAxisSensorState state = {0};
            size_t samples = hidGetSixAxisSensorStates(gyro.handle, &state, 1);
            if (samples > 0) {
                printf("Gyro angular velocity (rad/s):\n");
                printf("X: %+9.5f\n", state.angular_velocity.x);
                printf("Y: %+9.5f\n", state.angular_velocity.y);
                printf("Z: %+9.5f\n\n", state.angular_velocity.z);
                printf("Acceleration:\n");
                printf("X: %+9.5f  Y: %+9.5f  Z: %+9.5f\n",
                       state.acceleration.x, state.acceleration.y,
                       state.acceleration.z);
                printf("Sample: %llu\n",
                       (unsigned long long)state.sampling_number);
            } else {
                printf("No motion samples yet. Move the controller.\n");
            }
        } else {
            printf("No supported sensor detected.\n");
            printf("Connect a Joy-Con pair or Pro Controller, then press Y.\n");
        }

        printf("\nNo input is modified. No background service installed.\n");
        consoleUpdate(NULL);
        svcSleepThread(16000000LL);
    }

    stop_sensor(&gyro);
    consoleExit(NULL);
    return 0;
}
