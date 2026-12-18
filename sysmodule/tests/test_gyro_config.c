#include "../core/gyro_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    GyroStickSettings c=gs_default_settings(),e;
    assert(sizeof(c)==GS_SETTINGS_FIELDS*sizeof(uint32_t));
    assert(GS_CONFIG_VERSION==15&&GS_STATUS_VERSION==17);
    assert(sizeof(GsCaptureCommand)==24&&sizeof(GsCaptureResult)==24);
    assert(gs_validate_settings(&c)&&!c.active);
    assert(c.sense_x==95000&&c.sense_y==95000);
    assert(c.cursor_sense_x==105000&&c.cursor_sense_y==67000);
    assert(!c.anti_deadzone&&!c.cursor_anti_deadzone&&!c.accel_boost&&!c.gyro_speed_curve_pct);
    assert(c.stick_gain_pct==100&&c.cursor_stick_gain_pct==100);
    c.sense_x=50000;c.sense_y=62000;
    c.cursor_sense_x=17000;c.cursor_sense_y=23000;
    c.anti_deadzone=10000;c.cursor_anti_deadzone=9000;
    c.st_sync=1;c.deadzone_shape=1;c.cursor_shape=0;
    gs_seal_settings(&c);
    gs_effective_settings(&c,false,&e);
    assert(gs_validate_settings(&e)&&e.sense_x==50000&&e.sense_y==62000);
    assert(e.st_anti_deadzone==10000&&e.st_shape==1);
    gs_effective_settings(&c,true,&e);
    assert(gs_validate_settings(&e)&&e.sense_x==17000&&e.sense_y==23000);
    assert(e.anti_deadzone==9000&&e.st_anti_deadzone==9000&&e.st_shape==0);
    c.sense_x=GS_GAIN_MAX;gs_seal_settings(&c);
    gs_effective_settings(&c,true,&e);assert(e.sense_x==17000);
    c.st_sync=0;c.st_anti_deadzone=7000;c.cursor_st_anti_deadzone=6000;
    c.st_shape=1;c.cursor_stick_gain_pct=150;c.cursor_st_micro_pct=25;
    gs_seal_settings(&c);gs_effective_settings(&c,true,&e);
    assert(gs_validate_settings(&e)&&e.st_anti_deadzone==6000&&e.st_shape==1);
    assert(e.stick_gain_pct==150&&e.st_micro_pct==25);
    c.cursor_enabled=0;gs_seal_settings(&c);gs_effective_settings(&c,true,&e);
    assert(e.sense_x==GS_GAIN_MAX&&e.st_anti_deadzone==7000);
    c=gs_default_settings();c.version=14;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.bytes--;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.sense_x++;assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.cursor_sense_x=GS_GAIN_MAX+1;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.sense_y=GS_GAIN_MIN-1;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.mouse_button=c.mouse_left_button;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    c=gs_default_settings();c.mouse_clutch_button=7;c.mouse_button=2;gs_seal_settings(&c);assert(!gs_validate_settings(&c));
    assert(gs_step_value(9850,1,1,0,32000)==9851);
    assert(gs_step_value(9850,50,-1,0,32000)==9800);
    assert(gs_step_value(1,50,-1,0,32000)==0);
    assert(gs_step_value(31999,50,1,0,32000)==32000);
    assert(gs_snap_value(9876,50,0,32000)==9900);
    assert(gs_snap_value(32767,500,0,32767)==32767);
    GsTestCommand t={GS_CONFIG_MAGIC,1000,123,32767,-32767,GS_STICK_RIGHT,0};
    assert(sizeof(t)==28);
    gs_seal_test(&t);assert(gs_validate_test(&t,1850)&&!gs_validate_test(&t,1851));
    t.x=32768;gs_seal_test(&t);assert(!gs_validate_test(&t,1000));
    for(uint32_t a=0;a<=32767;a+=1)for(uint32_t d=0;d<8;d++) {
        int32_t x,y,u,v;assert(gs_test_vector(a,d,&x,&y));
        assert(gs_test_vector(a,(d+4)%8,&u,&v)&&x==-u&&y==-v);
        assert(x>=-32767&&x<=32767&&y>=-32767&&y<=32767);
        if(!(d&1))assert((x==0||y==0)&&(x==(int32_t)a||x==-(int32_t)a||y==(int32_t)a||y==-(int32_t)a));
    }
    int32_t tx,ty;assert(gs_test_vector(13500,1,&tx,&ty)&&tx==9546&&ty==9546);
    assert(!gs_test_vector(32768,0,&tx,&ty)&&!gs_test_vector(0,8,&tx,&ty));
    t.x=0;t.y=-32768;gs_seal_test(&t);assert(!gs_validate_test(&t,1000));
    t.y=0;t.request_id=0;gs_seal_test(&t);assert(!gs_validate_test(&t,1000));
    c=gs_default_settings();e=c;
    e.hud_stick=1;e.hud_clock=1;e.diagnostics_on=1;e.generation++;e.calibrate_nonce++;e.auto_calibrate=0;
    gs_seal_settings(&e);assert(!gs_motion_settings_changed(&c,&e));
    e.sense_x++;gs_seal_settings(&e);assert(gs_motion_settings_changed(&c,&e));
    GyroStickStatus status={0};status.magic=GS_CONFIG_MAGIC;status.version=GS_STATUS_VERSION;
    gs_seal_status(&status);assert(gs_validate_status(&status));
    status.version=15;gs_seal_status(&status);assert(!gs_validate_status(&status));
    puts("PASS clean settings schema, independent modes, validation, sliders and lease");
    return 0;
}
