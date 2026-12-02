#ifndef GYROSTICK_LOGGER_H
#define GYROSTICK_LOGGER_H

#include <switch.h>
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    FILE *file;
    char path[192];
    char filename[96];
    unsigned rows;
    unsigned bytes;
    u64 begin_ticks;
    u64 last_flush_ms;
    int error_code;
    bool full;
} DiagnosticLogger;

typedef struct {
    const char *phase;
    u32 controller_style;
    u32 controller_id;
    int joy_index;
    bool joy_active;
    u32 joy_error;
    size_t joy_count;
    HidSixAxisSensorState joy;
    bool joy_updated;
    float joy_ang_accel[3];
    // Second physical controller / Joy-Con sensor, if available.
    bool joy2_active;
    u32 joy2_id, joy2_style, joy2_error;
    size_t joy2_count;
    HidSixAxisSensorState joy2;
    bool joy2_updated;
    float joy2_ang_accel[3];

    bool console_initialized;
    bool console_started;
    u32 init_error, vr_error, reset_error, start_error, read_error;
    size_t fused_count;
    HidSevenSixAxisSensorState fused;
    bool fused_updated;
    bool rest_valid;
    bool at_rest;
    s32 stick_x, stick_y;
} DiagnosticSample;

// Starts a new, non-overwriting CSV log on the SD card.
bool logger_start(DiagnosticLogger *logger);
void logger_event(DiagnosticLogger *logger, const char *event);
void logger_sample(DiagnosticLogger *logger, const DiagnosticSample *sample);
void logger_stop(DiagnosticLogger *logger);
const char *logger_status(const DiagnosticLogger *logger);
u64 logger_elapsed_ms(const DiagnosticLogger *logger);

#endif
