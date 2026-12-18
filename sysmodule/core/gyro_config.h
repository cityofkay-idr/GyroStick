#ifndef GYROSTICK_CONFIG_H
#define GYROSTICK_CONFIG_H
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

#define GS_CONFIG_MAGIC UINT32_C(0x47595335)
#define GS_CONFIG_VERSION 15U
#define GS_GAIN_MIN 1000U
#define GS_GAIN_MAX 500000U
#define GS_MOUSE_GAIN_MAX 400U
#define GS_MOUSE_BUTTON_OFF 4U
#define GS_CLUTCH_OFF 9U
#define GS_CLUTCH_LEFT 0U
#define GS_STATUS_VERSION 17U
#define GS_CONFIG_PATH "sdmc:/config/gyrostick/settings-v15.bin"
#define GS_STATUS_PATH "sdmc:/config/gyrostick/status-v17.bin"
#define GS_TEST_PATH "sdmc:/config/gyrostick/test-v16.bin"
#define GS_TEST_LEASE_MS 850U
#define GS_CAPTURE_MAGIC UINT32_C(0x47534331)
#define GS_CAPTURE_COMMAND_PATH "sdmc:/config/gyrostick/capture-request.bin"
#define GS_CAPTURE_RESULT_PATH "sdmc:/config/gyrostick/capture-result.bin"
#define GS_CAPTURE_DIR "sdmc:/config/gyrostick/diagnostics"
#define GS_CAPTURE_WAIT_MS 3000U
#define GS_CAPTURE_LENGTH_MS 5000U
typedef struct {uint64_t request_ms,epoch;uint32_t magic,reserved;} GsCaptureCommand;
typedef struct {uint64_t request_ms;uint32_t magic,state,rows,dropped;} GsCaptureResult; // state: 1 armed, 2 recording, 3 saved, 4 I/O error, 5 partial, 6 empty

#define GS_SETTINGS_FIELDS 59U
#define GS_STICK_RIGHT 0U
#define GS_STICK_LEFT 1U
#define GS_TARGET_MOUSE 2U
#define GS_DIAG_POINTS 48U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t bytes;
    uint32_t generation;
    uint32_t active;            // applied when overlay saves, hotkey toggles at runtime
    uint32_t source;            // 0=auto; 1=Joy-Con/handheld, 2=console SevenSix
    uint32_t sense_x;           // stick units per rad/s, GS_GAIN_MIN..GS_GAIN_MAX
    uint32_t sense_y;
    uint32_t gyro_speed_curve_pct; // increasing gyro boost on fast turns 0..300%
    uint32_t lateral_on;          // 1 = translate accelerometer sideways into aim
    uint32_t lateral_gain;        // horizontal stick units per 1g, 0..400000
    uint32_t lateral_deadzone_mg; // lateral acceleration threshold, 0..400 mg
    uint32_t lateral_axis;        // 0=X, 1=Y, 2=Z, depends on controller
    uint32_t lateral_invert;      // 0/1
    uint32_t lateral_smoothing_ms;// acceleration smoothing time, 0..200 ms
    uint32_t deadzone_mrad;     // 0..300 milliradians/s
    uint32_t smoothing_ms;      // stick filter window, 0..200ms
    uint32_t anti_deadzone;    // 0..32000, compensates game right-stick threshold
    uint32_t stick_gate;        // stick detection threshold (300..10300), gyro OFF above it
    uint32_t stick_gain_pct;    // independent physical stick speed (50..250 %)
    uint32_t accel_boost;       // percentage boost from angular acceleration (0..100)
    uint32_t invert_x;
    uint32_t invert_y;
    uint32_t anti_deadzone_buffer; // 0..4000, margin over game's gate
    uint32_t deadzone_shape;       // 0=radial(circle), 1=square boundary, direction preserved
    uint32_t orientation_mode;     // 0=device local, 1=player/adaptive, 2=world gravity
    uint32_t calibrate_nonce;      // increments on user calibration request
    // Independent forward/backward acceleration gesture settings.
    uint32_t lateral_y_on;        // 0/1: allow translation input on right-stick Y
    uint32_t lateral_axis_y;      // 0=X, 1=Y, 2=Z sensor axis
    uint32_t lateral_gain_y;      // 0..400000, independent sensitivity
    uint32_t lateral_deadzone_y_mg; // 0..400mg, independent noise threshold
    uint32_t lateral_invert_y;    // 0/1
    uint32_t lateral_smoothing_y_ms; // 0..200ms
    uint32_t lateral_mode;        // 0=acceleration gesture, 1=damped velocity gesture
    uint32_t cursor_enabled;      // 0/1: special gyro gain while button held
    uint32_t cursor_button;       // 0=ZL 1=ZR 2=L 3=R 4=X 5=Y
    uint32_t cursor_sense_x;   // absolute stick units per rad/s
    uint32_t cursor_sense_y;
    uint32_t cursor_fast_pct;     // 0..300; override turn speed acceleration
    uint32_t cursor_anti_deadzone;// 0..32000; cursor-specific game threshold
    uint32_t diagnostics_on;      // 0/1, capture a short stick trace on demand
    uint32_t target_stick;      // 0=right, 1=left; selected physical and virtual stick
    uint32_t mouse_gain_pct;    // 25..400; internal scale 18x original
    uint32_t mouse_button;      // RMB: 0=L, 1=R, 2=ZL, 3=ZR, 4=off
    uint32_t mouse_toggle;      // 0=hold, 1=toggle on press edge
    uint32_t hud_stick,hud_clock,auto_calibrate;
    uint32_t cursor_stick_gain_pct,cursor_shape;
    uint32_t mouse_left_button; // LMB, same mapping as RMB, hold only
    uint32_t st_anti_deadzone,st_shape,st_sync,st_micro_pct;
    uint32_t cursor_st_anti_deadzone,cursor_st_micro_pct;
    uint32_t mouse_clutch_button; // Left, Right, Down, L3, R3, X, Y, ZL, ZR, OFF
    uint32_t checksum;         // FNV1a over all previous bytes
} GyroStickSettings;

