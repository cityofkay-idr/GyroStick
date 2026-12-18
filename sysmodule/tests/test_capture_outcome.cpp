// Host regression of the actual capture writer. No console HID/app applet emulation.
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <sys/stat.h>
#include "../core/motion_math.h"
using u32=uint32_t;using u64=uint64_t;
static u64 clock_us=0;
static u64 armGetSystemTick(){return clock_us;}
static u64 armTicksToNs(u64 t){return t*1000;}
struct Stick {int x,y;};
struct HidNpadCommonState {u64 sampling_number,buttons;Stick l,r;};
static const Stick &gs_selected_stick(const HidNpadCommonState &p,bool left){return left?p.l:p.r;}
GyroStickSettings gs_cfg{};
GsMotionMath gs_math{};
u32 gs_source_used=1;
u64 gs_precision_report_id=1,gs_patch_sample=1;
bool gs_patch_enabled=true;
int gs_absolute_x=0,gs_absolute_y=0;
#include "../hid_mitm/gs_capture.inc"
static GsCaptureResult result(){
    GsCaptureResult r{};FILE *f=fopen(GS_CAPTURE_RESULT_PATH,"rb");
    assert(f&&fread(&r,1,sizeof(r),f)==sizeof(r)&&fclose(f)==0);
    return r;
}
static void begin(u64 start){
    gs_capture_cmd={start,1797386400,GS_CAPTURE_MAGIC,0};
    gs_capture_count=gs_capture_dropped=0;gs_capture_cfg=gs_cfg;gs_capture_state=2;
    clock_us=(start+3000)*1000;
}
int main(){
    std::filesystem::create_directories("sdmc:/config/gyrostick");
    gs_cfg=gs_default_settings();
    begin(1000);gs_capture_save(true);
    assert(result().state==6&&result().rows==0);
    assert(!std::filesystem::exists(GS_CAPTURE_DIR));
    begin(10000);GsCaptureRow row{};row.kind=2;
    gs_capture_add(row);gs_capture_save(false);
    assert(result().state==5&&result().rows==1);
    begin(20000);gs_capture_add(row);gs_capture_save(true);
    assert(result().state==5&&result().rows==1); // ticks alone are insufficient
    begin(30000);GsCaptureRow sensor{};sensor.kind=1;sensor.flags=1;
    GsCaptureRow published{};published.kind=3;
    gs_capture_add(sensor);gs_capture_add(row);gs_capture_add(published);gs_capture_save(true);
    assert(result().state==3&&result().rows==3);
    unsigned files=0,complete=0,partial=0;
    for(const auto &p:std::filesystem::directory_iterator(GS_CAPTURE_DIR)){
        FILE *f=fopen(p.path().c_str(),"rb");GsCaptureHeader h{};
        assert(f&&fread(&h,1,sizeof(h),f)==sizeof(h)&&fclose(f)==0);
        assert((h.count==1||h.count==3)&&h.header_bytes==sizeof(h)+sizeof(GyroStickSettings));
        assert(std::filesystem::file_size(p)==h.header_bytes+h.count*h.row_bytes);
        ++files;if(h.flags&1)++complete;else ++partial;
    }
    assert(files==3&&complete==1&&partial==2);
    puts("PASS capture outcome: empty rejected; partial and complete separately reported");
}
