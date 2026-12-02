// GyroStick v0.4 - visual multi-controller + fused console diagnostic.
// Sensor state & acceleration logging; no HID interception or network transport.
#include <switch.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include "logger.h"

#define NSRC 2
#define SCAN_INTERVAL_MS 1200ULL

typedef struct {
    bool active;
    HidNpadIdType id;
    HidNpadStyleTag style;
    HidSixAxisSensorHandle handle;
    int index;
    Result error;
    u64 previous_sample;
    u64 last_tick;
    float prev_w[3];
    float alpha[3];
    float gyro_mag_smooth;
    bool has_prev;
} Controller;

typedef struct {
    bool initialized, vr_on, started;
    Result init_result, vr_result, reset_result, start_result, read_result;
    u64 previous_sample;
    float mag_smooth;
} FusedSensor;

static u64 uptime_ms(void) {
    return armTicksToNs(armGetSystemTick()) / 1000000ULL;
}

static float norm3(float a, float b, float c) {
    return sqrtf(a*a + b*b + c*c);
}

static void bar(float magnitude, float range, char *out, int width) {
    float ratio = magnitude / range;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;
    int filled = (int)(ratio * (float)width + 0.5f);
    for (int i=0;i<width;i++) out[i] = i<filled ? '#' : '-';
    out[width] = 0;
}

static const char *source_name(const Controller *c) {
    if (!c->active) return "NO SENSOR";
    if (c->style == HidNpadStyleTag_NpadHandheld) return "Handheld Joy-Con";
    if (c->style == HidNpadStyleTag_NpadJoyDual)
        return c->index==0 ? "Joy-Con LEFT (pair)" : "Joy-Con RIGHT (pair)";
    if (c->style == HidNpadStyleTag_NpadJoyLeft) return "Joy-Con LEFT";
    if (c->style == HidNpadStyleTag_NpadJoyRight) return "Joy-Con RIGHT";
    if (c->style == HidNpadStyleTag_NpadFullKey) return "Pro Controller";
    return "Unknown";
}

static void controller_close(Controller *c) {
    if (c->active) hidStopSixAxisSensor(c->handle);
    memset(c,0,sizeof(*c));
}

typedef struct {
    HidNpadIdType id;
    HidNpadStyleTag style;
    HidSixAxisSensorHandle handle;
    int index;
} SensorCandidate;

static bool candidate_exists(const SensorCandidate *c, const SensorCandidate *list, int total) {
    for(int i=0;i<total;i++)
        if (list[i].id==c->id && list[i].style==c->style &&
            list[i].handle.type_value==c->handle.type_value) return true;
    return false;
}

// Scan Handheld + 8 player slots. JoyDual can expose two physical gyros.
static int collect_candidates(SensorCandidate *found, int limit) {
    int n=0;
    for (int slot=-1; slot<8 && n<limit; slot++) {
        HidNpadIdType id = slot<0 ? HidNpadIdType_Handheld : (HidNpadIdType)slot;
        u32 flags = hidGetNpadStyleSet(id);
        const HidNpadStyleTag styles[] = {
            HidNpadStyleTag_NpadHandheld, HidNpadStyleTag_NpadJoyDual,
            HidNpadStyleTag_NpadJoyLeft, HidNpadStyleTag_NpadJoyRight,
            HidNpadStyleTag_NpadFullKey
        };
        for (unsigned st=0;st<sizeof(styles)/sizeof(styles[0]) && n<limit;st++) {
            HidNpadStyleTag style=styles[st];
            if (!(flags & style)) continue;
            HidSixAxisSensorHandle handles[2] = {0};
            int nh = style==HidNpadStyleTag_NpadJoyDual ? 2 : 1;
            Result rc = hidGetSixAxisSensorHandles(handles,nh,id,style);
            if (R_FAILED(rc)) continue;
            for(int i=0;i<nh && n<limit;i++) {
                SensorCandidate candidate = { id,style,handles[i],i };
                if(!candidate_exists(&candidate,found,n)) found[n++]=candidate;
            }
            // Do not request duplicate styles for the same player slot.
            break;
        }
    }
    return n;
}

// Keep already-active handles where possible; reopen only when topology changes.
static void rescan(Controller sensors[NSRC]) {
    SensorCandidate found[NSRC] = {0};
    int count=collect_candidates(found,NSRC);
    for(int i=0;i<NSRC;i++) {
        bool matching = i<count && sensors[i].active &&
            sensors[i].id==found[i].id &&
            sensors[i].style==found[i].style &&
            sensors[i].handle.type_value==found[i].handle.type_value;
        if (matching) continue;
        controller_close(&sensors[i]);
        if (i>=count) continue;
        sensors[i].id=found[i].id;
        sensors[i].style=found[i].style;
        sensors[i].handle=found[i].handle;
        sensors[i].index=found[i].index;
        sensors[i].error=hidStartSixAxisSensor(sensors[i].handle);
        sensors[i].active=R_SUCCEEDED(sensors[i].error);
    }
}