typedef struct {
    int16_t input_x, input_y;  // combined before the game's deadzone mapping
    int16_t output_x, output_y; // sent to game's selected private HID stick view
} GsDiagPoint;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t active;
    uint32_t source_used;        // 0=none, 1=Joy-Con, 2=SevenSix
    uint32_t fresh;
    uint32_t control_mode;       // 0=idle, 1=stick, 3=gyro
    uint32_t sample_counter;
    uint32_t calibration_state; // 0=not calibrated, 1=collecting, 2=ready
    uint32_t gyro_mrad;         // measured magnitude of mapped gyro
    uint32_t virtual_radius;    // selected stick output magnitude 0..32767
    uint32_t trace_count;        // <=GS_DIAG_POINTS
    uint32_t trace_next;         // insertion index in ring buffer
    uint32_t diag_sequence;      // increments for each distinct motion sample
    uint32_t cursor_held;        // cursor override was used
    uint32_t trace_mode; // 0=waiting, 1=physical stick, 2=gyro, 3=cursor
    uint32_t trace_peak_radius; // maximum output observed, including between plotted samples
    GsDiagPoint trace[GS_DIAG_POINTS];
    // Live diagnostics; distinct from the old captured trace.
    uint32_t live_target,live_pad,live_sensor,live_key_down;
    uint32_t live_mouse_virtual,live_mouse_native,live_mouse_right;
    int32_t live_native_x,live_native_y,live_output_x,live_output_y;
    int32_t live_mouse_x,live_mouse_y,live_mouse_dx,live_mouse_dy;
    uint32_t live_mouse_sample,live_mouse_attributes;
    uint32_t live_mouse_result,live_mouse_activation_result,live_mouse_activated;
    uint32_t live_mouse_left,live_mouse_left_down;
    uint32_t live_sense_x,live_sense_y,live_st_gain,live_ad,live_test,live_saturated;
    uint32_t live_st_ad,live_st_micro,live_fast;
    uint32_t live_mouse_clutch;
    uint32_t applied_generation; // validated configuration currently loaded
    uint32_t test_ack; // request ID of the command actually published
    uint32_t checksum;
} GyroStickStatus;

typedef struct {uint32_t magic,stamp_ms,request_id;int32_t x,y;uint32_t target,checksum;} GsTestCommand;
uint32_t gs_step_value(uint32_t value,uint32_t step,int direction,uint32_t low,uint32_t high);
uint32_t gs_snap_value(uint32_t offset,uint32_t step,uint32_t low,uint32_t high);
bool gs_test_vector(uint32_t amplitude,uint32_t direction,int32_t *x,int32_t *y);
void gs_seal_test(GsTestCommand *);
bool gs_validate_test(const GsTestCommand *,uint32_t now_ms);
bool gs_motion_settings_changed(const GyroStickSettings *,const GyroStickSettings *);
void gs_effective_settings(const GyroStickSettings *,bool held,GyroStickSettings *);
GyroStickSettings gs_default_settings(void);
void gs_seal_settings(GyroStickSettings *);
bool gs_validate_settings(const GyroStickSettings *);
bool gs_mouse_clutch_conflict(uint32_t clutch,uint32_t click);
void gs_seal_status(GyroStickStatus *);
bool gs_validate_status(const GyroStickStatus *);
#ifdef __cplusplus
}
#endif
#endif
