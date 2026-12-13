void HidSharedMemoryEntry::Tick() {
    const auto *real=static_cast<const HidSharedMemory *>(shmemGetAddr(&real_));
    if(!real)return;
    const u64 now=now_ns()/1000000ULL;
    if(gs_owner_pid!=pid_) {
        gs_owner_pid=pid_;
        gs_math_reset(&gs_math);
        gs_source_used=0;
        gs_hotkey_offset=GS_NO_PAD_RING;
        gs_combo_was_down=false;
        gs_mouse_motion=GsMouseMotion{};
        gs_mouse_stream=gs_mouse_virtual=gs_mouse_native_seen=gs_mouse_native_connected=false;
        gs_mouse_mask=0;gs_mouse_source=0;gs_mouse_pad=GS_NO_PAD_RING;
        gs_auto=GsAutoCalibration{};gs_prev_active=false;gs_cal_request=false;
        gs_cal_source=0;gs_cal_pad=GS_NO_PAD_RING;gs_mouse_activate_ms=0;gs_mouse_activated=false;
    }
    gs_load_settings(now);

    // Select one connected native pad. Use exactly this same ring for the
    // physical stick, hotkey, held-button mode and output injection.
    const auto &hand=real->npad.entries[8].internal_state;
    const auto &player=real->npad.entries[0].internal_state;
    HidNpadCommonState native_pad{};
    gs_target_offset=GS_NO_PAD_RING;
    constexpr size_t base=offsetof(HidSharedMemory,npad)+offsetof(HidNpadSharedMemoryEntry,internal_state);
    constexpr size_t stride=sizeof(HidNpadSharedMemoryEntry);
    const auto select_pad=[&](const HidNpadCommonLifo &ring,size_t offset) {
        HidNpadCommonState sample{};
        if(!read_latest(ring,sample) || !(sample.attributes&HidNpadAttribute_IsConnected))
            return false;
        native_pad=sample;
        gs_target_offset=offset;
        return true;
    };
    const bool have_pad=
        ((hand.style_set&HidNpadStyleTag_NpadHandheld) &&
          select_pad(hand.handheld_lifo,base+8*stride+offsetof(HidNpadInternalState,handheld_lifo))) ||
        ((player.style_set&HidNpadStyleTag_NpadJoyDual) &&
          select_pad(player.joy_dual_lifo,base+offsetof(HidNpadInternalState,joy_dual_lifo))) ||
        ((player.style_set&HidNpadStyleTag_NpadFullKey) &&
          select_pad(player.full_key_lifo,base+offsetof(HidNpadInternalState,full_key_lifo))) ||
        ((player.style_set&HidNpadStyleTag_NpadJoyRight) &&
          select_pad(player.joy_right_lifo,base+offsetof(HidNpadInternalState,joy_right_lifo)));
    if(have_pad) {
        const bool combo=(native_pad.buttons&GS_TRIGGER_COMBO)==GS_TRIGGER_COMBO;
        // Seed the latch on controller change. Never combine separate pads
        // or treat a failed snapshot as a button release.
        if(gs_hotkey_offset==gs_target_offset && combo && !gs_combo_was_down) {
            gs_active=!gs_active;
            gs_math_restart_motion(&gs_math);
        }
        gs_hotkey_offset=gs_target_offset;
        gs_combo_was_down=combo;
    }

    bool have_gyro=false;
    // Detect real Joy-Con/handheld right-side SixAxis ring.
    // Start sampling via the SAME game's ARUID with our independent genuine HID session.
    // Native HID samples are always read from real_, never from the game copy.
    const HidNpadInternalState *npad=nullptr;
    const HidNpadSixAxisSensorLifo *motion_ring=nullptr;
    HidSixAxisSensorHandle handle{};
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

    // Periodic calibration retains the last usable bias while collecting.
    if(!gs_active || !have_pad) {
        gs_auto.cancel();gs_prev_active=false;
    } else {
        const bool changed=!gs_prev_active || gs_cal_source!=gs_source_used || gs_cal_pad!=gs_target_offset;
        if(changed) {
            if(gs_prev_active && gs_cal_pad!=gs_target_offset) {
                gs_math.calibration_state=0;
                for(unsigned k=0;k<3;k++)gs_math.gyro_bias[k]=0;
                gs_math.filtering=false;
            }
            gs_auto.cancel();gs_cal_source=gs_source_used;gs_cal_pad=gs_target_offset;
            if(gs_cfg.auto_calibrate || gs_cfg.target_stick==GS_TARGET_MOUSE)gs_auto.request();
        }
        if(gs_cal_request) {gs_auto.request();gs_cal_request=false;}
        if(gs_cfg.auto_calibrate && gs_auto.due(now))gs_auto.request();
        if(gs_math.count && now>=gs_math.latest_ms && now-gs_math.latest_ms<=50) {
            const auto &v=gs_math.samples[(gs_math.next+GS_MOTION_BUFFER-1)%GS_MOTION_BUFFER];
            if(gs_auto.observe(v.timestamp_ms,v.wx,v.wy,v.wz,v.ax,v.ay,v.az)) {
                for(unsigned k=0;k<3;k++)gs_math.gyro_bias[k]=gs_auto.bias[k];
                gs_math.calibration_state=2;gs_math.filtering=false;
                gs_math.yaw_reference_valid=false;
            }
        }
        gs_prev_active=true;
    }

    const auto &native_stick=gs_selected_stick(native_pad,gs_cfg.target_stick==GS_STICK_LEFT);
    int native_x=have_pad?native_stick.x:0;
    int native_y=have_pad?native_stick.y:0;
    int adjusted_x=native_x,adjusted_y=native_y;
    bool fresh=false;
    bool cursor_held=false;
    if(gs_active && have_pad && gs_cfg.target_stick!=GS_TARGET_MOUSE) {
        // Optional held-button mode keeps the physical button visible
        // to the game; it only changes the virtual gyro stick curve.
        // No alternate mode is active unless explicitly enabled.
        GyroStickSettings effective=gs_cfg;
        // Removed options stay inert even if an older profile retained them.
        effective.delay_ms=0;effective.cross_enabled=0;
        const u64 cursor_buttons[6]={
            HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,
            HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y
        };
        cursor_held=effective.cursor_enabled &&
            effective.cursor_button<6 &&
            (native_pad.buttons&cursor_buttons[effective.cursor_button]);
        if(cursor_held) {
            effective.sense_x=gs_cursor_sensitivity(gs_cfg.sense_x,gs_cfg.cursor_gain_x_pct);
            effective.sense_y=gs_cursor_sensitivity(gs_cfg.sense_y,gs_cfg.cursor_gain_y_pct);
            effective.gyro_speed_curve_pct=gs_cfg.cursor_fast_pct;
            effective.anti_deadzone=gs_cfg.cursor_anti_deadzone;
            effective.stick_gain_pct=gs_cfg.cursor_stick_gain_pct;
            effective.deadzone_shape=gs_cfg.cursor_shape;
            // Preserve user's chosen game deadzone shape in cursor mode.
            // Per-axis was preferred in real Switch tests; circular remains optional.
            // Disable angular *acceleration* spikes in cursor mode.
            // Only the velocity-based curve remains configurable.
            effective.accel_boost=0;
        }
        gs_seal_settings(&effective);
        // Initial calibration: native stick works; periodic calibration keeps old bias.
        if(!(gs_auto.pending && gs_math.calibration_state!=2 && hypotf(native_x,native_y)<effective.stick_gate))
            fresh=gs_math_apply(&gs_math,&effective,now,native_x,native_y,
                            &adjusted_x,&adjusted_y);
    }
    gs_diag_cursor=cursor_held;
    gs_record_stick_trace(now,fresh && gs_active?gs_math.mode:0,
                          adjusted_x,adjusted_y);
    gs_delta_x=fresh?adjusted_x-native_x:0;
    gs_delta_y=fresh?adjusted_y-native_y:0;
    gs_patch_enabled=fresh&&(gs_delta_x || gs_delta_y);
    // Keep last sensor identity across brief gaps. Resetting to zero
    // on each stale frame discarded gyro calibration at the next sample.
    // The separate 'fresh' bit tells Tesla whether output is currently live.
    // Preserve the published sampling sequence across mode changes. The next
    // native sample carries the new stick value without replaying old buttons.
    // Mouse is a separate output path. Both analog sticks remain physical.
    if(gs_active && gs_cfg.target_stick==GS_TARGET_MOUSE && !gs_mouse_activated &&
       (!gs_mouse_activate_ms || now-gs_mouse_activate_ms>=2000)) {
        // Explicit activation for the actual game's ARUID; retry only failure.
        gs_mouse_activate_ms=now;
        gs_mouse_activated=R_SUCCEEDED(SensorCommand(21,&aruid_,sizeof(aruid_)));
    }
    HidMouseState native_mouse{};
    const bool read_mouse=read_latest(real->mouse.lifo,native_mouse);
    if(read_mouse) gs_mouse_native_connected=(native_mouse.attributes&HidMouseAttribute_IsConnected)!=0;
    else if(!__atomic_load_n(&real->mouse.lifo.header.count,__ATOMIC_ACQUIRE))
        gs_mouse_native_connected=false;
    // Explicit selection owns the virtual mouse even if native HID leaves
    // a stale connected bit. Disable mouse mode to use a USB mouse normally.
    const bool mouse_wanted=gs_active && have_pad && gs_cfg.target_stick==GS_TARGET_MOUSE;
    const bool was_mouse_virtual=gs_mouse_virtual;
    gs_mouse_virtual=mouse_wanted;
    gs_mouse_mask=0;
    if(mouse_wanted) {
        if(!was_mouse_virtual || gs_mouse_source!=gs_source_used || gs_mouse_pad!=gs_target_offset) {
            gs_mouse_motion.reset();
            // Mouse integrates velocity, so even small bias causes constant
            // travel. Require the existing stationary calibration on entry.
            if(gs_math.calibration_state!=2 && !gs_auto.pending)gs_auto.request();
        }
        if(gs_math.calibration_state!=2 && gs_math.count && !gs_auto.pending)gs_auto.request();
        gs_mouse_source=gs_source_used;gs_mouse_pad=gs_target_offset;
        // Reuse only the calibrated gyro-rate filter. No stick deadzone, no
        // acceleration gestures, no stick takeover and no cursor curve.
        GyroStickSettings rate=gs_cfg;
        rate.sense_x=rate.sense_y=1000;
        rate.anti_deadzone=rate.anti_deadzone_buffer=0;
        rate.lateral_on=rate.lateral_y_on=rate.cross_enabled=0;
        rate.gyro_speed_curve_pct=rate.accel_boost=rate.delay_ms=0;
        gs_seal_settings(&rate);
        int vx=0,vy=0;
        const bool motion_ok=gs_math_apply(&gs_math,&rate,now,0,0,&vx,&vy) &&
                             gs_math.calibration_state==2 &&
                             gs_math.count && now>=gs_math.latest_ms &&
                             now-gs_math.latest_ms<=50;
        const u64 keys[4]={HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR};
        gs_mouse_mask=keys[gs_cfg.mouse_button];
        const bool chord=(native_pad.buttons&GS_TRIGGER_COMBO)==GS_TRIGGER_COMBO;
        gs_mouse_motion.step(now,vx,-vy,gs_cfg.mouse_gain_pct,
                             (native_pad.buttons&gs_mouse_mask)!=0,
                             gs_cfg.mouse_toggle!=0,motion_ok&&!chord);
        gs_mouse_stream=true;
    } else gs_mouse_motion.reset();
    // Skip the native mouse ring only after taking ownership, until the
    // current game's private HID view is retired. This keeps mouse samples
    // monotonic across virtual/native transitions.
    mirror_view(real,false,gs_patch_enabled||gs_mouse_mask!=0,gs_mouse_stream);
    if(gs_mouse_stream) {
        auto *view=static_cast<HidSharedMemory *>(shmemGetAddr(&fake));
        if(mouse_wanted) {
            HidMouseState out{};
            out.x=gs_mouse_motion.x;out.y=gs_mouse_motion.y;
            out.delta_x=gs_mouse_motion.dx;out.delta_y=gs_mouse_motion.dy;
            out.buttons=gs_mouse_motion.right?HidMouseButton_Right:0;
            out.attributes=HidMouseAttribute_IsConnected|HidMouseAttribute_Transferable;
            gs_mouse_append(view->mouse.lifo,out);
        } else if(was_mouse_virtual) {
            // Explicit release even when there is no real mouse.
            HidMouseState out{};
            out.x=gs_mouse_motion.x;out.y=gs_mouse_motion.y;
            out.attributes=0;
            gs_mouse_append(view->mouse.lifo,out);
            gs_mouse_native_seen=false;
        } else if(read_mouse && (!gs_mouse_native_seen || native_mouse.sampling_number!=gs_mouse_native_sample)) {
            gs_mouse_native_sample=native_mouse.sampling_number;
            gs_mouse_native_seen=true;
            gs_mouse_append(view->mouse.lifo,native_mouse);
        } else if(!read_mouse && !gs_mouse_native_seen &&
                  !__atomic_load_n(&real->mouse.lifo.header.count,__ATOMIC_ACQUIRE)) {
            HidMouseState out{};
            gs_mouse_append(view->mouse.lifo,out);
            gs_mouse_native_seen=true;
        }
    }
    // Observe both the requested output and the actual last published mouse
    // record. No per-frame SD writes; the existing rate limiter applies.
    gs_live.live_target=gs_cfg.target_stick;
    gs_live.live_pad=have_pad;
    gs_live.live_sensor=gs_math.count && now>=gs_math.latest_ms && now-gs_math.latest_ms<=50;
    const u64 keys_mouse[4]={HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR};
    const u64 keys_stick[6]={HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y};
    const u64 key=gs_cfg.target_stick==GS_TARGET_MOUSE?keys_mouse[gs_cfg.mouse_button]:keys_stick[gs_cfg.cursor_button];
    gs_live.live_key_down=have_pad && (native_pad.buttons&key);
    gs_live.live_native_x=native_x;gs_live.live_native_y=native_y;
    gs_live.live_output_x=fresh?adjusted_x:native_x;
    gs_live.live_output_y=fresh?adjusted_y:native_y;
    gs_live.live_mouse_virtual=gs_mouse_virtual;
    gs_live.live_mouse_native=gs_mouse_native_connected;
    HidMouseState published{};
    auto *published_view=static_cast<const HidSharedMemory *>(shmemGetAddr(&fake));
    const bool published_ok=read_latest(published_view->mouse.lifo,published);
    gs_live.live_mouse_right=published_ok && (published.buttons&HidMouseButton_Right);
    gs_live.live_mouse_x=published.x;gs_live.live_mouse_y=published.y;
    gs_live.live_mouse_dx=published.delta_x;gs_live.live_mouse_dy=published.delta_y;
    gs_live.live_mouse_sample=static_cast<u32>(published.sampling_number);
    gs_live.live_mouse_attributes=published.attributes;
    gs_last_status_counter++;
    gs_write_status(now);
}
