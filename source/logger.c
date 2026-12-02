// CSV diagnostics written locally to Switch SD, no networking or telemetry.
#include "logger.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

// 20 Hz for 5 minutes maximum per log. A new log can be started with A.
#define MAX_ROWS 6000
#define MAX_BYTES (2U * 1024U * 1024U)
#define FOLDER "sdmc:/switch/GyroStick/logs"

static bool ensure_dir(const char *path) {
    if (mkdir(path, 0777) == 0) return true;
    return errno == EEXIST;
}

u64 logger_elapsed_ms(const DiagnosticLogger *logger) {
    if (!logger->begin_ticks) return 0;
    return armTicksToNs(armGetSystemTick() - logger->begin_ticks) / 1000000ULL;
}

static bool write_ok(DiagnosticLogger *logger, int count) {
    if (count < 0 || ferror(logger->file)) {
        logger->error_code = errno ? errno : EIO;
        logger_stop(logger);
        return false;
    }
    logger->bytes += (unsigned)count;
    return true;
}

static void flush_if_needed(DiagnosticLogger *logger, bool force) {
    if (!logger->file) return;
    u64 now = logger_elapsed_ms(logger);
    if (force || now - logger->last_flush_ms >= 1000ULL) {
        if (fflush(logger->file) != 0) {
            logger->error_code = errno ? errno : EIO;
            logger_stop(logger);
            return;
        }
        logger->last_flush_ms = now;
    }
}

bool logger_start(DiagnosticLogger *logger) {
    // Preserve any error until a new session actually starts.
    if (logger->file) logger_stop(logger);
    logger->rows = 0;
    logger->bytes = 0;
    logger->full = false;
    logger->begin_ticks = 0;
    logger->last_flush_ms = 0;
    logger->filename[0] = '\0';
    logger->path[0] = '\0';
    logger->error_code = 0;

    if (!ensure_dir("sdmc:/switch") ||
        !ensure_dir("sdmc:/switch/GyroStick") ||
        !ensure_dir(FOLDER)) {
        logger->error_code = errno ? errno : EIO;
        return false;
    }

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char stamp[32] = "no_clock";
    if (tm_now && now > 1600000000)
        strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", tm_now);

    for (unsigned i=0; i<1000; ++i) {
        snprintf(logger->filename, sizeof(logger->filename),
                 "gyro_%s_%03u.csv", stamp, i);
        snprintf(logger->path, sizeof(logger->path),
                 FOLDER "/%s", logger->filename);
        // Do not overwrite previous sessions, even with incorrect system clock.
        FILE *previous = fopen(logger->path, "rb");
        if (previous) {
            fclose(previous);
            continue;
        }
        logger->file = fopen(logger->path, "wb");
        if (logger->file) break;
        logger->error_code = errno ? errno : EIO;
        return false;
    }

    if (!logger->file) {
        logger->error_code = EEXIST;
        return false;
    }

    logger->begin_ticks = armGetSystemTick();
    static const char header[] =
        "type,ms,event,phase,ctrl_id,ctrl_style,joy_index,"
        "joy_active,joy_error,joy_count,joy_sample,joy_updated,"
        "joy_gx,joy_gy,joy_gz,joy_ax,joy_ay,joy_az,"
        "fused_initialized,fused_started,fused_init_error,fused_vr_error,"
        "fused_reset_error,fused_start_error,fused_read_error,"
        "fused_count,fused_sample,fused_updated,"
        "fused_raw3,fused_raw4,fused_raw5,rest_valid,at_rest,"
        "stick_x,stick_y,joy_alpha_x,joy_alpha_y,joy_alpha_z,"
        "joy2_active,joy2_id,joy2_style,joy2_error,joy2_count,joy2_sample,joy2_updated,"
        "joy2_gx,joy2_gy,joy2_gz,joy2_ax,joy2_ay,joy2_az,"
        "joy2_alpha_x,joy2_alpha_y,joy2_alpha_z\n";
    int count = fputs(header, logger->file);
    if (count < 0) {
        logger->error_code = errno ? errno : EIO;
        logger_stop(logger);
        return false;
    }
    logger->bytes += (unsigned)strlen(header);
    logger_event(logger, "START");
    return logger->file != NULL;
}

