// GyroStick MITM game-view controller / settings state.
// Included into upstream source/bridge.cpp inside its anonymous namespace.
constexpr u64 GS_TRIGGER_COMBO=HidNpadButton_ZL|HidNpadButton_ZR|HidNpadButton_X;
GyroStickSettings gs_cfg=gs_default_settings();
GsMotionMath gs_math{};
bool gs_active=false;
bool gs_combo_was_down=false;
bool gs_patch_enabled=false;
s32 gs_delta_x=0, gs_delta_y=0;
u64 gs_cfg_loaded_ms=0,gs_status_written_ms=0,gs_owner_pid=0;
u32 gs_loaded_generation=0;
bool gs_first_config_read=true;
u32 gs_source_used=0,gs_last_status_counter=0;
GsDiagPoint gs_trace[GS_DIAG_POINTS]{};
u32 gs_trace_count=0,gs_trace_next=0,gs_diag_sequence=0;
u64 gs_trace_last_sensor_ms=0;
bool gs_diag_cursor=false;

void gs_load_settings(u64 now_ms) {
    if(gs_cfg_loaded_ms && now_ms>=gs_cfg_loaded_ms &&
       now_ms-gs_cfg_loaded_ms<300) return;
    gs_cfg_loaded_ms=now_ms;
    const bool first_load=gs_first_config_read;
    gs_first_config_read=false;
    FILE *f=fopen(GS_CONFIG_PATH,"rb");
    if(!f)return;
    GyroStickSettings input{};
    const size_t bytes=fread(&input,1,sizeof(input),f);
    fclose(f);
    if(!(bytes==sizeof(input)&&gs_validate_settings(&input))) {
        // Upgrade validated v4 settings in RAM; user's sensitivities survive.
        GyroStickSettings converted{};
        if(!(gs_upgrade_v7_settings(&input,static_cast<u32>(bytes),&converted) ||
             gs_upgrade_v6_settings(&input,static_cast<u32>(bytes),&converted) ||
             gs_upgrade_v5_settings(&input,static_cast<u32>(bytes),&converted) ||
             gs_upgrade_v4_settings(&input,static_cast<u32>(bytes),&converted)))
            return;
        input=converted;
    }
    if(input.generation!=gs_loaded_generation ||
       input.calibrate_nonce!=gs_cfg.calibrate_nonce) {
        const bool request=!first_load &&
            input.calibrate_nonce!=gs_cfg.calibrate_nonce;
        const bool preserve=!first_load && input.source==gs_cfg.source;
        const float biases[3]={
            gs_math.gyro_bias[0],gs_math.gyro_bias[1],gs_math.gyro_bias[2]
        };
        const u32 calib_state=gs_math.calibration_state;
        const bool yaw_valid=gs_math.yaw_reference_valid;
        const float yaw_sign=gs_math.yaw_reference_sign;
        gs_loaded_generation=input.generation;
        gs_cfg=input;
        // Never auto-enable a new boot from saved settings.
        gs_active=!first_load && input.active;
        gs_math_reset(&gs_math);
        if(preserve) {
            for(unsigned i=0;i<3;i++)gs_math.gyro_bias[i]=biases[i];
            gs_math.calibration_state=calib_state==1?0:calib_state;
            gs_math.yaw_reference_sign=yaw_sign;
            gs_math.yaw_reference_valid=yaw_valid;
        }
        if(request)gs_math_request_calibration(&gs_math);
    }
}
void gs_record_stick_trace(u64 sensor_ms,int x,int y) {
    if(!gs_cfg.diagnostics_on || !gs_active) {
        gs_trace_count=gs_trace_next=0;
        gs_trace_last_sensor_ms=0;
        return;
    }
    if(!sensor_ms || sensor_ms==gs_trace_last_sensor_ms)return;
    gs_trace_last_sensor_ms=sensor_ms;
    const auto clamp16=[](float f)->int16_t {
        if(f>32767.0f)f=32767.0f;
        if(f<(-32767.0f))f=-32767.0f;
        return static_cast<int16_t>(f);
    };
    const GsDiagPoint next={
        clamp16(gs_math.last_pre_x),clamp16(gs_math.last_pre_y),
        clamp16(static_cast<float>(x)),clamp16(static_cast<float>(y))
    };
    if(gs_trace_count) {
        const auto &prev=gs_trace[
            (gs_trace_next+GS_DIAG_POINTS-1)%GS_DIAG_POINTS];
        // Don't overwrite an informative test motion with many identical
        // "stick centered" frames while the user opens Tesla to photograph.
        // Keep changes >=24 units in input OR final stick output.
        const int delta_in=abs((int)next.input_x-(int)prev.input_x)+
                           abs((int)next.input_y-(int)prev.input_y);
        const int delta_out=abs((int)next.output_x-(int)prev.output_x)+
                            abs((int)next.output_y-(int)prev.output_y);
        if(delta_in<24 && delta_out<24)return;
    }
    auto &p=gs_trace[gs_trace_next];
    p=next;
    gs_trace_next=(gs_trace_next+1)%GS_DIAG_POINTS;
    if(gs_trace_count<GS_DIAG_POINTS)gs_trace_count++;
    gs_diag_sequence++;
}
void gs_write_status(u64 now_ms) {
    if(gs_status_written_ms && now_ms>=gs_status_written_ms &&
       now_ms-gs_status_written_ms<(gs_cfg.diagnostics_on?250U:1000U)) return;
    gs_status_written_ms=now_ms;
    GyroStickStatus s{};
    s.magic=GS_CONFIG_MAGIC;s.version=GS_CONFIG_VERSION;
    s.active=gs_active;
    s.source_used=gs_source_used;
    s.fresh=gs_patch_enabled;
    s.control_mode=gs_active?gs_math.mode:0;
    s.sample_counter=gs_last_status_counter;
    s.calibration_state=gs_math.calibration_state;
    s.gyro_mrad=static_cast<u32>(gs_math.last_input_mrad>40000.0f
        ?40000:gs_math.last_input_mrad<0?0:gs_math.last_input_mrad+0.5f);
    s.virtual_radius=static_cast<u32>(gs_math.last_output_radius>32767.0f
        ?32767:gs_math.last_output_radius<0?0:gs_math.last_output_radius+0.5f);
    s.trace_count=gs_cfg.diagnostics_on?gs_trace_count:0;
    s.trace_next=gs_trace_next;
    s.diag_sequence=gs_diag_sequence;
    s.cursor_held=gs_diag_cursor;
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
static s32 gs_clamp(s64 x) {
    return static_cast<s32>(x>32767?32767:x<(-32767)?(-32767):x);
}
void gs_patch_state(void *state,void *) {
    auto *pad=static_cast<HidNpadCommonState *>(state);
    if(!(pad->attributes&HidNpadAttribute_IsConnected)) return;
    pad->analog_stick_r.x=gs_clamp(static_cast<s64>(pad->analog_stick_r.x)+gs_delta_x);
    pad->analog_stick_r.y=gs_clamp(static_cast<s64>(pad->analog_stick_r.y)+gs_delta_y);
}
