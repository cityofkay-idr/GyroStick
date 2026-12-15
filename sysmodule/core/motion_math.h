#ifndef GYROSTICK_MOTION_MATH_H
#define GYROSTICK_MOTION_MATH_H
#include "gyro_config.h"
#include "precision_math.h"
#include <stdbool.h>
#include <stdint.h>

#define GS_MOTION_BUFFER 64
typedef struct {
    uint64_t timestamp_ms;
    float wx, wy, wz;        // rad/s for sticks; raw turns/s only in isolated mouse path
    float ax, ay, az;        // accelerometer (raw sensor units)
    bool valid;
    float linear_g[3];  // gravity-corrected acceleration captured at same timestamp
    bool linear_valid;
    float sensor_dt_s; // actual sensor interval, zero if unknown; freshness uses timestamp_ms
    uint64_t report_id; // nonzero accepted precision identity, independent of wall time
} GsMotion;

typedef struct {
    GsMotion samples[GS_MOTION_BUFFER];
    unsigned next;
    unsigned count;
    uint64_t latest_ms, last_calc_ms;
    float smoothed_x, smoothed_y;
    float previous_x,previous_y;
    uint64_t previous_sample_ms,previous_report_id;
    bool filtering;
    bool gravity_valid;
    float gravity_ref[3];    // low-pass estimate, same units as sensor (G or m/s^2)
    float gravity_norm;      // units of 1g, normalizes different HID sources
    float lateral_filtered;  // horizontal camera contribution from acceleration
    uint64_t lateral_last_calc_ms;
    float lateral_filtered_y;
    uint64_t lateral_last_calc_y_ms;
    float lateral_velocity[2]; // leaky velocity gesture (m/s approximation)
    uint64_t lateral_last_sample_ms,lateral_last_report_id;
    bool stick_active;           // exclusive stick ownership
    uint32_t mode;               // 0=idle, 1=stick, 3=gyro
    // Calibrate stationary gyro bias; do not mistake angular velocity for an absolute angle.
    float gyro_bias[3];
    float yaw_reference_sign;      // stabilize signed yaw across posture changes
    uint32_t calibration_state;    // 0=not calibrated, 2=ready (pending lives in scheduler)
    bool yaw_reference_valid;
    float last_input_mrad;
    float last_output_radius;
    float diag_mapped_x,diag_mapped_y,diag_filtered_x,diag_filtered_y,diag_cut_x,diag_cut_y;
    float last_pre_x,last_pre_y; // combined gyro+gesture before game AD
    bool precision_kernel; // device stick path only; legacy mouse path unchanged
    GsRateFilter rate_filter;
    float precision_accel; // cached for repeated HID reads of one sample
} GsMotionMath;

// Shared exclusive ownership predicate: math and calibration must agree.
static inline bool gs_stick_owns(bool previous,float magnitude,float engage) {
    return magnitude>=engage || (previous && magnitude>engage*0.60f);
}
void gs_math_reset(GsMotionMath *);
void gs_math_restart_motion(GsMotionMath *); // retains completed calibration
bool gs_math_push(GsMotionMath *,const GsMotion *);
bool gs_math_apply(GsMotionMath *, const GyroStickSettings *,
                   uint64_t now_ms,int physical_x,int physical_y,
                   int *out_x,int *out_y);
#endif
