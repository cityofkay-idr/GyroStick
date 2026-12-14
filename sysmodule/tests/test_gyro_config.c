#include "../core/gyro_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned fnv1a_test(const unsigned char *data,size_t count) {
    unsigned h=2166136261u;
    for(size_t i=0;i<count;i++){h^=data[i];h*=16777619u;}
    return h;
}
int main(void) {
  GyroStickSettings s=gs_default_settings();
  assert(sizeof(s)==GS_SETTINGS_FIELDS*4);
  assert(gs_validate_settings(&s) && !s.active && s.source==0);
  assert(s.stick_release_ms==0 && s.stick_gain_pct==120 && GS_CONFIG_VERSION==14);
  assert(s.sense_x==600400 && s.sense_y==600400 && s.gyro_speed_curve_pct==105);
  assert(s.lateral_on==0 && s.lateral_gain==70000 && s.lateral_deadzone_mg==90);
  assert(s.deadzone_mrad==15 && s.anti_deadzone==9840 && s.smoothing_ms==10);
  assert(s.anti_deadzone_buffer==200 && s.orientation_mode==0 &&
         s.deadzone_shape==1 && s.calibrate_nonce==0);
  assert(s.stick_gate==800 && s.accel_boost==20 && s.cross_enabled==0);
  assert(s.invert_x==1 && s.invert_y==0);
  assert(s.cursor_enabled==1 && s.cursor_button==0);
  assert(s.cursor_gain_x_pct==110 && s.cursor_gain_y_pct==70);
  assert(gs_cursor_sensitivity(s.sense_x,s.cursor_gain_x_pct)==660440);
  assert(gs_cursor_sensitivity(s.sense_y,s.cursor_gain_y_pct)==420280);
  assert(s.cursor_fast_pct==90 && s.cursor_anti_deadzone==9800);
  assert(s.mouse_left_button==0 && s.mouse_button==1);
  puts("PASS Astroneer: exact GS/ST, inversion, deadzones and ZL preset");
  s.anti_deadzone=32000;gs_seal_settings(&s);assert(gs_validate_settings(&s));
  s.anti_deadzone=32001;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.anti_deadzone_buffer=4001;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.deadzone_shape=2;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.orientation_mode=3;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s=gs_default_settings();
  s.lateral_axis=3;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.active=1;s.generation++;gs_seal_settings(&s);
  assert(gs_validate_settings(&s));
  unsigned char raw[sizeof(s)];
  memcpy(raw,&s,sizeof(s));
  raw[20]^=1;
  GyroStickSettings corrupted;memcpy(&corrupted,raw,sizeof(s));
  assert(!gs_validate_settings(&corrupted));
  s.deadzone_mrad=301;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  assert(s.lateral_y_on==0 && s.lateral_axis_y==2 &&
         s.lateral_gain_y==70000 && s.lateral_mode==0);
  s.lateral_y_on=2;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.lateral_axis_y=3;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.lateral_smoothing_y_ms=201;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.lateral_mode=2;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();

  // Cursor sensitivity: legacy values unchanged, new upper limit doubled.
  assert(gs_cursor_sensitivity(220000,75)==165000);
  assert(gs_cursor_sensitivity(220000,400)==880000);
  assert(gs_cursor_sensitivity(1000000,400)==2000000);
  assert(gs_cursor_sensitivity(1000,10)==1000);
  GyroStickSettings wide=gs_default_settings();
  wide.sense_x=2000000;wide.cursor_gain_x_pct=400;wide.cursor_gain_y_pct=400;
  gs_seal_settings(&wide);assert(gs_validate_settings(&wide));
  wide.cursor_gain_x_pct=401;gs_seal_settings(&wide);assert(!gs_validate_settings(&wide));

  // Diagnostics must remain OFF by default. v7 telemetry is optional.
  GyroStickSettings base8=gs_default_settings();
  assert(base8.diagnostics_on==0);
  base8.diagnostics_on=1;gs_seal_settings(&base8);
  assert(gs_validate_settings(&base8));
  base8.diagnostics_on=2;gs_seal_settings(&base8);
  assert(!gs_validate_settings(&base8));

  // v7 -> v8 upgrade preserves the cross-axis and cursor controls.
  GyroStickSettings save7=gs_default_settings();
  save7.cross_enabled=1;save7.cross_x_to_y=107;
  save7.cursor_enabled=1;save7.cursor_button=0;
  save7.cursor_gain_x_pct=65;save7.generation=23;
  uint32_t legacy7[GS_LEGACY_V7_FIELDS]={0};
  memcpy(legacy7,&save7,sizeof(legacy7)-4);
  legacy7[1]=7;legacy7[2]=sizeof(legacy7);
  legacy7[GS_LEGACY_V7_FIELDS-1]=fnv1a_test(
     (const unsigned char*)legacy7,sizeof(legacy7)-4);
  GyroStickSettings recovered7={0};
  assert(gs_upgrade_v7_settings(legacy7,sizeof(legacy7),&recovered7));
  assert(gs_validate_settings(&recovered7));
  assert(recovered7.cross_enabled==1 && recovered7.cross_x_to_y==107);
  assert(recovered7.cursor_enabled==1 && recovered7.cursor_gain_x_pct==65);
  assert(recovered7.diagnostics_on==0 && recovered7.generation==23);
  legacy7[9]^=1;
  assert(!gs_upgrade_v7_settings(legacy7,sizeof(legacy7),&recovered7));

  // v8 settings/profile migration retains all old controls and defaults to RS.
  GyroStickSettings save8=gs_default_settings();
  assert(save8.target_stick==GS_STICK_RIGHT);
  save8.sense_x=1234567;save8.invert_x=1;save8.diagnostics_on=1;
  save8.cursor_gain_x_pct=375;save8.generation=57;
  uint32_t legacy8[GS_LEGACY_V8_FIELDS]={0};
  memcpy(legacy8,&save8,sizeof(legacy8)-4);
  legacy8[1]=8;legacy8[2]=sizeof(legacy8);
  legacy8[GS_LEGACY_V8_FIELDS-1]=fnv1a_test((const unsigned char*)legacy8,sizeof(legacy8)-4);
  GyroStickSettings recovered8={0};
  assert(gs_upgrade_v8_settings(legacy8,sizeof(legacy8),&recovered8));
  assert(recovered8.target_stick==GS_STICK_RIGHT && gs_validate_settings(&recovered8));
  save8.cursor_stick_gain_pct=save8.stick_gain_pct;save8.cursor_shape=save8.deadzone_shape;
  save8.mouse_button=0;save8.mouse_left_button=1;
  gs_seal_settings(&save8);
  assert(memcmp(&save8,&recovered8,sizeof(save8))==0);
  recovered8.target_stick=GS_STICK_LEFT;gs_seal_settings(&recovered8);
  assert(gs_validate_settings(&recovered8));
  recovered8.target_stick=3;gs_seal_settings(&recovered8);
  assert(!gs_validate_settings(&recovered8));
  legacy8[9]^=1;
  assert(!gs_upgrade_v8_settings(legacy8,sizeof(legacy8),&recovered8));

  GyroStickSettings save9=gs_default_settings();
  save9.target_stick=GS_STICK_LEFT;save9.sense_y=987654;
  uint32_t legacy9[GS_LEGACY_V9_FIELDS]={0};
  memcpy(legacy9,&save9,sizeof(legacy9)-4);
  legacy9[1]=9;legacy9[2]=sizeof(legacy9);
  legacy9[GS_LEGACY_V9_FIELDS-1]=fnv1a_test((const unsigned char*)legacy9,sizeof(legacy9)-4);
  GyroStickSettings recovered9={0};
  assert(gs_upgrade_v9_settings(legacy9,sizeof(legacy9),&recovered9));
  save9.cursor_stick_gain_pct=save9.stick_gain_pct;save9.cursor_shape=save9.deadzone_shape;
  save9.mouse_button=0;save9.mouse_left_button=1;
  gs_seal_settings(&save9);assert(memcmp(&save9,&recovered9,sizeof(save9))==0);
  recovered9.target_stick=GS_TARGET_MOUSE;recovered9.mouse_toggle=1;
  recovered9.mouse_button=3;recovered9.mouse_gain_pct=400;
  gs_seal_settings(&recovered9);assert(gs_validate_settings(&recovered9));
  recovered9.mouse_button=5;gs_seal_settings(&recovered9);assert(!gs_validate_settings(&recovered9));

  GyroStickSettings save10=gs_default_settings();
  save10.stick_gain_pct=137;save10.deadzone_shape=0;save10.target_stick=GS_TARGET_MOUSE;
  uint32_t legacy10[GS_LEGACY_V10_FIELDS]={0};
  memcpy(legacy10,&save10,sizeof(legacy10)-4);
  legacy10[1]=10;legacy10[2]=sizeof(legacy10);
  legacy10[GS_LEGACY_V10_FIELDS-1]=fnv1a_test((const unsigned char*)legacy10,sizeof(legacy10)-4);
  GyroStickSettings upgraded10={0};
  assert(gs_upgrade_v10_settings(legacy10,sizeof(legacy10),&upgraded10));
  assert(upgraded10.target_stick==GS_TARGET_MOUSE && upgraded10.cursor_stick_gain_pct==137 &&
         upgraded10.cursor_shape==0 && upgraded10.auto_calibrate==1);
  assert(!upgraded10.hud_clock&&!upgraded10.hud_stick);
  upgraded10.hud_clock=2;gs_seal_settings(&upgraded10);assert(!gs_validate_settings(&upgraded10));

  GyroStickSettings save11=gs_default_settings();
  save11.mouse_button=0;save11.mouse_gain_pct=400;save11.mouse_toggle=1;
  save11.target_stick=GS_TARGET_MOUSE;save11.hud_clock=1;
  uint32_t legacy11[GS_LEGACY_V11_FIELDS]={0};
  memcpy(legacy11,&save11,sizeof(legacy11)-4);
  legacy11[1]=11;legacy11[2]=sizeof(legacy11);
  legacy11[GS_LEGACY_V11_FIELDS-1]=fnv1a_test((const unsigned char*)legacy11,sizeof(legacy11)-4);
  GyroStickSettings recovered11={0};
  assert(gs_upgrade_v11_settings(legacy11,sizeof(legacy11),&recovered11));
  save11.mouse_left_button=1;save11.mouse_gain_pct=133;gs_seal_settings(&save11);
  assert(memcmp(&save11,&recovered11,sizeof(save11))==0);
  recovered11.mouse_gain_pct=400;gs_seal_settings(&recovered11);assert(gs_validate_settings(&recovered11));
  recovered11.mouse_gain_pct=401;gs_seal_settings(&recovered11);assert(!gs_validate_settings(&recovered11));
  recovered11.mouse_gain_pct=400;recovered11.mouse_left_button=0;
  gs_seal_settings(&recovered11);assert(!gs_validate_settings(&recovered11));
  recovered11.mouse_button=recovered11.mouse_left_button=GS_MOUSE_BUTTON_OFF;
  gs_seal_settings(&recovered11);assert(gs_validate_settings(&recovered11));
  legacy11[9]^=1;assert(!gs_upgrade_v11_settings(legacy11,sizeof(legacy11),&recovered11));
  puts("PASS v11 migration: preserved right button, new left button, gain limits, no duplicate mapping");

  GyroStickSettings old12=gs_default_settings();old12.mouse_gain_pct=1200;
  uint32_t legacy12[GS_LEGACY_V12_FIELDS]={0};
  memcpy(legacy12,&old12,sizeof(legacy12)-4);legacy12[1]=12;legacy12[2]=sizeof(legacy12);
  legacy12[GS_LEGACY_V12_FIELDS-1]=fnv1a_test((const unsigned char*)legacy12,sizeof(legacy12)-4);
  GyroStickSettings v13={0};assert(gs_upgrade_v12_settings(legacy12,sizeof(legacy12),&v13));
  assert(v13.mouse_gain_pct==400&&v13.cursor_micro_pct==30&&v13.st_sync==0);
  v13.st_sync=1;v13.cursor_anti_deadzone=12345;v13.cursor_micro_pct=17;gs_seal_settings(&v13);
  GyroStickSettings effective;gs_effective_settings(&v13,true,&effective);
  assert(gs_validate_settings(&effective)&&effective.st_anti_deadzone==12345&&effective.gs_micro_pct==17);
  gs_effective_settings(&v13,false,&effective);assert(effective.st_anti_deadzone==v13.anti_deadzone);
  // Exact v13 prefix; the old curve cannot be converted exactly.
  GyroStickSettings old13=gs_default_settings();old13.gs_micro_pct=100;old13.cursor_micro_pct=25;
  uint32_t legacy13[GS_LEGACY_V13_FIELDS]={0};
  memcpy(legacy13,&old13,sizeof(legacy13)-4);legacy13[1]=13;legacy13[2]=sizeof(legacy13);
  legacy13[GS_LEGACY_V13_FIELDS-1]=fnv1a_test((const unsigned char*)legacy13,sizeof(legacy13)-4);
  GyroStickSettings v14={0};assert(gs_upgrade_v13_settings(legacy13,sizeof(legacy13),&v14));
  assert(v14.sense_x==old13.sense_x&&v14.mouse_gain_pct==old13.mouse_gain_pct);
  assert(v14.slow_gain==0&&v14.cursor_slow_gain==30000&&v14.cursor_slow_transition_deg==10&&v14.mouse_clutch_button==GS_CLUTCH_LEFT);
  v14.mouse_clutch_button=7;v14.mouse_button=2;gs_seal_settings(&v14);assert(!gs_validate_settings(&v14));
  v14.mouse_button=1;gs_seal_settings(&v14);assert(gs_validate_settings(&v14));
  gs_effective_settings(&v14,true,&effective);assert(effective.slow_gain==30000&&effective.slow_transition_deg==10);
  puts("PASS v13 migration, absolute slow gain and clutch conflicts");
  GsTestCommand test={GS_CONFIG_MAGIC,1000,32767,GS_STICK_RIGHT,0};gs_seal_test(&test);
  assert(gs_validate_test(&test,1850)&&!gs_validate_test(&test,1851)&&!gs_validate_test(&test,999));
  test.value=32768;gs_seal_test(&test);assert(!gs_validate_test(&test,1000));
  assert(gs_step_value(9840,1,1,0,32000)==9841);
  assert(gs_step_value(9840,50,-1,0,32000)==9790);
  assert(gs_step_value(31999,50,1,0,32000)==32000);
  assert(gs_step_value(1,50,-1,0,32000)==0);
  assert(gs_step_value(9840,0,1,0,32000)==9841);
  assert(gs_snap_value(9876,50,0,32000)==9900);
  assert(gs_snap_value(32767,500,0,32767)==32767);
  assert(gs_snap_value(101,50,1000,2000000)==1100);
  puts("PASS v12 migration, shared compensation, effective ZL settings, test lease, exact slider");
  // Ring structure status metadata must reject corrupted indices.
  GyroStickStatus ring={0};
  ring.magic=GS_CONFIG_MAGIC;ring.version=GS_STATUS_VERSION;
  ring.trace_count=GS_DIAG_POINTS;ring.trace_next=GS_DIAG_POINTS-1;
  gs_seal_status(&ring);
  assert(gs_validate_status(&ring));
  ring.trace_next=GS_DIAG_POINTS;
  gs_seal_status(&ring);
  assert(!gs_validate_status(&ring));

  // Astroneer enables the ZL preset; old migrations keep their prior defaults.
  GyroStickSettings v7=gs_default_settings();
  assert(v7.cross_enabled==0 && v7.cross_x_to_y==100 &&
         v7.cross_y_to_x==100 && v7.cursor_enabled==1);
  assert(v7.cursor_button==0 && v7.cursor_gain_x_pct==110 &&
         v7.cursor_gain_y_pct==70 && v7.cursor_fast_pct==90);
  v7.cross_x_to_y=201;gs_seal_settings(&v7);assert(!gs_validate_settings(&v7));
  v7=gs_default_settings();
  v7.cursor_button=6;gs_seal_settings(&v7);assert(!gs_validate_settings(&v7));
  v7=gs_default_settings();
  v7.cursor_gain_x_pct=9;gs_seal_settings(&v7);assert(!gs_validate_settings(&v7));
  v7=gs_default_settings();

  // v6 (36 data words plus checksum) must preserve existing translation.
  v7.lateral_y_on=1;
  v7.lateral_axis_y=1;
  v7.lateral_gain_y=150000;
  v7.anti_deadzone=14200;
  v7.generation=88;
  uint32_t legacy_v6[GS_LEGACY_V6_FIELDS]={0};
  memcpy(legacy_v6,&v7,sizeof(legacy_v6)-4);
  legacy_v6[1]=6;
  legacy_v6[2]=sizeof(legacy_v6);
  legacy_v6[GS_LEGACY_V6_FIELDS-1]=fnv1a_test(
      (const unsigned char *)legacy_v6,sizeof(legacy_v6)-4);
  GyroStickSettings upgraded_v6={0};
  assert(gs_upgrade_v6_settings(legacy_v6,sizeof(legacy_v6),&upgraded_v6));
  assert(gs_validate_settings(&upgraded_v6));
  assert(upgraded_v6.lateral_y_on==1 && upgraded_v6.lateral_axis_y==1);
  assert(upgraded_v6.lateral_gain_y==150000 &&
         upgraded_v6.anti_deadzone==14200 && upgraded_v6.generation==88);
  assert(upgraded_v6.cross_enabled==0 && upgraded_v6.cursor_enabled==0);
  assert(upgraded_v6.cursor_gain_x_pct==75 && upgraded_v6.cursor_gain_y_pct==75 && upgraded_v6.cursor_anti_deadzone==4800);
  legacy_v6[11]^=1;
  assert(!gs_upgrade_v6_settings(legacy_v6,sizeof(legacy_v6),&upgraded_v6));

  // Preserve the last v5 29 data fields; migrate only new v6 controls.
  GyroStickSettings saved_v5=gs_default_settings();
  saved_v5.sense_y=295000;
  saved_v5.lateral_axis=1;
  saved_v5.lateral_gain=120000;
  saved_v5.anti_deadzone=18000;
  saved_v5.generation=65;
  uint32_t legacy_v5[GS_LEGACY_V5_FIELDS]={0};
  memcpy(legacy_v5,&saved_v5,sizeof(legacy_v5)-4);
  legacy_v5[1]=5;
  legacy_v5[2]=sizeof(legacy_v5);
  legacy_v5[GS_LEGACY_V5_FIELDS-1]=fnv1a_test(
      (const unsigned char *)legacy_v5,sizeof(legacy_v5)-4);
  GyroStickSettings upgraded_v5={0};
  assert(gs_upgrade_v5_settings(legacy_v5,sizeof(legacy_v5),&upgraded_v5));
  assert(gs_validate_settings(&upgraded_v5));
  assert(upgraded_v5.sense_y==295000 && upgraded_v5.generation==65);
  assert(upgraded_v5.lateral_axis==1 && upgraded_v5.lateral_gain==120000 &&
         upgraded_v5.anti_deadzone==18000);
  assert(upgraded_v5.lateral_y_on==0 && upgraded_v5.lateral_axis_y==2);
  legacy_v5[11]^=1;
  assert(!gs_upgrade_v5_settings(legacy_v5,sizeof(legacy_v5),&upgraded_v5));

  // Verify migration of a real v4 layout (25 words + original checksum).
  GyroStickSettings saved=gs_default_settings();
  saved.sense_x=358000;
  saved.anti_deadzone=13000;
  saved.invert_x=1;
  saved.generation=42;
  uint32_t legacy[GS_LEGACY_V4_FIELDS]={0};
  memcpy(legacy,&saved,sizeof(legacy)-4);
  legacy[1]=4;
  legacy[2]=sizeof(legacy);
  legacy[GS_LEGACY_V4_FIELDS-1]=fnv1a_test(
      (const unsigned char *)legacy,sizeof(legacy)-4);
  GyroStickSettings upgraded={0};
  assert(gs_upgrade_v4_settings(legacy,sizeof(legacy),&upgraded));
  assert(gs_validate_settings(&upgraded) && upgraded.generation==42);
  assert(upgraded.sense_x==358000 && upgraded.anti_deadzone==13000);
  assert(upgraded.invert_x==1 && upgraded.orientation_mode==0);
  assert(upgraded.anti_deadzone_buffer==250);
  legacy[7]^=1;
  assert(!gs_upgrade_v4_settings(legacy,sizeof(legacy),&upgraded));
  assert(!gs_upgrade_v4_settings(legacy,0,&upgraded));

  GyroStickStatus st={0};
  st.magic=GS_CONFIG_MAGIC;st.version=GS_STATUS_VERSION;
  gs_seal_status(&st);assert(gs_validate_status(&st));
  st.live_target=GS_TARGET_MOUSE;st.live_mouse_right=1;gs_seal_status(&st);
  assert(gs_validate_status(&st));
  st.live_mouse_right=2;gs_seal_status(&st);assert(!gs_validate_status(&st));
  st.live_mouse_right=0;st.live_mouse_activated=2;gs_seal_status(&st);assert(!gs_validate_status(&st));
  st.live_mouse_activated=0;st.active=2;gs_seal_status(&st);assert(!gs_validate_status(&st));
  puts("PASS config: defaults, generation, corruption, range, status");
}
