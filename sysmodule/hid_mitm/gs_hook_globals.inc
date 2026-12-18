// GyroStick MITM game-view controller / settings state.
// Included into upstream source/bridge.cpp inside its anonymous namespace.
constexpr u64 GS_TRIGGER_COMBO=HidNpadButton_ZL|HidNpadButton_ZR|HidNpadButton_X;
GyroStickSettings gs_cfg=gs_default_settings();
GsMotionMath gs_math{};
bool gs_active=false;
bool gs_combo_was_down=false;
constexpr size_t GS_NO_PAD_RING=static_cast<size_t>(-1);
size_t gs_target_offset=GS_NO_PAD_RING;
size_t gs_hotkey_offset=GS_NO_PAD_RING;
bool gs_patch_enabled=false;
s32 gs_delta_x=0, gs_delta_y=0;
s32 gs_absolute_x=0,gs_absolute_y=0;
u64 gs_patch_sample=0;
u32 gs_patch_races=0;
u64 gs_cfg_loaded_ms=0,gs_status_written_ms=0,gs_owner_pid=0;
u32 gs_loaded_generation=0;
bool gs_first_config_read=true;
u32 gs_source_used=0,gs_last_status_counter=0;
GsDiagPoint gs_trace[GS_DIAG_POINTS]{};
u32 gs_trace_count=0,gs_trace_next=0,gs_diag_sequence=0;
u64 gs_trace_armed_ms=0,gs_trace_start_ms=0,gs_trace_last_ms=0;
u32 gs_trace_mode=0,gs_trace_peak_radius=0;
bool gs_trace_armed=false;
bool gs_diag_cursor=false,gs_test_active=false;
u64 gs_test_read_ms=0;
GsTestCommand gs_test{};
u32 gs_test_published_id=0;
u64 gs_test_published_sample=0;
void gs_read_test(u64 now) {
    if(gs_test_read_ms && now-gs_test_read_ms<100)return;
    gs_test_read_ms=now;
    FILE *f=fopen(GS_TEST_PATH,"rb");if(!f){gs_test={};return;}
    GsTestCommand v{};const bool ok=fread(&v,1,sizeof(v),f)==sizeof(v) && fgetc(f)==EOF && !ferror(f);fclose(f);
    if(ok&&gs_validate_test(&v,static_cast<u32>(now)))gs_test=v;else gs_test={};
}
GyroStickStatus gs_live{};
GsMouseMotion gs_mouse_motion{};
bool gs_mouse_virtual=false;
u64 gs_mouse_mask=0;
bool gs_mouse_native_connected=false;
u32 gs_mouse_source=0;
size_t gs_mouse_pad=GS_NO_PAD_RING;
GsAutoCalibration gs_auto{};
GsPrecisionCalibration gs_precision_cal;
GsPrecisionRequest gs_precision_request;
u64 gs_precision_seq=0,gs_precision_ns=0,gs_precision_wall=0;
u64 gs_precision_report_id=0;
u64 gs_last_fused_stamp=0;
bool gs_last_fused_observed=false;
u32 gs_precision_source=0;
bool gs_precision_seen=false;
bool gs_precision_restart_candidate=false;
u64 gs_precision_candidate_seq=0,gs_precision_candidate_ns=0;
bool gs_cal_request=false,gs_prev_active=false;
u32 gs_cal_source=0;
size_t gs_cal_pad=GS_NO_PAD_RING;
u64 gs_mouse_activate_ms=0;
bool gs_mouse_activated=false;
GsMouseTransport gs_mouse_transport{};
Result gs_mouse_result=0,gs_mouse_activation_result=0;
struct GsHiddbgApi {
    Result open(){return hiddbgInitialize();}
    void close(){hiddbgExit();}
    Result unset(){return hiddbgUnsetMouseAutoPilotState();}
    Result set(const GsMouseMotion &m) {
        HiddbgMouseAutoPilotState state{};
        state.x=m.x;state.y=m.y;state.delta_x=m.dx;state.delta_y=m.dy;
        state.buttons=(m.right?HidMouseButton_Right:0)|(m.left?HidMouseButton_Left:0);
        state.attributes=HidMouseAttribute_IsConnected;
        return hiddbgSetMouseAutoPilotState(&state);
    }
    void neutral() {
        GsMouseMotion m=gs_mouse_motion;m.reset();
        set(m);
    }
};
GsHiddbgApi gs_hiddbg{};
void gs_release_mouse() {
    gs_mouse_mask=0;gs_mouse_virtual=false;gs_mouse_motion.reset();
    if(gs_mouse_transport.opened) {
        gs_mouse_transport.release(gs_hiddbg);
        gs_mouse_result=gs_mouse_transport.result;
    }
}
bool gs_publish_mouse(u64 now) {
    const bool ok=gs_mouse_transport.send(gs_hiddbg,now,gs_mouse_motion);
    gs_mouse_result=gs_mouse_transport.result;
    if(!ok)gs_mouse_motion.reset();
    return ok;
}

