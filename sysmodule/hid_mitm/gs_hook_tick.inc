void HidSharedMemoryEntry::Tick() {
    const auto *real=static_cast<const HidSharedMemory *>(shmemGetAddr(&real_));
    if(!real)return;
    const u64 now=now_ns()/1000000ULL;
    if(gs_owner_pid!=pid_) {
        gs_owner_pid=pid_;
        gs_math_reset(&gs_math);
        gs_source_used=0;
    }
    gs_load_settings(now);

    // Hotkey is read from unmodified physical HID shared memory.
    // The same ZL+ZR+X chord toggles fine-aiming on/off.
    const u64 physical_buttons=gs_real_buttons(real);
    const bool combo=(physical_buttons&GS_TRIGGER_COMBO)==GS_TRIGGER_COMBO;
    if(combo && !gs_combo_was_down) {
        gs_active=!gs_active;
        gs_math_restart_motion(&gs_math);
    }
    gs_combo_was_down=combo;

    bool have_gyro=false;
    // Detect real Joy-Con/handheld right-side SixAxis ring.
    // Start sampling via the SAME game's ARUID with our independent genuine HID session.
    // Native HID samples are always read from real_, never from the game copy.
    const HidNpadInternalState *npad=nullptr;
    const HidNpadSixAxisSensorLifo *motion_ring=nullptr;
    HidSixAxisSensorHandle handle{};
    const auto &hand=real->npad.entries[8].internal_state;
    const auto &player=real->npad.entries[0].internal_state;
    if(hand.style_set&HidNpadStyleTag_NpadHandheld) {
        npad=&hand;
        motion_ring=&hand.handheld_six_axis_sensor_lifo;
        handle.npad_style_index=4;
        handle.player_number=HidNpadIdType_Handheld;
        handle.device_idx=2;
    } else if(player.style_set&HidNpadStyleTag_NpadJoyDual) {
        npad=&player;
        motion_ring=&player.joy_dual_right_six_axis_sensor_lifo;
        handle.npad_style_index=5;
        handle.player_number=HidNpadIdType_No1;
        handle.device_idx=1;
    } else if(player.style_set&HidNpadStyleTag_NpadJoyRight) {
        npad=&player;
        motion_ring=&player.joy_right_six_axis_sensor_lifo;
        handle.npad_style_index=7;
        handle.player_number=HidNpadIdType_No1;
        handle.device_idx=1;
    } else if(player.style_set&HidNpadStyleTag_NpadFullKey) {
        npad=&player;
        motion_ring=&player.full_key_six_axis_sensor_lifo;
        handle.npad_style_index=3;
        handle.player_number=HidNpadIdType_No1;
        handle.device_idx=2;
    }
    const u32 desired=handle.type_value;
    struct {u32 handle;u32 pad;u64 aruid;} command{};
    command.aruid=aruid_;
    if(native_started_ && (desired!=native_handle_ || gs_cfg.source==2)) {
        command.handle=native_handle_;
        SensorCommand(67,&command,sizeof(command));
        native_started_=false;
        native_handle_=0;
        native_last_sample_=0;
        native_last_ms_=0;
    }
    if(gs_active && gs_cfg.source!=2 && motion_ring &&
       !native_started_ && (!native_attempt_ms_ || now-native_attempt_ms_>=1000)) {
        native_attempt_ms_=now;
        command.handle=desired;
        const Result rc=SensorCommand(66,&command,sizeof(command));
        if(R_SUCCEEDED(rc)) {
            native_started_=true;
            native_handle_=desired;
            native_last_sample_=0;
            native_last_ms_=0;
        }
    }
    if(gs_active && gs_cfg.source!=2 && motion_ring) {
        HidSixAxisSensorState motion{};
        if(read_latest(*motion_ring,motion)) {
            if(motion.sampling_number != native_last_sample_) {
                native_last_sample_=motion.sampling_number;
                native_last_ms_=now;
                GsMotion sample{};
                sample.timestamp_ms=now;
                sample.wx=motion.angular_velocity.x;
                sample.wy=motion.angular_velocity.y;
                sample.wz=motion.angular_velocity.z;
                sample.ax=motion.acceleration.x;
                sample.ay=motion.acceleration.y;
                sample.az=motion.acceleration.z;
                sample.valid=true;
                if(gs_cfg.source==1 || gs_cfg.source==0) {
                    if(gs_source_used!=1) gs_math_reset(&gs_math);
                    gs_source_used=1;
                    gs_math_push(&gs_math,&sample);
                }
            }
            have_gyro=now>=native_last_ms_ && now-native_last_ms_<120;
        }
    }
    (void)npad;

    // Proven SevenSix registration path from the original Console Gyro Bridge.
    // In Auto mode it provides tablet motion when a controller's motion ring
    // is absent (e.g. titles that do not activate their own SixAxis).
    if(gs_active &&
       (gs_cfg.source==2 || (gs_cfg.source==0 && !have_gyro))) {
        if(!started_ && !game_registered_ && !sensor_poisoned) StartSensor();
        gyro::Input input{};
        if(ReadSensor(input) && input.sample!=last_fused_sample_) {
            last_fused_sample_=input.sample;
            GsMotion sample{};
            sample.timestamp_ms=now;
            sample.wx=input.raw[3];
            sample.wy=input.raw[4];
            sample.wz=input.raw[5];
            sample.ax=input.raw[0];
            sample.ay=input.raw[1];
            sample.az=input.raw[2];
            sample.valid=true;
            if(gs_source_used!=2) gs_math_reset(&gs_math);
            gs_source_used=2;
            gs_math_push(&gs_math,&sample);
        }
    } else if(started_ && gs_cfg.source!=2) {
        PauseSensor();
    }

    // Find the real physical right-stick baseline, never use synthetic values.
    HidNpadCommonState native_pad{};
    bool have_pad=false;
    if(hand.style_set&HidNpadStyleTag_NpadHandheld)
        have_pad=read_latest(hand.handheld_lifo,native_pad);
    else if(player.style_set&HidNpadStyleTag_NpadJoyDual)
        have_pad=read_latest(player.joy_dual_lifo,native_pad);
    else if(player.style_set&HidNpadStyleTag_NpadFullKey)
        have_pad=read_latest(player.full_key_lifo,native_pad);
    else if(player.style_set&HidNpadStyleTag_NpadJoyRight)
        have_pad=read_latest(player.joy_right_lifo,native_pad);

    int native_x=have_pad?native_pad.analog_stick_r.x:0;
    int native_y=have_pad?native_pad.analog_stick_r.y:0;
    int adjusted_x=native_x,adjusted_y=native_y;
    const bool was_patched=gs_patch_enabled;
    bool fresh=false;
    if(gs_active && have_pad) {
        // Optional held-button mode keeps the physical button visible
        // to the game; it only changes the virtual gyro right-stick curve.
        // No alternate mode is active unless explicitly enabled.
        GyroStickSettings effective=gs_cfg;
        const u64 cursor_buttons[6]={
            HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,
            HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y
        };
        const bool cursor_held=effective.cursor_enabled &&
            effective.cursor_button<6 &&
            (physical_buttons&cursor_buttons[effective.cursor_button]);
        if(cursor_held) {
            effective.sense_x=(u32)((u64)gs_cfg.sense_x*
                                   gs_cfg.cursor_gain_x_pct/100ULL);
            effective.sense_y=(u32)((u64)gs_cfg.sense_y*
                                   gs_cfg.cursor_gain_y_pct/100ULL);
            // Clamp to the existing validated sensor-gain range.
            if(effective.sense_x<1000)effective.sense_x=1000;
            if(effective.sense_y<1000)effective.sense_y=1000;
            if(effective.sense_x>1000000)effective.sense_x=1000000;
            if(effective.sense_y>1000000)effective.sense_y=1000000;
            effective.gyro_speed_curve_pct=gs_cfg.cursor_fast_pct;
            effective.anti_deadzone=gs_cfg.cursor_anti_deadzone;
            // The independent per-axis anti-deadzone can snap a tiny
            // parasitic vertical signal to a large Y output. For cursor
            // aiming use the gentler circular gate by default.
            effective.deadzone_shape=0;
            // Disable angular *acceleration* spikes in cursor mode.
            // Only the velocity-based curve remains configurable.
            effective.accel_boost=0;
        }
        gs_seal_settings(&effective);
        fresh=gs_math_apply(&gs_math,&effective,now,native_x,native_y,
                            &adjusted_x,&adjusted_y);
    }
    gs_diag_cursor=gs_active && gs_cfg.cursor_enabled &&
        gs_cfg.cursor_button<6 &&
        (physical_buttons&(
            gs_cfg.cursor_button==0?HidNpadButton_ZL:
            gs_cfg.cursor_button==1?HidNpadButton_ZR:
            gs_cfg.cursor_button==2?HidNpadButton_L:
            gs_cfg.cursor_button==3?HidNpadButton_R:
            gs_cfg.cursor_button==4?HidNpadButton_X:HidNpadButton_Y));
    if(fresh && gs_math.mode==3)
        gs_record_stick_trace(gs_math.latest_ms,adjusted_x,adjusted_y);
    else if(!gs_cfg.diagnostics_on || !gs_active)
        gs_record_stick_trace(0,0,0);
    gs_delta_x=fresh?adjusted_x-native_x:0;
    gs_delta_y=fresh?adjusted_y-native_y:0;
    gs_patch_enabled=fresh&&(gs_delta_x || gs_delta_y);
    // Keep last sensor identity across brief gaps. Resetting to zero
    // on each stale frame discarded gyro calibration at the next sample.
    // The separate 'fresh' bit tells Tesla whether output is currently live.
    // Rebuild ring on enable/disable; publish original right-stick value after
    // sensor loss, idle/deadzone, toggling off (no test countdown).
    mirror_view(real,false,gs_patch_enabled,gs_patch_enabled!=was_patched);
    gs_last_status_counter++;
    gs_write_status(now);
}
