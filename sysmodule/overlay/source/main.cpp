#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <gyro_config.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <string>

namespace {
GyroStickSettings cfg=gs_default_settings();
GyroStickStatus status{};
bool have_status=false;

bool read_cfg() {
    FILE *f=fopen(GS_CONFIG_PATH,"rb");
    if(!f)return false;
    GyroStickSettings temp{};
    bool good=fread(&temp,1,sizeof(temp),f)==sizeof(temp);
    fclose(f);
    if(good&&gs_validate_settings(&temp)){cfg=temp;return true;}
    return false;
}
bool read_status() {
    FILE *f=fopen(GS_STATUS_PATH,"rb");
    if(!f)return false;
    GyroStickStatus tmp{};
    bool good=fread(&tmp,1,sizeof(tmp),f)==sizeof(tmp);
    fclose(f);
    if(good&&gs_validate_status(&tmp)){status=tmp;return true;}
    return false;
}
bool save_cfg() {
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    cfg.generation++;
    gs_seal_settings(&cfg);
    const char *tmp="sdmc:/config/gyrostick/settings.tmp";
    FILE *f=fopen(tmp,"wb");
    if(!f)return false;
    bool ok=fwrite(&cfg,1,sizeof(cfg),f)==sizeof(cfg);
    ok=(fclose(f)==0)&&ok;
    if(!ok){remove(tmp);return false;}
    // FAT rename is not guaranteed atomic on a crash, but the checksum
    // rejects a partial/invalid configuration and the module uses last good.
    remove(GS_CONFIG_PATH);
    if(rename(tmp,GS_CONFIG_PATH)!=0){remove(tmp);return false;}
    return true;
}
std::string source_string(unsigned source) {
    if(source==1)return "Joy-Con";
    if(source==2)return "Console";
    return "Auto";
}
void write_field(uint32_t &field,uint32_t v){field=v;save_cfg();}
}