static void fused_close(FusedSensor *s) {
    if (s->started) hidStopSevenSixAxisSensor();
    if (s->vr_on) appletSetVrModeEnabled(false);
    if (s->initialized) hidFinalizeSevenSixAxisSensor();
    memset(s,0,sizeof(*s));
}
static void fused_open(FusedSensor *s) {
    memset(s,0,sizeof(*s));
    s->init_result=hidInitializeSevenSixAxisSensor();
    if(R_FAILED(s->init_result)) return;
    s->initialized=true;
    s->vr_result=appletSetVrModeEnabled(true);
    s->vr_on=R_SUCCEEDED(s->vr_result);
    s->reset_result=hidResetSevenSixAxisSensorTimestamp();
    s->start_result=hidStartSevenSixAxisSensor();
    s->started=R_SUCCEEDED(s->start_result);
}

// The angular acceleration is differentiated angular velocity and noise filtered.
// dt comes from monotonic ARM system ticks, not the raw sample counter.
static void update_controller(Controller *c, HidSixAxisSensorState *state, bool updated) {
    if (!updated) return;
    u64 now=armGetSystemTick();
    const float w[3]={state->angular_velocity.x,state->angular_velocity.y,state->angular_velocity.z};
    if(c->has_prev) {
        float dt=(float)(armTicksToNs(now-c->last_tick)/1000000000.0);
        if(dt>=0.01f && dt<=0.3f) {
            for(int i=0;i<3;i++) {
                float raw=(w[i]-c->prev_w[i])/dt;
                c->alpha[i]=0.25f*raw + 0.75f*c->alpha[i];
            }
        } else memset(c->alpha,0,sizeof(c->alpha));
    }
    memcpy(c->prev_w,w,sizeof(w));
    c->last_tick=now;
    c->has_prev=true;
    c->gyro_mag_smooth=0.3f*norm3(w[0],w[1],w[2]) + 0.7f*c->gyro_mag_smooth;
}

static void print_controller(int number, const Controller *c,
                             const HidSixAxisSensorState *state, size_t count, bool updated) {
    printf("\n[%d] %s   %s\n",number,source_name(c),
           !c->active?"OFFLINE":!count?"NO DATA":updated?"LIVE":"STALE");
    if(!count) {
        printf("    No sensor data. Err:0x%08X\n",c->error);
        return;
    }
    char b[25];
    bar(c->gyro_mag_smooth,2.5f,b,20);
    printf("    Rotate  [%s]\n",b);
    printf("    Gyro   X:%+6.2f Y:%+6.2f Z:%+6.2f rad/s\n",
           state->angular_velocity.x,state->angular_velocity.y,state->angular_velocity.z);
    float a=norm3(state->acceleration.x,state->acceleration.y,state->acceleration.z);
    printf("    Accel  X:%+6.2f Y:%+6.2f Z:%+6.2f\n",
           state->acceleration.x,state->acceleration.y,state->acceleration.z);
    printf("    |Accel|:%5.2f  |AngAccel|:%5.2f rad/s2\n",
           a,norm3(c->alpha[0],c->alpha[1],c->alpha[2]));
}

