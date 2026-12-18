void HidSharedMemoryEntry::Tick() {
    const auto *real=static_cast<const HidSharedMemory *>(shmemGetAddr(&real_));
    if(!real)return;
    const u64 now=now_ns()/1000000ULL;
    if(gs_owner_pid!=pid_) {
        if(gs_owner_pid && (gs_capture_state==1 || gs_capture_state==2))gs_capture_save(false);
        gs_owner_pid=pid_;
        gs_math_reset(&gs_math);
        gs_reset_precision_clock();
        gs_source_used=0;
        gs_last_fused_observed=false;gs_last_fused_stamp=0;
        gs_hotkey_offset=GS_NO_PAD_RING;
        gs_combo_was_down=false;
        gs_test_active=false;gs_test={};gs_test_read_ms=0;gs_test_published_id=0;gs_test_published_sample=0;
        gs_release_mouse();
        gs_mouse_motion=GsMouseMotion{};
        gs_mouse_virtual=gs_mouse_native_connected=false;
        gs_mouse_transport.retry_ms=0;gs_mouse_activation_result=0;
        gs_mouse_mask=0;gs_mouse_source=0;gs_mouse_pad=GS_NO_PAD_RING;
        gs_auto=GsAutoCalibration{};gs_prev_active=false;gs_cal_request=false;
        gs_cal_source=0;gs_cal_pad=GS_NO_PAD_RING;gs_mouse_activate_ms=0;gs_mouse_activated=false;
    }
    gs_load_settings(now);
    gs_math.precision_kernel=gs_cfg.target_stick!=GS_TARGET_MOUSE;
    gs_read_test(now);
    gs_capture_poll(now);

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
            gs_precision_cal.reset();
        }
        gs_hotkey_offset=gs_target_offset;
        gs_combo_was_down=combo;
    }

    // A different native pad invalidates its predecessor's bias and timing.
    if(gs_cfg.target_stick!=GS_TARGET_MOUSE && have_pad && gs_cal_pad!=GS_NO_PAD_RING && gs_cal_pad!=gs_target_offset) {
        gs_math_reset(&gs_math);gs_reset_precision_clock();gs_auto.cancel();gs_prev_active=false;
    }
    bool have_gyro=false;
    bool new_precision_sample=false;
    // Detect real Joy-Con/handheld right-side SixAxis ring.
    // Start sampling via the SAME game's ARUID with our independent genuine HID session.
    // Native HID samples are always read from real_, never from the game copy.
    const HidNpadInternalState *npad=nullptr;
    const HidNpadSixAxisSensorLifo *motion_ring=nullptr;
    HidSixAxisSensorHandle handle{};
    if((gs_cfg.target_stick==GS_TARGET_MOUSE && (hand.style_set&HidNpadStyleTag_NpadHandheld)) ||
       (gs_cfg.target_stick!=GS_TARGET_MOUSE && gs_target_offset==base+8*stride+offsetof(HidNpadInternalState,handheld_lifo))) {
        npad=&hand;
        motion_ring=&hand.handheld_six_axis_sensor_lifo;
        handle.npad_style_index=4;
        handle.player_number=HidNpadIdType_Handheld;
        handle.device_idx=2;
    } else if((gs_cfg.target_stick==GS_TARGET_MOUSE && (player.style_set&HidNpadStyleTag_NpadJoyDual)) ||
       (gs_cfg.target_stick!=GS_TARGET_MOUSE && gs_target_offset==base+offsetof(HidNpadInternalState,joy_dual_lifo))) {
        npad=&player;
        motion_ring=&player.joy_dual_right_six_axis_sensor_lifo;
        handle.npad_style_index=5;
        handle.player_number=HidNpadIdType_No1;
        handle.device_idx=1;
    } else if((gs_cfg.target_stick==GS_TARGET_MOUSE && (player.style_set&HidNpadStyleTag_NpadJoyRight)) ||
       (gs_cfg.target_stick!=GS_TARGET_MOUSE && gs_target_offset==base+offsetof(HidNpadInternalState,joy_right_lifo))) {
        npad=&player;
        motion_ring=&player.joy_right_six_axis_sensor_lifo;
        handle.npad_style_index=7;
        handle.player_number=HidNpadIdType_No1;
        handle.device_idx=1;
    } else if((gs_cfg.target_stick==GS_TARGET_MOUSE && (player.style_set&HidNpadStyleTag_NpadFullKey)) ||
       (gs_cfg.target_stick!=GS_TARGET_MOUSE && gs_target_offset==base+offsetof(HidNpadInternalState,full_key_lifo))) {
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
        if(read_latest(*motion_ring,motion) &&
           (gs_cfg.target_stick==GS_TARGET_MOUSE || (motion.attributes&HidSixAxisSensorAttribute_IsConnected))) {
            if(gs_cfg.target_stick!=GS_TARGET_MOUSE && motion.sampling_number!=native_last_sample_) {
                // Drain contiguous, stable unread native reports when the
                // LIFO still contains them. Do not backfill pre-activation data.
                constexpr size_t cap=sizeof(motion_ring->storage)/sizeof(motion_ring->storage[0]);
                HidSixAxisSensorState reports[cap]{};
                reports[0]=motion;size_t count=1;
                if(gs_precision_seen && gs_precision_source==1 && now>=gs_precision_wall &&
                   now-gs_precision_wall<=50 && motion.sampling_number>gs_precision_seq &&
                   motion.sampling_number-gs_precision_seq>1) {
                    const u64 tail=__atomic_load_n(&motion_ring->header.tail,__ATOMIC_ACQUIRE);
                    const u64 available=__atomic_load_n(&motion_ring->header.count,__ATOMIC_ACQUIRE);
                    if(tail<cap && available<=cap && available>1) {
                        // Verify this tail really is the latest already read.
                        HidSixAxisSensorState verify{};
                        const auto read_at=[&](size_t index,HidSixAxisSensorState &v) {
                            const auto &slot=motion_ring->storage[index];
                            const u64 guard=__atomic_load_n(&slot.sampling_number,__ATOMIC_ACQUIRE);
                            if(guard&1)return false;
                            memcpy(&v,&slot.state,sizeof(v));
                            __atomic_thread_fence(__ATOMIC_ACQUIRE);
                            return guard==__atomic_load_n(&slot.sampling_number,__ATOMIC_RELAXED) &&
                                (v.attributes&HidSixAxisSensorAttribute_IsConnected);
                        };
                        if(read_at(tail,verify)&&verify.sampling_number==motion.sampling_number) {
                            for(size_t j=1;j<available && j<cap && motion.sampling_number>j && motion.sampling_number-j>gs_precision_seq;j++) {
                                HidSixAxisSensorState v{};
                                if(!read_at((tail+cap-j)%cap,v) || v.sampling_number!=motion.sampling_number-j)break;
                                reports[count++]=v;
                            }
                        }
                    }
                }
                native_last_sample_=motion.sampling_number;
                for(size_t j=count;j>0;--j) {
                    const auto &v=reports[j-1];
                    GsMotion sample{};sample.timestamp_ms=now;
                    sample.wx=v.angular_velocity.x;sample.wy=v.angular_velocity.y;sample.wz=v.angular_velocity.z;
                    sample.ax=v.acceleration.x;sample.ay=v.acceleration.y;sample.az=v.acceleration.z;sample.valid=true;
                    if(gs_push_precision_sample(sample,1,v.sampling_number,0,v.delta_time,now)) {
                        native_last_ms_=now;new_precision_sample=true;
                        // Advance the real filter for recovered earlier reports;
                        // only the final command is published to the controller.
                        if(j>1 && have_pad) {
                            const u64 buttons[6]={HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y};
                            GyroStickSettings effective{};
                            gs_effective_settings(&gs_cfg,gs_cfg.cursor_enabled&&(native_pad.buttons&buttons[gs_cfg.cursor_button]),&effective);
                            const auto &s=gs_selected_stick(native_pad,gs_cfg.target_stick==GS_STICK_LEFT);
                            int x=0,y=0;gs_math_apply(&gs_math,&effective,now,s.x,s.y,&x,&y);
                        }
                    }
                }
            } else if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
                if(motion.sampling_number != native_last_sample_) {
                    native_last_sample_=motion.sampling_number;
                    if(gs_cfg.target_stick==GS_TARGET_MOUSE)native_last_ms_=now;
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
                        if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
                            if(gs_source_used!=1) gs_math_reset(&gs_math);
                            gs_source_used=1;
                            gs_math_push(&gs_math,&sample);
                        } else if(gs_push_precision_sample(sample,1,motion.sampling_number,0,motion.delta_time,now)) {
                            native_last_ms_=now;
                            new_precision_sample=true;
                        }
                    }
                }
            }
            have_gyro=native_last_ms_ && now>=native_last_ms_ && now-native_last_ms_<(gs_cfg.target_stick==GS_TARGET_MOUSE?120:50);
        }
    }
    // Do not switch a healthy native stream just because its ring snapshot
    // briefly raced the writer. Only accepted fresh reports confer ownership.
    if(gs_cfg.target_stick!=GS_TARGET_MOUSE)
        have_gyro=gs_cfg.source!=2 && gs_precision_seen && gs_precision_source==1 &&
            now>=gs_precision_wall && now-gs_precision_wall<=50;
    (void)npad;

    // Proven SevenSix registration path from the original Console Gyro Bridge.
    // In Auto mode it provides tablet motion when a controller's motion ring
    // is absent (e.g. titles that do not activate their own SixAxis).
    if(gs_active &&
       (gs_cfg.source==2 || (gs_cfg.source==0 && !have_gyro))) {
        if(!started_ && !game_registered_ && !sensor_poisoned) StartSensor();
        gyro::Input input{};
        if(ReadSensor(input) && (gs_cfg.target_stick==GS_TARGET_MOUSE ?
            input.sample!=last_fused_sample_ : !gs_last_fused_observed ||
            input.sample!=last_fused_sample_ || input.timestamp!=gs_last_fused_stamp)) {
            last_fused_sample_=input.sample;
            gs_last_fused_stamp=input.timestamp;gs_last_fused_observed=true;
            GsMotion sample{};
            sample.timestamp_ms=now;
            sample.wx=input.raw[3];
            sample.wy=input.raw[4];
            sample.wz=input.raw[5];
            sample.ax=input.raw[0];
            sample.ay=input.raw[1];
            sample.az=input.raw[2];
            sample.valid=true;
            if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
                if(gs_source_used!=2) gs_math_reset(&gs_math);
                gs_source_used=2;
                gs_math_push(&gs_math,&sample);
            } else {
                // Same validation contract as pinned Console Gyro Bridge.
                bool valid=input.timestamp!=0;
                float qnorm=0;
                for(unsigned k=0;k<10;k++)valid=valid&&std::isfinite(input.raw[k]);
                for(unsigned k=0;k<3;k++)valid=valid&&fabsf(input.raw[k])<=32 && fabsf(input.raw[k+3])<=20;
                for(unsigned k=6;k<10;k++)qnorm+=input.raw[k]*input.raw[k];
                if(valid && qnorm>=0.81f && qnorm<=1.21f &&
                   gs_push_precision_sample(sample,2,input.sample,input.timestamp,0,now))new_precision_sample=true;
            }
        }
    } else if(started_ && gs_cfg.source!=2) {
        PauseSensor();
    }

    // Precision: bounded adaptive startup or explicit manual request only.
    // The original periodic mouse calibration is intentionally unchanged.
    if(!gs_active || !have_pad) {
        gs_auto.cancel();gs_precision_cal.reset();gs_prev_active=false;
    } else {
        const bool changed=!gs_prev_active || gs_cal_source!=gs_source_used || gs_cal_pad!=gs_target_offset;
        if(changed) {
            if(gs_prev_active && gs_cal_pad!=gs_target_offset) {
                gs_math.calibration_state=0;
                for(unsigned k=0;k<3;k++)gs_math.gyro_bias[k]=0;
                gs_math.filtering=false;
            }
            gs_auto.cancel();gs_precision_cal.reset();gs_cal_source=gs_source_used;gs_cal_pad=gs_target_offset;
            if(gs_cfg.target_stick==GS_TARGET_MOUSE)gs_auto.request();
            else if(gs_math.count && gs_precision_request.initial(gs_cfg.auto_calibrate,gs_math.calibration_state==2)) {
                gs_precision_request.start(now,false);gs_auto.request();
            }
        }
        if(gs_cal_request && (gs_cfg.target_stick==GS_TARGET_MOUSE || gs_math.count)) {
            if(gs_cfg.target_stick!=GS_TARGET_MOUSE)gs_precision_request.start(now,true);
            gs_auto.request();gs_precision_cal.reset();gs_cal_request=false;
        }
        if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
            if(gs_cfg.auto_calibrate && gs_auto.due(now))gs_auto.request();
        } else if(gs_auto.pending && (gs_precision_request.expired(now) ||
                  (!gs_precision_request.manual && !gs_cfg.auto_calibrate))) {
            gs_auto.cancel();gs_precision_cal.reset();
        }
        if(gs_math.count && now>=gs_math.latest_ms && now-gs_math.latest_ms<=50) {
            const auto &v=gs_math.samples[(gs_math.next+GS_MOTION_BUFFER-1)%GS_MOTION_BUFFER];
            bool calibrated=false;
            if(gs_cfg.target_stick==GS_TARGET_MOUSE) {
                calibrated=gs_auto.observe(v.timestamp_ms,v.wx,v.wy,v.wz,v.ax,v.ay,v.az);
            } else if(gs_auto.pending) {
                const u64 cursor_buttons[6]={HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y};
                const auto &stick=gs_selected_stick(native_pad,gs_cfg.target_stick==GS_STICK_LEFT);
                const bool aiming=gs_cfg.cursor_enabled && (native_pad.buttons&cursor_buttons[gs_cfg.cursor_button]);
                const float magnitude=hypotf(stick.x,stick.y);
                const float engage=static_cast<float>(gs_cfg.stick_gate);
                const bool stick_owns=gs_stick_owns(gs_math.stick_active,magnitude,engage);
                const bool testing=gs_validate_test(&gs_test,static_cast<u32>(now)) &&
                    gs_test.target==gs_cfg.target_stick;
                // Break the stillness proof immediately on input, even between
                // reports. Never re-observe an old report after this reset.
                if(aiming || stick_owns || testing)gs_precision_cal.reset();
                else if(new_precision_sample)calibrated=gs_precision_cal.observe(
                    v.timestamp_ms,v.sensor_dt_s,v.wx,v.wy,v.wz,v.ax,v.ay,v.az,
                    gs_math.gyro_bias,gs_math.calibration_state==2,true,gs_auto.bias,
                    gs_precision_request.manual,v.report_id);
                if(calibrated){gs_auto.pending=false;gs_auto.last_done=v.timestamp_ms;gs_auto.clear_samples();}
            }
            if(calibrated) {
                for(unsigned k=0;k<3;k++)gs_math.gyro_bias[k]=gs_auto.bias[k];
                gs_math.calibration_state=2;gs_math.filtering=false;
                if(gs_capture_recording() && gs_cfg.target_stick!=GS_TARGET_MOUSE){
                    GsCaptureRow r{};r.kind=4;r.report=gs_precision_report_id;r.source=gs_source_used;
                    for(unsigned k=0;k<3;k++)r.v[k]=gs_math.gyro_bias[k];
                    gs_capture_add(r);
                }
                gs_math.yaw_reference_valid=false;
                gs_p_reset(&gs_math.rate_filter);
                gs_math.previous_sample_ms=0;gs_math.previous_report_id=0;gs_math.precision_accel=0;
            }
        }
        else if(gs_cfg.target_stick!=GS_TARGET_MOUSE)gs_precision_cal.reset();
        gs_prev_active=true;
    }

    gs_math.precision_kernel=gs_cfg.target_stick!=GS_TARGET_MOUSE;
    const auto &native_stick=gs_selected_stick(native_pad,gs_cfg.target_stick==GS_STICK_LEFT);
    int native_x=have_pad?native_stick.x:0;
    int native_y=have_pad?native_stick.y:0;
    int adjusted_x=native_x,adjusted_y=native_y;
    bool fresh=false;
    bool cursor_held=false;
    GyroStickSettings effective=gs_cfg;
    if(gs_active && have_pad && gs_cfg.target_stick!=GS_TARGET_MOUSE) {
        const u64 cursor_buttons[6]={
            HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,
            HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y
        };
        cursor_held=gs_cfg.cursor_enabled && (native_pad.buttons&cursor_buttons[gs_cfg.cursor_button]);
        gs_effective_settings(&gs_cfg,cursor_held,&effective);
        // On a mode transition, discard only the old gain/filter history.
        // Preserve calibration, recent sensor samples and stick ownership.
        if(cursor_held!=gs_diag_cursor) {
            // The normalized rate filter is independent of the ZL gain.
            // Do not reset it on a button edge.
            gs_math.filtering=false;
            gs_math.last_calc_ms=0;gs_math.smoothed_x=gs_math.smoothed_y=0;
        }
        // The stillness candidate must not prevent aiming while ZL is held.
        // Before the first accepted bias use zero offset; subsequent requests
        // retain the last accepted offset while collecting a new candidate.
        fresh=gs_math_apply(&gs_math,&effective,now,native_x,native_y,&adjusted_x,&adjusted_y);
    }
    const bool was_test=gs_test_active;
    gs_test_active=gs_active && have_pad && gs_cfg.target_stick!=GS_TARGET_MOUSE &&
        gs_validate_test(&gs_test,static_cast<u32>(now)) && gs_test.target==gs_cfg.target_stick;
    if(gs_test_active) {
        // Exact output (no gain, compensation, gesture, smoothing or physical input).
        adjusted_x=gs_test.x;adjusted_y=gs_test.y;fresh=true;
    } else if(was_test) {
        // Restore ordinary processing on the next sample, no retained test signal.
        gs_math.filtering=false;
        gs_p_reset(&gs_math.rate_filter);gs_math.previous_sample_ms=0;gs_math.previous_report_id=0;gs_math.precision_accel=0;
    }
    gs_diag_cursor=cursor_held;
    gs_live.live_sense_x=effective.sense_x;gs_live.live_sense_y=effective.sense_y;
    gs_live.live_st_gain=effective.stick_gain_pct;gs_live.live_ad=effective.anti_deadzone;
    gs_live.live_st_ad=effective.st_sync?effective.anti_deadzone:effective.st_anti_deadzone;
    gs_live.live_st_micro=effective.st_micro_pct;gs_live.live_fast=effective.gyro_speed_curve_pct;
    gs_live.live_test=gs_test_active;
    gs_live.live_saturated=fresh&&(abs(adjusted_x)>=32767||abs(adjusted_y)>=32767);
    gs_record_stick_trace(now,fresh && gs_active?gs_math.mode:0,
                          adjusted_x,adjusted_y);
    gs_delta_x=fresh?adjusted_x-native_x:0;
    gs_delta_y=fresh?adjusted_y-native_y:0;
    gs_absolute_x=adjusted_x;gs_absolute_y=adjusted_y;
    gs_patch_sample=native_pad.sampling_number;
    // Zero is a valid exclusive gyro command. Do not skip an absolute
    // override just because the snapshot happened to equal the target.
    gs_patch_enabled=gs_test_active||(fresh&&(gs_math.precision_kernel || gs_delta_x || gs_delta_y));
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
        gs_mouse_activation_result=SensorCommand(21,&aruid_,sizeof(aruid_));
        gs_mouse_activated=R_SUCCEEDED(gs_mouse_activation_result);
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
    gs_mouse_virtual=false;
    gs_mouse_mask=0;
    gs_live.live_mouse_clutch=0;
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
        // Frozen mouse defaults: previous numeric turns/s cutoff and EMA.
        // The physical GS noise/window controls no longer reinterpret them.
        rate.deadzone_mrad=15;rate.smoothing_ms=10;
        rate.anti_deadzone=rate.anti_deadzone_buffer=0;
        rate.st_sync=0;rate.st_anti_deadzone=0;rate.st_micro_pct=100;
        rate.lateral_on=rate.lateral_y_on=0;
        rate.gyro_speed_curve_pct=rate.accel_boost=0;
        gs_seal_settings(&rate);
        const u64 clutch_keys[10]={HidNpadButton_Left,HidNpadButton_Right,HidNpadButton_Down,
            HidNpadButton_StickL,HidNpadButton_StickR,HidNpadButton_X,HidNpadButton_Y,
            HidNpadButton_ZL,HidNpadButton_ZR,0};
        const u64 clutch_key=clutch_keys[gs_cfg.mouse_clutch_button];
        const bool clutch=(native_pad.buttons&clutch_key)!=0;
        // Discard filter history during repositioning and first resumed sample.
        // Preserve calibration, ownership, and click latches.
        if(clutch || gs_mouse_motion.clutched) {
            gs_math.filtering=false;gs_math.last_calc_ms=0;
            gs_math.smoothed_x=gs_math.smoothed_y=0;
        }
        int vx=0,vy=0;
        const bool motion_ok=gs_math_apply(&gs_math,&rate,now,0,0,&vx,&vy) &&
                             gs_math.calibration_state==2 &&
                             gs_math.count && now>=gs_math.latest_ms &&
                             now-gs_math.latest_ms<=50;
        const u64 keys[5]={HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR,0};
        const u64 key=keys[gs_cfg.mouse_button],left_key=keys[gs_cfg.mouse_left_button];
        const u64 mouse_keys=key|left_key;
        constexpr u64 gs_menu=HidNpadButton_ZL|HidNpadButton_ZR|HidNpadButton_Up;
        constexpr u64 tesla_menu=HidNpadButton_L|HidNpadButton_R|HidNpadButton_Up|HidNpadButton_StickR;
        const u64 buttons=native_pad.buttons;
        // Suppress mouse clicks while entering either menu chord, including
        // a partial shoulder+Up chord. Pass the original controller buttons.
        const bool chord=(buttons&GS_TRIGGER_COMBO)==GS_TRIGGER_COMBO ||
            (buttons&gs_menu)==gs_menu || (buttons&tesla_menu)==tesla_menu ||
            ((buttons&HidNpadButton_Up) && (buttons&mouse_keys));
        gs_mouse_motion.step(now,vx,-vy,gs_cfg.mouse_gain_pct,
                             (buttons&key)!=0,
                             gs_cfg.mouse_toggle!=0,motion_ok&&!chord,(buttons&left_key)!=0,clutch);
        gs_mouse_virtual=gs_publish_mouse(now);
        // Do not swallow the game's shoulder button until the system accepts
        // the virtual mouse AND a usable calibrated sensor is available.
        if(gs_mouse_virtual && gs_mouse_activated && motion_ok && !chord) {
            gs_mouse_mask=mouse_keys|clutch_key;
            gs_live.live_mouse_clutch=gs_mouse_motion.clutched;
        }
    } else gs_release_mouse();
    // The operating system now publishes mouse samples. Mirror its entire
    // native LIFO with the original guard/sequence; never synthesize a ring.
    mirror_view(real,false,gs_patch_enabled||gs_mouse_mask!=0,false);
    // Observe both the requested output and the actual last published mouse
    // record. No per-frame SD writes; the existing rate limiter applies.
    gs_live.live_target=gs_cfg.target_stick;
    gs_live.live_pad=have_pad;
    gs_live.live_sensor=gs_math.count && now>=gs_math.latest_ms && now-gs_math.latest_ms<=50;
    const u64 keys_mouse[5]={HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR,0};
    const u64 keys_stick[6]={HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y};
    const u64 key=gs_cfg.target_stick==GS_TARGET_MOUSE?keys_mouse[gs_cfg.mouse_button]:keys_stick[gs_cfg.cursor_button];
    gs_live.live_key_down=have_pad && (native_pad.buttons&key);
    gs_live.live_mouse_left_down=have_pad && gs_cfg.target_stick==GS_TARGET_MOUSE && (native_pad.buttons&keys_mouse[gs_cfg.mouse_left_button]);
    gs_live.live_native_x=native_x;gs_live.live_native_y=native_y;
    gs_live.live_output_x=fresh?adjusted_x:native_x;
    gs_live.live_output_y=fresh?adjusted_y:native_y;
    HidNpadCommonState actual_pad{};
    bool actual_ok=false;
    if(have_pad && gs_target_offset!=GS_NO_PAD_RING) {
        const auto *view=static_cast<const u8 *>(shmemGetAddr(&fake));
        const auto *ring=reinterpret_cast<const HidNpadCommonLifo *>(view+gs_target_offset);
        actual_ok=read_latest(*ring,actual_pad);
        if(actual_ok && gs_cfg.target_stick!=GS_TARGET_MOUSE) {
            const auto &s=gs_selected_stick(actual_pad,gs_cfg.target_stick==GS_STICK_LEFT);
            gs_live.live_output_x=s.x;gs_live.live_output_y=s.y;
        }
    }
    gs_live.fresh=actual_ok?1U:0U;
    gs_live.test_ack=gs_test_active && actual_ok && actual_pad.sampling_number==gs_test_published_sample &&
        gs_test.request_id==gs_test_published_id && gs_live.live_output_x==gs_test.x && gs_live.live_output_y==gs_test.y ? gs_test_published_id:0;
    if(!gs_test_active){gs_test_published_id=0;gs_test_published_sample=0;}
    if(!actual_ok && gs_cfg.target_stick!=GS_TARGET_MOUSE)gs_live.live_output_x=gs_live.live_output_y=0;
    if(gs_capture_recording() && gs_cfg.target_stick!=GS_TARGET_MOUSE) {
        GsCaptureRow r{};r.kind=2;r.source=gs_source_used;r.report=gs_precision_report_id;
        r.sequence=native_pad.sampling_number;r.device_ns=actual_ok?actual_pad.sampling_number:0;
        r.buttons=native_pad.buttons;
        r.flags=(gs_active?1U:0U)|(have_pad?2U:0U)|(fresh?4U:0U)|(cursor_held?8U:0U)|
            (actual_ok?16U:0U)|(new_precision_sample?32U:0U)|(gs_test_active?64U:0U)|
            (gs_math.mode<<8)|(gs_math.calibration_state<<16)|(gs_auto.pending?0x1000000U:0U);
        r.v[0]=gs_math.diag_mapped_x;r.v[1]=gs_math.diag_mapped_y;
        r.v[2]=gs_math.diag_filtered_x;r.v[3]=gs_math.diag_filtered_y;
        r.v[4]=gs_math.diag_cut_x;r.v[5]=gs_math.diag_cut_y;
        r.v[6]=gs_math.last_pre_x;r.v[7]=gs_math.last_pre_y;
        r.v[8]=native_x;r.v[9]=native_y;r.v[10]=adjusted_x;r.v[11]=adjusted_y;
        r.v[12]=effective.sense_x;r.v[13]=effective.sense_y;
        r.v[14]=effective.anti_deadzone;r.v[15]=effective.deadzone_mrad;r.v[16]=effective.smoothing_ms;
        r.v[17]=actual_ok?gs_live.live_output_x:0;r.v[18]=actual_ok?gs_live.live_output_y:0;
        r.v[19]=effective.anti_deadzone_buffer;
        gs_capture_add(r);
    }
    gs_live.live_mouse_virtual=gs_mouse_virtual;
    gs_live.live_mouse_native=gs_mouse_native_connected;
    HidMouseState published{};
    auto *published_view=static_cast<const HidSharedMemory *>(shmemGetAddr(&fake));
    const bool published_ok=read_latest(published_view->mouse.lifo,published);
    gs_live.live_mouse_right=published_ok && (published.buttons&HidMouseButton_Right);
    gs_live.live_mouse_left=published_ok && (published.buttons&HidMouseButton_Left);
    gs_live.live_mouse_x=published.x;gs_live.live_mouse_y=published.y;
    gs_live.live_mouse_dx=published.delta_x;gs_live.live_mouse_dy=published.delta_y;
    gs_live.live_mouse_sample=static_cast<u32>(published.sampling_number);
    gs_live.live_mouse_attributes=published.attributes;
    gs_live.live_mouse_result=gs_mouse_result;
    gs_live.live_mouse_activation_result=gs_mouse_activation_result;
    gs_live.live_mouse_activated=gs_mouse_activated;
    gs_last_status_counter++;
    gs_write_status(now);
}