class GyroGui : public tsl::Gui {
public:
    tsl::elm::ListItem *state=nullptr;
    tsl::elm::ListItem *feedback=nullptr;
    tsl::elm::ListItem *control=nullptr;
    unsigned frames=0;
    virtual tsl::elm::Element *createUI() override {
        read_cfg();
        have_status=read_status();
        if(have_status) cfg.active=status.active; // reflect hotkey toggle before editing sliders
        auto *frame=new tsl::elm::OverlayFrame("GyroStick", "Motion Control v0.7");
        auto *list=new tsl::elm::List();
        list->addItem(new tsl::elm::CategoryHeader("Stick OR gyro: exclusive control"));
        state=new tsl::elm::ListItem("Running",have_status?(status.active?"ON":"OFF"):"No status");
        list->addItem(state);
        feedback=new tsl::elm::ListItem("Motion",have_status?
            source_string(status.source_used):"Waiting");
        list->addItem(feedback);
        control=new tsl::elm::ListItem("Control mode",have_status?
            (status.control_mode==1?"STICK":status.control_mode==2?"RELEASE":
             status.control_mode==3?"GYRO":"IDLE"):"Waiting");
        list->addItem(control);

        auto *enabled=new tsl::elm::ToggleListItem("Gyro assist",have_status?
            status.active!=0:cfg.active!=0);
        enabled->setStateChangedListener([this](bool v){
            cfg.active=v?1:0;
            save_cfg();
        });
        list->addItem(enabled);

        auto *source=new tsl::elm::ListItem("Sensor",source_string(cfg.source));
        source->setClickListener([source](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.source=(cfg.source+1)%3;
            source->setValue(source_string(cfg.source));
            save_cfg();return true;
        });
        list->addItem(source);

        auto *invertx=new tsl::elm::ToggleListItem("Invert X",cfg.invert_x!=0);
        invertx->setStateChangedListener([](bool v){cfg.invert_x=v;save_cfg();});
        list->addItem(invertx);
        auto *inverty=new tsl::elm::ToggleListItem("Invert Y",cfg.invert_y!=0);
        inverty->setStateChangedListener([](bool v){cfg.invert_y=v;save_cfg();});
        list->addItem(inverty);

        slider(list,"Gyro speed horizontal","GX",(cfg.sense_x-1000)/49950,
               [](u8 i){write_field(cfg.sense_x,1000+i*49950);});
        slider(list,"Gyro speed vertical","GY",(cfg.sense_y-1000)/49950,
               [](u8 i){write_field(cfg.sense_y,1000+i*49950);});
        slider(list,"Fast turn boost","FT",cfg.gyro_speed_curve_pct/15,
               [](u8 i){write_field(cfg.gyro_speed_curve_pct,i*15);});
        slider(list,"Gyro deadzone","DZ",cfg.deadzone_mrad/15,
               [](u8 i){write_field(cfg.deadzone_mrad,i*15);});
        slider(list,"Game anti-deadzone","AD",cfg.anti_deadzone/400,
               [](u8 i){write_field(cfg.anti_deadzone,i*400);});
        slider(list,"Smoothing (ms)","SM",cfg.smoothing_ms/10,
               [](u8 i){write_field(cfg.smoothing_ms,i*10);});
        slider(list,"Input delay (ms)","DL",cfg.delay_ms/5,
               [](u8 i){write_field(cfg.delay_ms,i*5);});
        slider(list,"Stick takeover threshold","ST",(cfg.stick_gate-300)/500,
               [](u8 i){write_field(cfg.stick_gate,300+i*500);});
        slider(list,"Physical stick speed %","SP",(cfg.stick_gain_pct-50)/10,
               [](u8 i){write_field(cfg.stick_gain_pct,50+i*10);});
        slider(list,"Stick release wait (ms)","RW",cfg.stick_release_ms/10,
               [](u8 i){write_field(cfg.stick_release_ms,i*10);});
        slider(list,"Angular accel boost","AC",cfg.accel_boost/5,
               [](u8 i){write_field(cfg.accel_boost,i*5);});

        list->addItem(new tsl::elm::CategoryHeader("SIDEWAYS MOVE (accelerometer)"));
        auto *side=new tsl::elm::ToggleListItem("Sideways movement",cfg.lateral_on!=0);
        side->setStateChangedListener([](bool v){cfg.lateral_on=v;save_cfg();});
        list->addItem(side);
        auto *axis=new tsl::elm::ListItem("Sideways sensor axis",
            cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
        axis->setClickListener([axis](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.lateral_axis=(cfg.lateral_axis+1)%3;
            axis->setValue(cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
            save_cfg();return true;
        });
        list->addItem(axis);
        auto *invert_side=new tsl::elm::ToggleListItem("Invert sideways",cfg.lateral_invert!=0);
        invert_side->setStateChangedListener([](bool v){
            cfg.lateral_invert=v;save_cfg();
        });
        list->addItem(invert_side);
        slider(list,"Sideways acceleration speed","SA",cfg.lateral_gain/20000,
               [](u8 i){write_field(cfg.lateral_gain,i*20000);});
        slider(list,"Sideways deadzone (mg)","SD",cfg.lateral_deadzone_mg/20,
               [](u8 i){write_field(cfg.lateral_deadzone_mg,i*20);});
        slider(list,"Sideways smoothing (ms)","SS",cfg.lateral_smoothing_ms/10,
               [](u8 i){write_field(cfg.lateral_smoothing_ms,i*10);});
        list->addItem(new tsl::elm::CategoryHeader("ZL+ZR+X: gyro ON/OFF"));
        list->addItem(new tsl::elm::CategoryHeader("Tesla: L + Down + R3 (opens overlay menu)"));
        auto *defaults=new tsl::elm::ListItem("Reset to defaults","A");
        defaults->setClickListener([](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            const uint32_t next=cfg.generation+1;
            cfg=gs_default_settings();
            cfg.generation=next;
            save_cfg();
            tsl::changeTo<GyroGui>();
            return true;
        });
        list->addItem(defaults);
        frame->setContent(list);
        return frame;
    }
    void slider(tsl::elm::List *list,const std::string &title,const char icon[3],
                u8 progress,std::function<void(u8)> callback) {
        list->addItem(new tsl::elm::CategoryHeader(title));
        auto *bar=new tsl::elm::StepTrackBar(icon,21);
        bar->setProgress(progress>20?20:progress);
        bar->setValueChangedListener(std::move(callback));
        list->addItem(bar);
    }
    virtual void update() override {
        if(++frames%60!=0)return;
        have_status=read_status();
        if(state)state->setValue(have_status?(status.active?"ON":"OFF"):"No status",!status.active);
        if(feedback)feedback->setValue(have_status?
            (status.fresh?source_string(status.source_used):"No gyro output"):"Offline");
        if(control)control->setValue(have_status?
            (status.control_mode==1?"STICK":
             status.control_mode==2?"RELEASE":
             status.control_mode==3?"GYRO":"IDLE"):"Offline");
    }
};

class GyroOverlay : public tsl::Overlay {
public:
    virtual void initServices() override {
        fsdevMountSdmc();
    }
    virtual void exitServices() override {}
    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<GyroGui>();
    }
};
int main(int argc,char **argv) {return tsl::loop<GyroOverlay>(argc,argv);}
