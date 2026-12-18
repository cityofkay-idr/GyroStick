// Fixed-memory, one-shot end-to-end precision capture. Worker owns all state.
struct GsCaptureHeader {
    u32 magic,version,header_bytes,row_bytes,count,dropped,flags,reserved;
    u64 start_ms,epoch;
};
struct GsCaptureRow {
    u64 time_us,report,sequence,device_ns,buttons;
    u32 kind,source,flags,reserved;
    float v[20];
};
static_assert(sizeof(GsCaptureHeader)==48 && sizeof(GsCaptureRow)==136);
constexpr unsigned GS_CAPTURE_CAPACITY=4096;
static GsCaptureRow gs_capture_rows[GS_CAPTURE_CAPACITY];
GsCaptureCommand gs_capture_cmd{};
GyroStickSettings gs_capture_cfg{};
u64 gs_capture_poll_ms=0,gs_capture_last_request=0;
u32 gs_capture_count=0,gs_capture_dropped=0,gs_capture_state=0;
u64 gs_capture_clock_us(){return armTicksToNs(armGetSystemTick())/1000ULL;}
bool gs_capture_recording(){return gs_capture_state==2;}
void gs_capture_result(u32 state) {
    gs_capture_state=state;
    const GsCaptureResult result{gs_capture_cmd.request_ms,GS_CAPTURE_MAGIC,state,gs_capture_count,gs_capture_dropped};
    FILE *f=fopen(GS_CAPTURE_RESULT_PATH ".tmp","wb");
    if(!f)return;
    bool ok=fwrite(&result,1,sizeof(result),f)==sizeof(result);
    ok=fclose(f)==0&&ok;
    if(ok){remove(GS_CAPTURE_RESULT_PATH);rename(GS_CAPTURE_RESULT_PATH ".tmp",GS_CAPTURE_RESULT_PATH);}
    else remove(GS_CAPTURE_RESULT_PATH ".tmp");
}
void gs_capture_save(bool complete) {
    if(!gs_capture_count){gs_capture_result(6);return;}
    // A full wall-clock window without any accepted gyro or published HID
    // cannot be called a complete end-to-end recording.
    bool sensor=false,published=false;
    for(u32 i=0;i<gs_capture_count;i++){
        const auto &row=gs_capture_rows[i];
        sensor|=row.kind==1 && (row.flags&1U);
        published|=row.kind==3;
    }
    complete=complete && sensor && published;
    mkdir("sdmc:/config",0777);mkdir("sdmc:/config/gyrostick",0777);mkdir(GS_CAPTURE_DIR,0777);
    char date[32]="unknown-date";
    const time_t epoch=static_cast<time_t>(gs_capture_cmd.epoch);
    struct tm tm{};
    if(epoch>0 && gmtime_r(&epoch,&tm))strftime(date,sizeof(date),"%Y-%m-%d_%H-%M-%S",&tm);
    char path[160]{},tmp[168]{};
    snprintf(path,sizeof(path),GS_CAPTURE_DIR "/GyroStick_%s_%llu.gsc",date,
        static_cast<unsigned long long>(gs_capture_cmd.request_ms));
    snprintf(tmp,sizeof(tmp),"%s.tmp",path);
    GsCaptureHeader h{GS_CAPTURE_MAGIC,1,sizeof(GsCaptureHeader)+sizeof(GyroStickSettings),
        sizeof(GsCaptureRow),gs_capture_count,gs_capture_dropped,complete?1U:0U,0,
        gs_capture_cmd.request_ms+GS_CAPTURE_WAIT_MS,gs_capture_cmd.epoch};
    FILE *f=fopen(tmp,"wb");
    bool ok=false;
    if(f) {
        ok=fwrite(&h,1,sizeof(h),f)==sizeof(h) &&
            fwrite(&gs_capture_cfg,1,sizeof(gs_capture_cfg),f)==sizeof(gs_capture_cfg) &&
            fwrite(gs_capture_rows,sizeof(GsCaptureRow),gs_capture_count,f)==gs_capture_count;
        ok=fclose(f)==0&&ok;
    }
    if(ok)ok=rename(tmp,path)==0;
    if(!ok)remove(tmp);
    gs_capture_result(ok?(complete?3U:5U):4U);
}
void gs_capture_poll(u64 now) {
    if(gs_capture_state==1 || gs_capture_state==2) {
        const u64 start=gs_capture_cmd.request_ms+GS_CAPTURE_WAIT_MS;
        if(now>=start+GS_CAPTURE_LENGTH_MS){gs_capture_save(gs_capture_state==2);return;}
        if(gs_capture_state==1 && now>=start)gs_capture_state=2;
        return;
    }
    if(gs_capture_poll_ms && now-gs_capture_poll_ms<100)return;
    gs_capture_poll_ms=now;
    GsCaptureCommand cmd{};
    FILE *f=fopen(GS_CAPTURE_COMMAND_PATH,"rb");if(!f)return;
    const bool ok=fread(&cmd,1,sizeof(cmd),f)==sizeof(cmd) && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(!ok || cmd.magic!=GS_CAPTURE_MAGIC || cmd.reserved || !cmd.request_ms ||
        cmd.request_ms==gs_capture_last_request || now<cmd.request_ms ||
        now-cmd.request_ms>=GS_CAPTURE_WAIT_MS)return;
    gs_capture_last_request=cmd.request_ms;gs_capture_cmd=cmd;
    remove(GS_CAPTURE_COMMAND_PATH);
    gs_capture_count=gs_capture_dropped=0;gs_capture_cfg=gs_cfg;
    gs_capture_result(1);
}
void gs_capture_add(GsCaptureRow row) {
    if(!gs_capture_recording())return;
    const u64 start=(gs_capture_cmd.request_ms+GS_CAPTURE_WAIT_MS)*1000ULL;
    const u64 now=gs_capture_clock_us();
    if(now<start || now-start>=GS_CAPTURE_LENGTH_MS*1000ULL)return;
    if(gs_capture_count>=GS_CAPTURE_CAPACITY){++gs_capture_dropped;return;}
    row.time_us=now-start;
    gs_capture_rows[gs_capture_count++]=row;
}
void gs_capture_sensor(const GsMotion &s,u32 source,u64 seq,u64 stamp,bool accepted) {
    if(!gs_capture_recording())return;
    GsCaptureRow r{};r.kind=1;r.source=source;r.report=s.report_id;r.sequence=seq;r.device_ns=stamp;
    r.flags=accepted?1U:0U;
    r.v[0]=s.wx;r.v[1]=s.wy;r.v[2]=s.wz;
    r.v[3]=s.ax;r.v[4]=s.ay;r.v[5]=s.az;
    for(unsigned k=0;k<3;k++)r.v[6+k]=gs_math.gyro_bias[k];
    r.v[9]=s.sensor_dt_s;
    gs_capture_add(r);
}
void gs_capture_published(void *state,void *) {
    if(!gs_capture_recording())return;
    const auto &pad=*static_cast<const HidNpadCommonState *>(state);
    const auto &stick=gs_selected_stick(pad,gs_cfg.target_stick==GS_STICK_LEFT);
    GsCaptureRow r{};r.kind=3;r.source=gs_source_used;r.report=gs_precision_report_id;
    r.sequence=pad.sampling_number;r.buttons=pad.buttons;
    r.flags=(gs_patch_enabled && pad.sampling_number==gs_patch_sample && stick.x==gs_absolute_x && stick.y==gs_absolute_y)?1U:0U;
    r.v[0]=stick.x;r.v[1]=stick.y;
    gs_capture_add(r);
}