int main(int argc,char **argv) {
    (void)argc;(void)argv;
    consoleInit(NULL);
    padConfigureInput(8,HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad);

    Controller sensors[NSRC]={0};
    FusedSensor fused={0};
    DiagnosticLogger log={0};
    const char *phases[] = {"STILL","BOTH_MOVE","TABLET_ONLY","JOYCON_ONLY"};
    const char *help[] = {
        "Do not move anything",
        "Rotate tablet + attached Joy-Con",
        "Keep Joy-Con still, move tablet",
        "Keep tablet still, rotate Joy-Con"
    };
    const char *events[] = {
        "PHASE_STILL","PHASE_BOTH_MOVE","PHASE_TABLET_ONLY","PHASE_JOYCON_ONLY"
    };
    unsigned phase=0;
    unsigned toast=0;
    u64 last_scan=0;
    rescan(sensors);
    fused_open(&fused);
    logger_start(&log);

    while(appletMainLoop()) {
        padUpdate(&pad);
        u64 down=padGetButtonsDown(&pad);
        if(down&HidNpadButton_Plus) break;

        if(down&HidNpadButton_A) {
            if(log.file) {
                logger_event(&log,"MANUAL_STOP");
                logger_stop(&log);
            } else logger_start(&log);
        }
        if(down&HidNpadButton_L) {
            phase=(phase+1)%4;
            logger_event(&log,events[phase]);
            toast=35; // roughly 2 seconds at our target refresh rate
        }
        if(down&(HidNpadButton_X|HidNpadButton_Y)) {
            rescan(sensors);
            last_scan=uptime_ms();
            logger_event(&log,"MANUAL_RESCAN");
        }
        if(down&HidNpadButton_B) {
            fused_close(&fused);
            fused_open(&fused);
            logger_event(&log,"RESTART_FUSED");
        }
        if(uptime_ms()-last_scan>=SCAN_INTERVAL_MS) {
            rescan(sensors);
            last_scan=uptime_ms();
        }

        HidSixAxisSensorState values[NSRC]={0};
        size_t counts[NSRC]={0};
        bool updated[NSRC]={0};
        for(int i=0;i<NSRC;i++) if(sensors[i].active) {
            counts[i]=hidGetSixAxisSensorStates(sensors[i].handle,&values[i],1);
            if(counts[i]) {
                updated[i]=values[i].sampling_number!=sensors[i].previous_sample;
                sensors[i].previous_sample=values[i].sampling_number;
                update_controller(&sensors[i],&values[i],updated[i]);
            }
        }

        HidSevenSixAxisSensorState fvalue={0};
        size_t fcount=0;
        bool fupdated=false;
        if(fused.started) {
            fused.read_result=hidGetSevenSixAxisSensorStates(&fvalue,1,&fcount);
            if(R_SUCCEEDED(fused.read_result)&&fcount) {
                fupdated=fvalue.sampling_number!=fused.previous_sample;
                fused.previous_sample=fvalue.sampling_number;
                if(fupdated)
                    fused.mag_smooth=0.3f*norm3(fvalue.unk_x18[3],
                        fvalue.unk_x18[4],fvalue.unk_x18[5])
                        +0.7f*fused.mag_smooth;
            }
        }

        DiagnosticSample row={0};
        row.phase=phases[phase];
        row.controller_id=sensors[0].active ? (u32)sensors[0].id : 0;
        row.controller_style=(u32)sensors[0].style;
        row.joy_index=sensors[0].index;
        row.joy_active=sensors[0].active;
        row.joy_error=sensors[0].error;
        row.joy_count=counts[0];
        row.joy=values[0];
        row.joy_updated=updated[0];
        memcpy(row.joy_ang_accel,sensors[0].alpha,sizeof(row.joy_ang_accel));
        row.joy2_active=sensors[1].active;
        row.joy2_id=(u32)sensors[1].id;
        row.joy2_style=(u32)sensors[1].style;
        row.joy2_error=sensors[1].error;
        row.joy2_count=counts[1];
        row.joy2=values[1];
        row.joy2_updated=updated[1];
        memcpy(row.joy2_ang_accel,sensors[1].alpha,sizeof(row.joy2_ang_accel));
        row.console_initialized=fused.initialized;
        row.console_started=fused.started;
        row.init_error=fused.init_result;
        row.vr_error=fused.vr_result;
        row.reset_error=fused.reset_result;
        row.start_error=fused.start_result;
        row.read_error=fused.read_result;
        row.fused_count=fcount;
        row.fused=fvalue;
        row.fused_updated=fupdated;
        if(fused.started) {
            bool rest=false;
            row.rest_valid=R_SUCCEEDED(hidIsSevenSixAxisSensorAtRest(&rest));
            row.at_rest=rest;
        }
        // Read physical stick from the active default pad.
        HidAnalogStickState stick=padGetStickPos(&pad,1);
        row.stick_x=stick.x;
        row.stick_y=stick.y;
        logger_sample(&log,&row);

        consoleClear();
        printf("GyroStick v0.4 | MOTION TEST\n");
        printf("L NEXT  A RECORD  X/Y RESCAN  B RESTART  + EXIT\n");
        printf("STEP %u/4: %s\n",phase+1,phases[phase]);
        printf("%s\n",help[phase]);
        if(toast) {
            printf(">>> L PRESSED - STEP CHANGED TO %s <<<\n",phases[phase]);
            toast--;
        } else printf(" \n");
        printf("LOG: %s  %u rows err:%d\n",logger_status(&log),log.rows,log.error_code);
        printf("File: %.54s\n",log.filename);

        print_controller(1,&sensors[0],&values[0],counts[0],updated[0]);
        print_controller(2,&sensors[1],&values[1],counts[1],updated[1]);

        printf("\n[3] CONSOLE / FUSED SEVENSIX  %s\n",
               !fused.started?"OFFLINE":!fcount?"NO DATA":fupdated?"LIVE":"STALE");
        char b[25];
        bar(fused.mag_smooth,2.5f,b,20);
        printf("    Motion  [%s]\n",b);
        if(fcount)
            printf("    Raw 3..5: %+6.2f %+6.2f %+6.2f\n",
                fvalue.unk_x18[3],fvalue.unk_x18[4],fvalue.unk_x18[5]);
        printf("    Init:0x%08X  Start:0x%08X\n",
               fused.init_result,fused.start_result);
        printf("    FUSED DATA != ISOLATED CONSOLE GYRO\n");
        printf("\nRight stick: X:%ld Y:%ld  [CSV saved on SD]\n",
               (long)row.stick_x,(long)row.stick_y);
        consoleUpdate(NULL);
        svcSleepThread(50000000LL);
    }

    logger_event(&log,"NORMAL_EXIT");
    logger_stop(&log);
    fused_close(&fused);
    for(int i=0;i<NSRC;i++) controller_close(&sensors[i]);
    consoleExit(NULL);
    return 0;
}
