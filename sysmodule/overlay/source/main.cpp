#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <gyro_config.h>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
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
    const size_t bytes=fread(&temp,1,sizeof(temp),f);
    fclose(f);
    if(bytes==sizeof(temp)&&gs_validate_settings(&temp)){
        cfg=temp;return true;
    }
    GyroStickSettings upgraded{};
    if(gs_upgrade_v4_settings(&temp,static_cast<uint32_t>(bytes),&upgraded)){
        cfg=upgraded;return true;
    }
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
    if(source==2)return "Консоль";
    return "Авто";
}
// Very fine 1 mrad/s steps near zero, wide range for noisy hardware.
constexpr uint32_t gyro_deadzone_steps[21]={
     0,1,2,3,4,5,6,7,8,9,10,12,15,20,30,40,60,100,150,220,300
};
u8 gyro_deadzone_index(uint32_t v) {
    u8 best=0;
    uint32_t distance=0xFFFFFFFFu;
    for(u8 i=0;i<21;i++){
        const uint32_t candidate=gyro_deadzone_steps[i];
        const uint32_t delta=v>candidate?v-candidate:candidate-v;
        if(delta<distance){distance=delta;best=i;}
    }
    return best;
}
std::string orientation_string(unsigned v){
    return v==1?"Адаптивный":v==2?"По гравитации":"Обычный";
}
std::string calibration_string(unsigned v){
    return v==1?"Не двигайте":v==2?"Готово":"Нет";
}
void write_field(uint32_t &field,uint32_t v){field=v;save_cfg();}
}

