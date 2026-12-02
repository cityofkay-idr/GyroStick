#ifndef GYROSTICK_MOTION_MATH_H
#define GYROSTICK_MOTION_MATH_H
#include "gyro_config.h"
#include <stdbool.h>
#include <stdint.h>

#define GS_MOTION_BUFFER 64
typedef struct {
    uint64_t timestamp_ms;
    float wx, wy, wz;        // gyroscope, rad/s
    float ax, ay, az;        // accelerometer (raw sensor units)
    bool valid;
} GsMotion;

typedef struct {
    GsMotion samples[GS_MOTION_BUFFER];
    unsigned next;
    unsigned count;
    uint64_t latest_ms, last_calc_ms;
    float smoothed_x, smoothed_y;
    float previous_x,previous_y;
    uint64_t previous_sample_ms;
    bool filtering;
} GsMotionMath;

void gs_math_reset(GsMotionMath *);
bool gs_math_push(GsMotionMath *,const GsMotion *);
bool gs_math_apply(GsMotionMath *, const GyroStickSettings *,
                   uint64_t now_ms,int physical_x,int physical_y,
                   int *out_x,int *out_y);
#endif
