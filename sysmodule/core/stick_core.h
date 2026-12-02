#ifndef GYROSTICK_STICK_CORE_H
#define GYROSTICK_STICK_CORE_H

#include <stdbool.h>
#include <stdint.h>

// Platform-neutral logic. Input and output are ordinary values; this does NOT
// install a HID MITM or touch Nintendo's live HID shared memory.
typedef struct {
    uint64_t buttons;
    int32_t left_x, left_y;
    int32_t right_x, right_y;
    uint32_t attributes;
    uint64_t sampling_number;
} GyroStickPad;

typedef struct {
    float yaw_rads;     // angular velocity from selected gyro source
    float pitch_rads;
    uint64_t timestamp_ms;
    bool valid;
} GyroStickMotion;

typedef struct {
    bool enabled;            // disabled by default
    float sensitivity;       // stick units per rad/s
    float angular_deadzone;  // rad/s
    float smoothing;         // 0..1: portion of new value, 1=instant
    int32_t stick_limit;     // typically 32767
    uint32_t max_age_ms;     // e.g. 150
    bool combine_physical;   // add to physical right stick
} GyroStickConfig;

typedef struct {
    float x, y;
    bool has_filter;
} GyroStickFilter;

GyroStickConfig gyrostick_default_config(void);
void gyrostick_reset(GyroStickFilter *f);

// Only changes right_x/right_y in a *copy* and only if enabled and motion is
// fresh. On disabled or unavailable motion, it preserves the exact original
// right stick. Buttons, left stick, attrs, sample number never change.
bool gyrostick_apply(GyroStickPad *copy, const GyroStickMotion *motion,
                     const GyroStickConfig *config, GyroStickFilter *filter,
                     uint64_t now_ms);

#endif