#include "gs_capture.inc"

void gs_on_published(void *state,void *ctx) {
    const auto &p=*static_cast<const HidNpadCommonState *>(state);
    if(gs_test_active && (p.attributes&HidNpadAttribute_IsConnected)) {
        const auto &s=gs_selected_stick(p,gs_cfg.target_stick==GS_STICK_LEFT);
        if(s.x==gs_test.x && s.y==gs_test.y) {
            gs_test_published_id=gs_test.request_id;gs_test_published_sample=p.sampling_number;
        }
    }
    gs_capture_published(state,ctx);
}

void gs_reset_precision_clock() {
    gs_precision_seen=false;gs_precision_source=0;
    gs_precision_restart_candidate=false;
    gs_precision_candidate_seq=gs_precision_candidate_ns=0;
    gs_precision_seq=gs_precision_ns=gs_precision_wall=0;
    gs_precision_cal.reset();
}
bool gs_push_precision_sample(GsMotion sample,u32 source,u64 seq,u64 stamp_ns,u64 interval_ns,u64 now) {
    // No unit conversion in the original mouse path.
    sample.wx*=GS_TAU;sample.wy*=GS_TAU;sample.wz*=GS_TAU;
    const auto reject=[&](){gs_capture_sensor(sample,source,seq,stamp_ns,false);return false;};
    if(!std::isfinite(sample.wx)||!std::isfinite(sample.wy)||!std::isfinite(sample.wz)||
       !std::isfinite(sample.ax)||!std::isfinite(sample.ay)||!std::isfinite(sample.az)||
       fabsf(sample.wx)>40||fabsf(sample.wy)>40||fabsf(sample.wz)>40)return reject();
    const bool same=gs_precision_seen && gs_precision_source==source;
    if(same && seq==gs_precision_seq && stamp_ns==gs_precision_ns)return reject();
    const bool regressed=same && (seq<=gs_precision_seq ||
        (stamp_ns && gs_precision_ns && stamp_ns<=gs_precision_ns));
    bool restart=!same;
    if(regressed) {
        // Follow the pinned upstream restart principle: a stale gap and
        // two advancing reports are required before replacing the baseline.
        if(now<gs_precision_wall || now-gs_precision_wall<=50)return reject();
        const bool advancing=gs_precision_restart_candidate &&
            seq>gs_precision_candidate_seq &&
            (!stamp_ns || stamp_ns>gs_precision_candidate_ns);
        if(!advancing) {
            if(!gs_precision_restart_candidate || seq!=gs_precision_candidate_seq ||
               stamp_ns!=gs_precision_candidate_ns) {
                gs_precision_restart_candidate=true;
                gs_precision_candidate_seq=seq;gs_precision_candidate_ns=stamp_ns;
            }
            return reject();
        }
        restart=true;
    }
    gs_precision_restart_candidate=false;
    const bool long_gap=same && !restart && (now<gs_precision_wall || now-gs_precision_wall>50 ||
        (stamp_ns && gs_precision_ns && stamp_ns-gs_precision_ns>50000000ULL));
    const bool missed=same && !restart && seq-gs_precision_seq>1;
    if(restart) {
        // A confirmed clock restart on the same physical stream is not
        // a new sensor. Keep its accepted bias; a source switch is different.
        if(same)gs_math_restart_motion(&gs_math);
        else {gs_math_reset(&gs_math);gs_auto.cancel();gs_prev_active=false;}
        gs_precision_cal.reset();
    } else if(long_gap) {
        // Restart motion history, not the accepted bias.
        gs_math_restart_motion(&gs_math);
        gs_precision_cal.reset();
    } else if(missed) {
        // Missing measurements cannot prove stillness or supply old filter history.
        gs_precision_cal.reset();gs_p_reset(&gs_math.rate_filter);
        gs_math.previous_sample_ms=gs_math.previous_report_id=0;gs_math.precision_accel=0;
        gs_math.lateral_last_sample_ms=gs_math.lateral_last_report_id=0;
        gs_math.lateral_velocity[0]=gs_math.lateral_velocity[1]=0;
        gs_math.lateral_last_calc_ms=gs_math.lateral_last_calc_y_ms=0;
    }
    gs_math.precision_kernel=true;
    // Native report interval in ns; SevenSix has its own absolute timestamp.
    // Do not fill lost samples with repeated values. Keep wall clock only for
    // freshness checks and a bounded fallback when hardware interval is absent.
    float dt=0;
    if(!restart && !long_gap && stamp_ns && gs_precision_ns && stamp_ns>gs_precision_ns)
        dt=float(stamp_ns-gs_precision_ns)*1e-9f/(missed?float(seq-gs_precision_seq):1.0f);
    else if(interval_ns)dt=float(interval_ns)*1e-9f;
    if(!std::isfinite(dt)||dt<=0||dt>0.05f) {
        if(!restart && !long_gap && now>gs_precision_wall && now-gs_precision_wall<=50)
            dt=float(now-gs_precision_wall)*0.001f;
        else dt=0.005f;
    }
    sample.sensor_dt_s=dt;
    sample.report_id=++gs_precision_report_id;
    if(!gs_math_push(&gs_math,&sample))return reject();
    gs_precision_seen=true;gs_precision_source=source;
    gs_precision_seq=seq;gs_precision_ns=stamp_ns;gs_precision_wall=now;
    gs_source_used=source;
    gs_capture_sensor(sample,source,seq,stamp_ns,true);
    return true;
}
void gs_load_settings(u64 now_ms) {
    if(gs_cfg_loaded_ms && now_ms>=gs_cfg_loaded_ms &&
       now_ms-gs_cfg_loaded_ms<300) return;
    gs_cfg_loaded_ms=now_ms;
    const bool first_load=gs_first_config_read;
    gs_first_config_read=false;
    GyroStickSettings input{};
    // Boot can recover the last valid backup; a live reload retains its
    // in-memory last good settings instead of reverting to an older file.
    auto read_valid=[&](const char *path){
        FILE *f=fopen(path,"rb");if(!f)return false;
        const size_t bytes=fread(&input,1,sizeof(input),f);
        const bool exact=fgetc(f)==EOF&&!ferror(f);
        fclose(f);
        return exact&&bytes==sizeof(input)&&gs_validate_settings(&input);
    };
    if(!read_valid(GS_CONFIG_PATH) && !(first_load&&read_valid(GS_CONFIG_PATH ".bak")))return;
    if(input.generation!=gs_loaded_generation ||
       input.calibrate_nonce!=gs_cfg.calibrate_nonce) {
        const bool request=!first_load &&
            input.calibrate_nonce!=gs_cfg.calibrate_nonce;
        const bool same_units=(input.target_stick==GS_TARGET_MOUSE)==(gs_cfg.target_stick==GS_TARGET_MOUSE);
        const bool preserve=!first_load && input.source==gs_cfg.source && same_units;
        if(!same_units || input.source!=gs_cfg.source){gs_reset_precision_clock();gs_auto.cancel();gs_prev_active=false;}
        const float biases[3]={
            gs_math.gyro_bias[0],gs_math.gyro_bias[1],gs_math.gyro_bias[2]
        };
        const u32 calib_state=gs_math.calibration_state;
        const bool yaw_valid=gs_math.yaw_reference_valid;
        const float yaw_sign=gs_math.yaw_reference_sign;
        if(input.target_stick!=gs_cfg.target_stick) {
            gs_trace_count=gs_trace_next=gs_trace_mode=gs_trace_peak_radius=0;
            gs_trace_armed=false;
            gs_trace_armed_ms=gs_trace_start_ms=gs_trace_last_ms=0;
        }
        // Reset mouse latches on setting changes, without changing the HID sequence.
        if(input.target_stick!=gs_cfg.target_stick || input.mouse_button!=gs_cfg.mouse_button ||
           input.mouse_left_button!=gs_cfg.mouse_left_button || input.mouse_clutch_button!=gs_cfg.mouse_clutch_button ||
           input.mouse_toggle!=gs_cfg.mouse_toggle || input.source!=gs_cfg.source ||
           input.active!=gs_cfg.active) gs_mouse_motion.reset();
        const bool reset_motion=first_load || gs_motion_settings_changed(&gs_cfg,&input);
        gs_loaded_generation=input.generation;
        gs_cfg=input;
        // Never auto-enable a new boot from saved settings.
        gs_active=!first_load && input.active;
        if(reset_motion)gs_math_reset(&gs_math);
        gs_math.precision_kernel=input.target_stick!=GS_TARGET_MOUSE;
        if(reset_motion && preserve) {
            for(unsigned i=0;i<3;i++)gs_math.gyro_bias[i]=biases[i];
            gs_math.calibration_state=calib_state==2?2:0;
            gs_math.yaw_reference_sign=yaw_sign;
            gs_math.yaw_reference_valid=yaw_valid;
        }
        if(request)gs_cal_request=true;
    }
}
// One fixed capture per enable: arm for 3 seconds, then capture 48 samples
// at 100 ms intervals starting with deliberate stick/gyro output. Freeze until rearmed.
void gs_record_stick_trace(u64 now_ms,u32 mode,int x,int y) {
    if(!gs_cfg.diagnostics_on) {
        gs_trace_count=gs_trace_next=0;
        gs_trace_armed_ms=gs_trace_start_ms=gs_trace_last_ms=0;
        gs_trace_mode=gs_trace_peak_radius=0;
        gs_trace_armed=false;
        return;
    }
    if(gs_trace_count>=GS_DIAG_POINTS || !gs_active)return;
    if(!gs_trace_armed) {
        gs_trace_armed=true;
        gs_trace_armed_ms=now_ms;
    }
    if(now_ms-gs_trace_armed_ms<3000)return;
    if(!gs_trace_count) {
        if((mode!=1 && mode!=3) || (abs(x)<800 && abs(y)<800))return;
        gs_trace_start_ms=now_ms;
        gs_trace_mode=mode==1?1:gs_diag_cursor?3:2;
    }
    if(mode!=1 && mode!=3)x=y=0;
    const u32 peak=static_cast<u32>(std::min(32767.0f,hypotf(static_cast<float>(x),static_cast<float>(y))));
    if(peak>gs_trace_peak_radius)gs_trace_peak_radius=peak;
    if(gs_trace_count && now_ms-gs_trace_last_ms<100)return;
    gs_trace_last_ms=now_ms;
    const auto clamp16=[](float f)->int16_t {
        if(f>32767.0f)f=32767.0f;
        if(f<(-32767.0f))f=-32767.0f;
        return static_cast<int16_t>(f);
    };
    gs_trace[gs_trace_count]={
        clamp16(mode==3?gs_math.last_pre_x:static_cast<float>(x)),
        clamp16(mode==3?gs_math.last_pre_y:static_cast<float>(y)),
        clamp16(static_cast<float>(x)),clamp16(static_cast<float>(y))
    };
    gs_trace_count++;
    gs_trace_next=gs_trace_count%GS_DIAG_POINTS;
    gs_diag_sequence++;
}
void gs_write_status(u64 now_ms) {
    if(gs_status_written_ms && now_ms>=gs_status_written_ms &&
       now_ms-gs_status_written_ms<(gs_test_active?100U:(gs_cfg.diagnostics_on||gs_cfg.hud_stick)?250U:1000U)) return;
    gs_status_written_ms=now_ms;
    GyroStickStatus s=gs_live;
    s.magic=GS_CONFIG_MAGIC;s.version=GS_STATUS_VERSION;
    s.active=gs_active;s.applied_generation=gs_loaded_generation;
    s.source_used=gs_source_used;
    s.fresh=gs_cfg.target_stick==GS_TARGET_MOUSE?gs_mouse_virtual:gs_live.fresh;
    s.control_mode=gs_active?gs_math.mode:0;
    s.sample_counter=gs_last_status_counter;
    s.calibration_state=gs_auto.pending?1:gs_math.calibration_state;
    s.gyro_mrad=static_cast<u32>(gs_math.last_input_mrad>40000.0f
        ?40000:gs_math.last_input_mrad<0?0:gs_math.last_input_mrad+0.5f);
    // Same actual published coordinates as the HUD dot, not the requested
    // math radius (which can differ on a stale/raced controller sample).
    const float actual_radius=hypotf(static_cast<float>(s.live_output_x),static_cast<float>(s.live_output_y));
    s.virtual_radius=static_cast<u32>(std::min(32767.0f,actual_radius)+0.5f);
    s.trace_count=gs_cfg.diagnostics_on?gs_trace_count:0;
    s.trace_next=gs_trace_next;
    s.diag_sequence=gs_diag_sequence;
    s.cursor_held=gs_cfg.target_stick==GS_TARGET_MOUSE?gs_mouse_motion.right:gs_diag_cursor;
    s.trace_mode=gs_trace_mode;
    s.trace_peak_radius=gs_trace_peak_radius;
    if(gs_cfg.diagnostics_on)
        memcpy(s.trace,gs_trace,sizeof(gs_trace));
    gs_seal_status(&s);
    // The root config directory may not exist on a fresh installation.
    // Creating only its child silently fails with ENOENT, leaving Tesla
    // permanently at "No status" despite a live in-game HID worker.
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    FILE *f=fopen(GS_STATUS_PATH,"wb");
    if(f){fwrite(&s,1,sizeof(s),f);fclose(f);}
}
void gs_patch_state(void *state,void *) {
    auto *pad=static_cast<HidNpadCommonState *>(state);
    if(!(pad->attributes&HidNpadAttribute_IsConnected)) return;
    if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
        // Only the assigned shoulder button is repurposed, never Plus or Minus.
        pad->buttons &= ~gs_mouse_mask;
    } else if(gs_test_active) {
        auto &stick=gs_selected_stick(*pad,gs_cfg.target_stick==GS_STICK_LEFT);
        stick.x=gs_test.x;stick.y=gs_test.y;
        // Navigation of the test overlay must not operate the game; ZL remains native.
        pad->buttons &= ~(HidNpadButton_Up|HidNpadButton_Down|HidNpadButton_Left|HidNpadButton_Right|HidNpadButton_A|HidNpadButton_B);
    } else if(gs_math.precision_kernel) {
        // Only the controller record used for the calculation receives that
        // command. Never rewrite historical or newly raced native samples.
        if(pad->sampling_number!=gs_patch_sample)return;
        gs_apply_stick_absolute(*pad,gs_cfg.target_stick==GS_STICK_LEFT,gs_absolute_x,gs_absolute_y);
    } else gs_apply_stick_delta(*pad,gs_cfg.target_stick==GS_STICK_LEFT,gs_delta_x,gs_delta_y);
}
