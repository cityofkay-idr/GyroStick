#include "../core/gyro_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
  GyroStickSettings s=gs_default_settings();
  assert(sizeof(s)==GS_SETTINGS_FIELDS*4);
  assert(gs_validate_settings(&s) && !s.active && s.source==0);
  assert(s.stick_release_ms==0 && s.stick_gain_pct==100 && GS_CONFIG_VERSION==4);
  assert(s.sense_x>100000 && s.lateral_on==0 && s.lateral_gain>0);
  assert(s.deadzone_mrad==3 && s.anti_deadzone==4800 && s.smoothing_ms==12);
  s.anti_deadzone=16000;gs_seal_settings(&s);assert(gs_validate_settings(&s));
  s.anti_deadzone=16001;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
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
  GyroStickStatus st={0};
  st.magic=GS_CONFIG_MAGIC;st.version=GS_CONFIG_VERSION;
  gs_seal_status(&st);assert(gs_validate_status(&st));
  st.active=2;gs_seal_status(&st);assert(!gs_validate_status(&st));
  puts("PASS config: defaults, generation, corruption, range, status");
}