void logger_event(DiagnosticLogger *logger, const char *event) {
    if (!logger->file) return;
    // Event names are hardcoded identifiers, never free-form user input.
    int n = fprintf(logger->file, "event,%llu,%s\n",
                    (unsigned long long)logger_elapsed_ms(logger), event);
    if (!write_ok(logger, n)) return;
    flush_if_needed(logger, true);
}

void logger_sample(DiagnosticLogger *logger, const DiagnosticSample *s) {
    if (!logger->file || logger->full) return;
    if (logger->rows >= MAX_ROWS || logger->bytes >= MAX_BYTES) {
        logger_event(logger, "LIMIT_REACHED");
        logger->full = true;
        logger_stop(logger);
        return;
    }
    int n = fprintf(logger->file,
        "sample,%llu,,%s,%u,%u,%d,"
        "%d,0x%08X,%zu,%llu,%d,"
        "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,"
        "%d,%d,0x%08X,0x%08X,0x%08X,0x%08X,0x%08X,"
        "%zu,%llu,%d,%.6f,%.6f,%.6f,%d,%d,%ld,%ld,"
        "%.6f,%.6f,%.6f,%d,%u,%u,0x%08X,%zu,%llu,%d,"
        "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
        (unsigned long long)logger_elapsed_ms(logger),
        s->phase, s->controller_id, s->controller_style, s->joy_index,
        s->joy_active ? 1 : 0, s->joy_error, s->joy_count,
        (unsigned long long)s->joy.sampling_number, s->joy_updated ? 1 : 0,
        s->joy.angular_velocity.x, s->joy.angular_velocity.y,
        s->joy.angular_velocity.z,
        s->joy.acceleration.x, s->joy.acceleration.y, s->joy.acceleration.z,
        s->console_initialized ? 1 : 0, s->console_started ? 1 : 0,
        s->init_error, s->vr_error, s->reset_error, s->start_error, s->read_error,
        s->fused_count, (unsigned long long)s->fused.sampling_number,
        s->fused_updated ? 1 : 0,
        s->fused.unk_x18[3], s->fused.unk_x18[4], s->fused.unk_x18[5],
        s->rest_valid ? 1 : 0, s->at_rest ? 1 : 0,
        (long)s->stick_x, (long)s->stick_y,
        s->joy_ang_accel[0], s->joy_ang_accel[1], s->joy_ang_accel[2],
        s->joy2_active ? 1 : 0, s->joy2_id, s->joy2_style, s->joy2_error,
        s->joy2_count, (unsigned long long)s->joy2.sampling_number,
        s->joy2_updated ? 1 : 0,
        s->joy2.angular_velocity.x, s->joy2.angular_velocity.y, s->joy2.angular_velocity.z,
        s->joy2.acceleration.x, s->joy2.acceleration.y, s->joy2.acceleration.z,
        s->joy2_ang_accel[0], s->joy2_ang_accel[1], s->joy2_ang_accel[2]);
    if (!write_ok(logger, n)) return;
    logger->rows++;
    flush_if_needed(logger, false);
}

void logger_stop(DiagnosticLogger *logger) {
    if (!logger->file) return;
    FILE *file = logger->file;
    logger->file = NULL;
    if (fflush(file) != 0 && logger->error_code == 0)
        logger->error_code = errno ? errno : EIO;
    if (fclose(file) != 0 && logger->error_code == 0)
        logger->error_code = errno ? errno : EIO;
}

const char *logger_status(const DiagnosticLogger *logger) {
    if (logger->error_code) return "WRITE ERROR";
    if (logger->full) return "LIMIT REACHED / SAVED";
    return logger->file ? "RECORDING" : "SAVED / PAUSED";
}