class GyroGui : public tsl::Gui {
public:
    tsl::elm::ListItem *state=nullptr;
    tsl::elm::ListItem *feedback=nullptr;
    tsl::elm::ListItem *control=nullptr;
    tsl::elm::ListItem *calibration=nullptr;
    tsl::elm::ListItem *gyro_speed=nullptr;
    tsl::elm::ListItem *stick_radius=nullptr;
    unsigned frames=0;
    virtual tsl::elm::Element *createUI() override {
        read_cfg();
        have_status=read_status();
        if(have_status) cfg.active=status.active; // reflect hotkey toggle before editing sliders
        auto *frame=new tsl::elm::OverlayFrame("GyroStick", "Точная наводка v0.9");
        auto *list=new tsl::elm::List();
        list->addItem(new tsl::elm::CategoryHeader("Стик ИЛИ датчики"));
        state=new tsl::elm::ListItem("Работа",have_status?(status.active?"ВКЛ":"ВЫКЛ"):"Нет данных");
        list->addItem(state);
        feedback=new tsl::elm::ListItem("Датчик",have_status?
            source_string(status.source_used):"Ожидание");
        list->addItem(feedback);
        control=new tsl::elm::ListItem("Режим",have_status?
            (status.control_mode==1?"СТИК":status.control_mode==2?"ВОЗВРАТ":
             status.control_mode==3?"ГИРО":"ПОКОЙ"):"Ожидание");
        list->addItem(control);
        calibration=new tsl::elm::ListItem("Калибровка",
            have_status?calibration_string(status.calibration_state):"Нет данных");
        list->addItem(calibration);
        gyro_speed=new tsl::elm::ListItem("Скорость датчика",
            have_status?std::to_string(status.gyro_mrad)+" мрад/с":"Нет данных");
        list->addItem(gyro_speed);
        stick_radius=new tsl::elm::ListItem("Радиус стика",
            have_status?std::to_string(status.virtual_radius):"Нет данных");
        list->addItem(stick_radius);
        auto *enabled=new tsl::elm::ToggleListItem("Датчики: вкл/выкл",have_status?
            status.active!=0:cfg.active!=0);
        enabled->setStateChangedListener([this](bool v){
            cfg.active=v?1:0;
            save_cfg();
        });
        list->addItem(enabled);

        auto *source=new tsl::elm::ListItem("Источник",source_string(cfg.source));
        source->setClickListener([source](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.source=(cfg.source+1)%3;
            source->setValue(source_string(cfg.source));
            save_cfg();return true;
        });
        list->addItem(source);

        auto *orient=new tsl::elm::ListItem("Ориентация",orientation_string(cfg.orientation_mode));
        orient->setClickListener([orient](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.orientation_mode=(cfg.orientation_mode+1)%3;
            orient->setValue(orientation_string(cfg.orientation_mode));
            save_cfg();return true;
        });
        list->addItem(orient);
        auto *calibrate=new tsl::elm::ListItem("Калибровать гироскоп","A");
        calibrate->setClickListener([](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            // A sequence change is a request, not a permanent gyro bias.
            // Motion module collects ~32 stationary samples.
            cfg.calibrate_nonce++;
            save_cfg();
            return true;
        });
        list->addItem(calibrate);
        list->addItem(new tsl::elm::CategoryHeader(
            "Калибровка: держать неподвижно"));

        auto *invertx=new tsl::elm::ToggleListItem("Инверсия X",cfg.invert_x!=0);
        invertx->setStateChangedListener([](bool v){cfg.invert_x=v;save_cfg();});
        list->addItem(invertx);
        auto *inverty=new tsl::elm::ToggleListItem("Инверсия Y",cfg.invert_y!=0);
        inverty->setStateChangedListener([](bool v){cfg.invert_y=v;save_cfg();});
        list->addItem(inverty);

        slider(list,"Гироскоп X","GX",(cfg.sense_x-1000)/49950,
               [](u8 i){write_field(cfg.sense_x,1000+i*49950);},
               [](u8 i){return std::to_string(1000+i*49950)+"";},
               std::to_string(cfg.sense_x));
        slider(list,"Гироскоп Y","GY",(cfg.sense_y-1000)/49950,
               [](u8 i){write_field(cfg.sense_y,1000+i*49950);},
               [](u8 i){return std::to_string(1000+i*49950)+"";},
               std::to_string(cfg.sense_y));
        slider(list,"Ускорение поворота","FT",cfg.gyro_speed_curve_pct/15,
               [](u8 i){write_field(cfg.gyro_speed_curve_pct,i*15);},
               [](u8 i){return std::to_string(i*15)+"%";},
               std::to_string(cfg.gyro_speed_curve_pct)+"%");
        slider(list,"Мёртвая зона","DZ",gyro_deadzone_index(cfg.deadzone_mrad),
               [](u8 i){write_field(cfg.deadzone_mrad,gyro_deadzone_steps[i]);},
               [](u8 i){return std::to_string(gyro_deadzone_steps[i])+" мрад/с";},
               std::to_string(cfg.deadzone_mrad)+" мрад/с");
        list->addItem(new tsl::elm::CategoryHeader(
            "ПОРОГ ИГРЫ (анти-мёртвая зона)"));
        slider(list,"Порог грубо","AD",cfg.anti_deadzone/1600,
               [](u8 i){write_field(cfg.anti_deadzone,
                   (uint32_t)std::min(32000u,(uint32_t)i*1600u+
                                            cfg.anti_deadzone%1600u));},
               [](u8 i){return std::to_string(i*1600);},
               std::to_string(cfg.anti_deadzone/1600*1600));
        slider(list,"Порог точно","AF",(cfg.anti_deadzone%1600)/80,
               [](u8 i){write_field(cfg.anti_deadzone,
                   (uint32_t)std::min(32000u,
                       cfg.anti_deadzone/1600u*1600u+(uint32_t)i*80u));},
               [](u8 i){return std::to_string(i*80);},
               std::to_string(cfg.anti_deadzone%1600));
        slider(list,"Запас порога","AB",cfg.anti_deadzone_buffer/200,
               [](u8 i){write_field(cfg.anti_deadzone_buffer,i*200);},
               [](u8 i){return std::to_string(i*200);},
               std::to_string(cfg.anti_deadzone_buffer));
        auto *shape=new tsl::elm::ListItem("Форма порога",
                    cfg.deadzone_shape?"По осям":"Круг");
        shape->setClickListener([shape](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.deadzone_shape=!cfg.deadzone_shape;
            shape->setValue(cfg.deadzone_shape?"По осям":"Круг");
            save_cfg();return true;
        });
        list->addItem(shape);
        slider(list,"Сглаживание","SM",cfg.smoothing_ms/10,
               [](u8 i){write_field(cfg.smoothing_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.smoothing_ms)+" мс");
        slider(list,"Задержка ввода","DL",cfg.delay_ms/5,
               [](u8 i){write_field(cfg.delay_ms,i*5);},
               [](u8 i){return std::to_string(i*5)+" мс";},
               std::to_string(cfg.delay_ms)+" мс");
        slider(list,"Захват стика","ST",(cfg.stick_gate-300)/500,
               [](u8 i){write_field(cfg.stick_gate,300+i*500);},
               [](u8 i){return std::to_string(300+i*500)+"";},
               std::to_string(cfg.stick_gate));
        slider(list,"Скорость стика","SP",(cfg.stick_gain_pct-50)/10,
               [](u8 i){write_field(cfg.stick_gain_pct,50+i*10);},
               [](u8 i){return std::to_string(50+i*10)+"%";},
               std::to_string(cfg.stick_gain_pct)+"%");
        slider(list,"Возврат гироскопа","RW",cfg.stick_release_ms/10,
               [](u8 i){write_field(cfg.stick_release_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.stick_release_ms)+" мс");
        slider(list,"Ускорение рывка","AC",cfg.accel_boost/5,
               [](u8 i){write_field(cfg.accel_boost,i*5);},
               [](u8 i){return std::to_string(i*5)+"%";},
               std::to_string(cfg.accel_boost)+"%");

        list->addItem(new tsl::elm::CategoryHeader("БОКОВОЕ ДВИЖЕНИЕ"));
        auto *side=new tsl::elm::ToggleListItem("Боковое управление",cfg.lateral_on!=0);
        side->setStateChangedListener([](bool v){cfg.lateral_on=v;save_cfg();});
        list->addItem(side);
        auto *axis=new tsl::elm::ListItem("Ось бокового",
            cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
        axis->setClickListener([axis](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.lateral_axis=(cfg.lateral_axis+1)%3;
            axis->setValue(cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
            save_cfg();return true;
        });
        list->addItem(axis);
        auto *invert_side=new tsl::elm::ToggleListItem("Инверсия бокового",cfg.lateral_invert!=0);
        invert_side->setStateChangedListener([](bool v){
            cfg.lateral_invert=v;save_cfg();
        });
        list->addItem(invert_side);
        slider(list,"Скорость бокового","SA",cfg.lateral_gain/20000,
               [](u8 i){write_field(cfg.lateral_gain,i*20000);},
               [](u8 i){return std::to_string(i*20000)+"";},
               std::to_string(cfg.lateral_gain));
        slider(list,"Порог бокового","SD",cfg.lateral_deadzone_mg/20,
               [](u8 i){write_field(cfg.lateral_deadzone_mg,i*20);},
               [](u8 i){return std::to_string(i*20)+" мг";},
               std::to_string(cfg.lateral_deadzone_mg)+" мг");
        slider(list,"Сглаж. бокового","SS",cfg.lateral_smoothing_ms/10,
               [](u8 i){write_field(cfg.lateral_smoothing_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.lateral_smoothing_ms)+" мс");
        list->addItem(new tsl::elm::CategoryHeader("ZL+ZR+X: вкл/выкл"));
        list->addItem(new tsl::elm::CategoryHeader("Tesla: L + вниз + R3"));
        auto *defaults=new tsl::elm::ListItem("Сброс настроек","A");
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
                u8 progress,std::function<void(u8)> callback,
                std::function<std::string(u8)> number={},
                const std::string &initial="") {
        const u8 actual=progress>20?20:progress;
        auto *label=new tsl::elm::CategoryHeader(title+
                      (number?": "+(initial.empty()?number(actual):initial):""));
        list->addItem(label);
        auto *bar=new tsl::elm::StepTrackBar(icon,21);
        bar->setProgress(actual);
        bar->setValueChangedListener([label,title,callback,number](u8 step){
            if(number)label->setText(title+": "+number(step));
            callback(step);
        });
        list->addItem(bar);
    }
    virtual void update() override {
        if(++frames%60!=0)return;
        have_status=read_status();
        if(state)state->setValue(have_status?(status.active?"ВКЛ":"ВЫКЛ"):"Нет данных",!status.active);
        if(feedback)feedback->setValue(have_status?
            (status.fresh?source_string(status.source_used):"Нет движения"):"Нет связи");
        if(control)control->setValue(have_status?
            (status.control_mode==1?"СТИК":
             status.control_mode==2?"ВОЗВРАТ":
             status.control_mode==3?"ГИРО":"ПОКОЙ"):"Нет связи");
        if(calibration)calibration->setValue(have_status?
            calibration_string(status.calibration_state):"Нет связи");
        if(gyro_speed)gyro_speed->setValue(have_status?
            std::to_string(status.gyro_mrad)+" мрад/с":"Нет связи");
        if(stick_radius)stick_radius->setValue(have_status?
            std::to_string(status.virtual_radius):"Нет связи");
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
