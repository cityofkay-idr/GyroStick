#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <gyro_config.h>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <sys/stat.h>
#include <string>
#include <vector>
#include <array>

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
    if(gs_upgrade_v9_settings(&temp,static_cast<uint32_t>(bytes),&upgraded) ||
       gs_upgrade_v8_settings(&temp,static_cast<uint32_t>(bytes),&upgraded) ||
       gs_upgrade_v7_settings(&temp,static_cast<uint32_t>(bytes),&upgraded) ||
       gs_upgrade_v6_settings(&temp,static_cast<uint32_t>(bytes),&upgraded) ||
       gs_upgrade_v5_settings(&temp,static_cast<uint32_t>(bytes),&upgraded) ||
       gs_upgrade_v4_settings(&temp,static_cast<uint32_t>(bytes),&upgraded)){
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
// Four numbered, independent snapshots. Profiles contain the complete
// validated settings. Loading never changes the current enable state
// or accidentally re-requests sensor calibration.
std::string profile_name_path(unsigned slot) {
    return "sdmc:/config/gyrostick/profile"+
           std::to_string(slot)+".name";
}
std::string read_profile_name(unsigned slot) {
    if(slot<1||slot>4)return "Профиль";
    const std::string path=profile_name_path(slot);
    FILE *f=fopen(path.c_str(),"rb");
    if(!f)return "Профиль "+std::to_string(slot);
    char buf[65]{};
    const size_t bytes=fread(buf,1,64,f);
    fclose(f);
    if(!bytes || bytes>48)return "Профиль "+std::to_string(slot);
    for(size_t i=0;i<bytes;i++)
        if(buf[i]==0||buf[i]=='\n'||buf[i]=='\r')
            return "Профиль "+std::to_string(slot);
    return std::string(buf,bytes);
}
bool write_profile_name(unsigned slot,const std::string &name) {
    if(slot<1||slot>4 || name.empty() || name.size()>48)return false;
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    const std::string path=profile_name_path(slot);
    const std::string tmp=path+".tmp";
    FILE *f=fopen(tmp.c_str(),"wb");
    if(!f)return false;
    bool ok=fwrite(name.data(),1,name.size(),f)==name.size();
    ok=fclose(f)==0&&ok;
    if(!ok){remove(tmp.c_str());return false;}
    remove(path.c_str());
    if(rename(tmp.c_str(),path.c_str())!=0){remove(tmp.c_str());return false;}
    return true;
}
std::string profile_path(unsigned slot) {
    return "sdmc:/config/gyrostick/profile"+
           std::to_string(slot)+".bin";
}
bool write_profile(unsigned slot) {
    if(slot<1 || slot>4)return false;
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    GyroStickSettings stored=cfg;
    gs_seal_settings(&stored);
    const std::string path=profile_path(slot);
    const std::string temp=path+".tmp";
    FILE *f=fopen(temp.c_str(),"wb");
    if(!f)return false;
    bool ok=fwrite(&stored,1,sizeof(stored),f)==sizeof(stored);
    ok=fclose(f)==0 && ok;
    if(!ok){remove(temp.c_str());return false;}
    remove(path.c_str());
    if(rename(temp.c_str(),path.c_str())!=0){
        remove(temp.c_str());return false;
    }
    return true;
}
bool read_profile(unsigned slot) {
    if(slot<1 || slot>4)return false;
    const std::string path=profile_path(slot);
    FILE *f=fopen(path.c_str(),"rb");
    if(!f)return false;
    GyroStickSettings value{};
    const size_t bytes=fread(&value,1,sizeof(value),f);
    fclose(f);
    if(!(bytes==sizeof(value)&&gs_validate_settings(&value))) {
        GyroStickSettings migrated{};
        if(!(gs_upgrade_v9_settings(&value,static_cast<uint32_t>(bytes),&migrated) ||
             gs_upgrade_v8_settings(&value,static_cast<uint32_t>(bytes),&migrated) ||
             gs_upgrade_v7_settings(&value,static_cast<uint32_t>(bytes),&migrated) ||
             gs_upgrade_v6_settings(&value,static_cast<uint32_t>(bytes),&migrated) ||
             gs_upgrade_v5_settings(&value,static_cast<uint32_t>(bytes),&migrated) ||
             gs_upgrade_v4_settings(&value,static_cast<uint32_t>(bytes),&migrated)))
            return false;
        value=migrated;
    }
    const GyroStickSettings previous=cfg;
    value.active=cfg.active;
    value.generation=cfg.generation; // save_cfg increments for HID reload
    value.calibrate_nonce=cfg.calibrate_nonce;
    cfg=value;
    if(!save_cfg()){cfg=previous;return false;}
    return true;
}
std::string cursor_button_string(unsigned v) {
    static const char *names[]={"ZL","ZR","L","R","X","Y"};
    return v<6?names[v]:"ZL";
}
std::string cross_string(unsigned n) {
    const int val=(int)n-100;
    return (val>0?"+":"")+std::to_string(val)+"%";
}
std::string gesture_string(unsigned mode) {
    return mode==0?"Ускорение":"Импульс";
}
std::string orientation_string(unsigned v){
    return v==1?"Адаптивный":v==2?"По гравитации":"Обычный";
}
std::string calibration_string(unsigned v){
    return v==1?"Не двигайте":v==2?"Готово":"Нет";
}
void write_field(uint32_t &field,uint32_t v){field=v;save_cfg();}
}


class GyroPlot : public tsl::elm::Element {
public:
    virtual void draw(tsl::gfx::Renderer *r) override {
        // No per-frame SD writes. The MITM worker publishes a short trace
        // at <=4 Hz only when diagnostics are explicitly enabled.
        const int cx=this->getX()+this->getWidth()/2;
        const int cy=this->getY()+223;
        const int radius=126;
        const auto color=[](u16 c){return tsl::gfx::Renderer::a(c);};
        r->drawRect(cx-radius-8,cy-radius-8,2*radius+16,2*radius+16,color(0x3110));
        r->drawCircle(cx,cy,radius,false,color(0xFEEE));
        // Current threshold is shown only while waiting; a recorded trace
        // may contain different modes and must not be relabelled as live.
        const bool cursor_mode=have_status && status.cursor_held;
        const int ad=(int)(cursor_mode?cfg.cursor_anti_deadzone:
                                      cfg.anti_deadzone)+
                     (int)cfg.anti_deadzone_buffer;
        const int dead_r=(int)(radius*(float)std::min(ad,32600)/32767.0f);
        if(dead_r>0 && (!have_status || status.trace_count==0)) {
            if(cfg.deadzone_shape==1) {
                // Independent per-axis threshold: represent the square.
                r->drawRect(cx-dead_r,cy-dead_r,2*dead_r,1,color(0xF55F));
                r->drawRect(cx-dead_r,cy+dead_r,2*dead_r,1,color(0xF55F));
                r->drawRect(cx-dead_r,cy-dead_r,1,2*dead_r,color(0xF55F));
                r->drawRect(cx+dead_r,cy-dead_r,1,2*dead_r,color(0xF55F));
            } else r->drawCircle(cx,cy,(u16)dead_r,false,color(0xF55F));
        }
        r->drawRect(cx-radius,cy,2*radius,1,color(0xB888));
        r->drawRect(cx,cy-radius,1,2*radius,color(0xB888));
        if(have_status && status.trace_count>0) {
            const unsigned count=std::min(status.trace_count,GS_DIAG_POINTS);
            int prevx=cx,prevy=cy,peakx=0,peaky=0;
            for(unsigned i=0;i<count;i++) {
                const auto &p=status.trace[i];
                const int ox=cx+(int)((float)p.output_x*radius/32767.0f);
                const int oy=cy-(int)((float)p.output_y*radius/32767.0f);
                peakx=std::max(peakx,abs((int)p.output_x));
                peaky=std::max(peaky,abs((int)p.output_y));
                if(i) {
                    const int dx=ox-prevx,dy=oy-prevy;
                    const int steps=std::max(1,std::max(abs(dx),abs(dy))/4);
                    for(int j=0;j<steps;j++)
                        r->drawRect(prevx+dx*j/steps,prevy+dy*j/steps,2,2,color(0xA5F9));
                }
                r->drawCircle(ox,oy,i==0||i+1==count?4:2,true,color(i==0?0xFFB5:i+1==count?0xFFFF:0xA5F9));
                prevx=ox;prevy=oy;
            }
            const std::string value="Макс. X "+std::to_string(peakx)+"  Y "+std::to_string(peaky);
            r->drawString(value.c_str(),false,this->getX()+18,this->getY()+385,16,color(0xFFFF));
            const std::string peak="Пик: "+std::to_string(status.trace_peak_radius)+" / 32767";
            r->drawString(peak.c_str(),false,this->getX()+18,this->getY()+407,17,color(0xFFFF));
            const char *mode=status.trace_mode==1?"Стик":status.trace_mode==3?"Гиро + кнопка":"Гиро";
            const std::string info=std::string(mode)+(count==GS_DIAG_POINTS?" | Запись сохранена":" | Запись...");
            r->drawString(info.c_str(),false,this->getX()+18,this->getY()+429,16,color(0xFFFF));
        } else {
            r->drawString("Включите тест, закройте меню",false,
                          this->getX()+18,this->getY()+385,16,color(0xFFFF));
            r->drawString("Через 3 с начните движение",false,
                          this->getX()+18,this->getY()+410,16,color(0xFFFF));
        }
        r->drawString(cursor_mode?"Кнопка: режим активен":"Кнопка: режим не активен",false,
                      this->getX()+18,this->getY()+452,15,color(0xFFFF));
        r->drawString("B: вернуться в настройки",false,
                      this->getX()+18,this->getY()+475,16,color(0xFFFF));
    }
    virtual void layout(u16 x,u16 y,u16 w,u16 h) override {
        this->setBoundaries(x,y,w,h);
    }
    virtual tsl::elm::Element *requestFocus(
        tsl::elm::Element *,tsl::FocusDirection) override {
        return nullptr;
    }
};

class GyroDiagGui : public tsl::Gui {
    unsigned frame=0;
public:
    virtual tsl::elm::Element *createUI() override {
        read_cfg();
        have_status=read_status();
        auto *base=new tsl::elm::OverlayFrame("GyroStick","Диагностика стика");
        base->setContent(new GyroPlot());
        return base;
    }
    virtual void update() override {
        if(++frame%15==0)have_status=read_status();
    }
};

class ProfileRenameGui : public tsl::Gui {
    unsigned slot;
    std::string value;
    size_t letter=0;
    unsigned group=0;
    tsl::elm::ListItem *label=nullptr;
    tsl::elm::ListItem *choice=nullptr;
    tsl::elm::ListItem *groups=nullptr;
    tsl::elm::ListItem *message=nullptr;
    // Limited but genuine on-device Cyrillic/Latin character entry.
    static const std::vector<std::string> &alphabet() {
        static const std::vector<std::string> chars=[]{
            std::vector<std::string> out;
            for(char c='A';c<='Z';c++)out.emplace_back(1,c);
            for(char c='a';c<='z';c++)out.emplace_back(1,c);
            for(char c='0';c<='9';c++)out.emplace_back(1,c);
            out.push_back(" ");out.push_back("-");out.push_back("_");
            const char *ru[]={"А","Б","В","Г","Д","Е","Ё","Ж","З","И","Й",
                "К","Л","М","Н","О","П","Р","С","Т","У","Ф","Х","Ц",
                "Ч","Ш","Щ","Ъ","Ы","Ь","Э","Ю","Я","а","б","в","г",
                "д","е","ё","ж","з","и","й","к","л","м","н","о",
                "п","р","с","т","у","ф","х","ц","ч","ш","щ","ъ",
                "ы","ь","э","ю","я"};
            for(const auto *c:ru)out.emplace_back(c);
            return out;
        }();
        return chars;
    }
public:
    explicit ProfileRenameGui(unsigned n):slot(n) {}
    virtual tsl::elm::Element *createUI() override {
        auto *frame=new tsl::elm::OverlayFrame("GyroStick","Название профиля");
        auto *list=new tsl::elm::List();
        list->addItem(new tsl::elm::CategoryHeader(
            "Имя до 24 букв / 48 байт"));
        label=new tsl::elm::ListItem("Название","");
        list->addItem(label);
        static const char *groupnames[]={"A-Z","a-z","0-9","Пробел/знаки",
                                   "А-Я","а-я"};
        static const size_t starts[]={0,26,52,62,65,98};
        static const size_t ends[]={26,52,62,65,98,131};
        groups=new tsl::elm::ListItem("Алфавит (A)",groupnames[group]);
        groups->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            group=(group+1)%6;
            letter=starts[group];
            groups->setValue(groupnames[group]);
            choice->setValue(alphabet()[letter]);
            return true;
        });
        list->addItem(groups);
        choice=new tsl::elm::ListItem("Выбрать символ (A)",alphabet()[letter]);
        choice->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            letter=letter+1<ends[group]?letter+1:starts[group];
            choice->setValue(alphabet()[letter]);
            return true;
        });
        list->addItem(choice);
        auto *add=new tsl::elm::ListItem("Добавить символ","A");
        add->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            const auto &c=alphabet()[letter];
            if(value.size()+c.size()<=48 && value.size()<48) {
                value+=c;
                label->setValue(value);
            }
            return true;
        });
        list->addItem(add);
        auto *del=new tsl::elm::ListItem("Удалить последнюю букву","A");
        del->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            if(!value.empty()){
                size_t i=value.size()-1;
                while(i>0 && (((unsigned char)value[i]&0xC0)==0x80))--i;
                value.erase(i);
                label->setValue(value);
            }
            return true;
        });
        list->addItem(del);
        message=new tsl::elm::ListItem("Результат","");
        list->addItem(message);
        auto *save=new tsl::elm::ListItem("Сохранить имя","A");
        save->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            if(write_profile_name(slot,value)) {
                tsl::goBack(); // name persists; reopen menu to refresh labels
            } else message->setValue("Имя пустое или ошибка SD");
            return true;
        });
        list->addItem(save);
        list->addItem(new tsl::elm::CategoryHeader(
            "B: назад, имя без изменений"));
        frame->setContent(list);
        return frame;
    }
};

class GyroGui : public tsl::Gui {
public:
    tsl::elm::ListItem *state=nullptr;
    tsl::elm::ListItem *feedback=nullptr;
    tsl::elm::ListItem *control=nullptr;
    tsl::elm::ListItem *calibration=nullptr;
    tsl::elm::ListItem *gyro_speed=nullptr;
    tsl::elm::ListItem *stick_radius=nullptr;
    std::array<std::array<tsl::elm::ListItem*,3>,4> profile_rows{};
    std::array<std::string,4> profile_names{};
    unsigned frames=0;
    bool rebuild_pending=false,first_create=true;
    virtual tsl::elm::Element *createUI() override {
        if(first_create) {
            read_cfg();
            have_status=read_status();
            if(have_status) cfg.active=status.active;
            first_create=false;
        }
        auto *frame=new tsl::elm::OverlayFrame("GyroStick", "Точная наводка v0.10 (черновик)");
        auto *list=new tsl::elm::List();
        auto *enabled=new tsl::elm::ToggleListItem("GyroStick",have_status?
            status.active!=0:cfg.active!=0);
        enabled->setStateChangedListener([](bool v){
            cfg.active=v?1:0;
            save_cfg();
        });
        list->addItem(enabled);
        const auto target_name=[](u32 v)->const char * {
            return v==GS_TARGET_MOUSE?"Мышь":v==GS_STICK_LEFT?"Левый (LS)":"Правый (RS)";
        };
        auto *target=new tsl::elm::ListItem("Режим управления",target_name(cfg.target_stick));
        target->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            const GyroStickSettings previous=cfg;
            if(read_status()) cfg.active=status.active;
            cfg.target_stick=(cfg.target_stick+1)%3;
            if(!save_cfg()){cfg=previous;return true;}
            rebuild_pending=true; // refresh in place after the input callback returns
            return true;
        });
        list->addItem(target);
        if(cfg.target_stick==GS_TARGET_MOUSE) {
            static const char *mouse_keys[]={"L","R","ZL","ZR"};
            auto *key=new tsl::elm::ListItem("Правая кнопка мыши",mouse_keys[cfg.mouse_button]);
            key->setClickListener([key](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                const auto prev=cfg;
                if(read_status())cfg.active=status.active;
                cfg.mouse_button=(cfg.mouse_button+1)%4;
                if(!save_cfg()){cfg=prev;return true;}
                key->setValue(mouse_keys[cfg.mouse_button]);return true;
            });
            list->addItem(key);
            auto *toggle=new tsl::elm::ListItem("Действие ПКМ",cfg.mouse_toggle?"Переключатель":"Удержание");
            toggle->setClickListener([toggle](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                const auto prev=cfg;
                if(read_status())cfg.active=status.active;
                cfg.mouse_toggle=!cfg.mouse_toggle;
                if(!save_cfg()){cfg=prev;return true;}
                toggle->setValue(cfg.mouse_toggle?"Переключатель":"Удержание");return true;
            });
            list->addItem(toggle);
            slider(list,"Чувствительность мыши","MS",(cfg.mouse_gain_pct-25)/25,
                [](u8 i){write_field(cfg.mouse_gain_pct,25+i*25);},
                [](u8 i){return std::to_string(25+i*25)+"%";},
                std::to_string(cfg.mouse_gain_pct)+"%",16);
            list->addItem(new tsl::elm::CategoryHeader("ПКМ заменяет выбранную кнопку"));
        }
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


        auto *source=new tsl::elm::ListItem("Источник",source_string(cfg.source));
        source->setClickListener([source](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.source=(cfg.source+1)%3;
            source->setValue(source_string(cfg.source));
            save_cfg();return true;
        });
        list->addItem(source);

        auto *orient=new tsl::elm::ListItem("Ориентация приставки",orientation_string(cfg.orientation_mode));
        orient->setClickListener([orient](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.orientation_mode=(cfg.orientation_mode+1)%3;
            orient->setValue(orientation_string(cfg.orientation_mode));
            save_cfg();return true;
        });
        list->addItem(orient);
        auto *calibrate=new tsl::elm::ListItem("Калибровать смещение гироскопа","A");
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

        auto *invertx=new tsl::elm::ToggleListItem("Инверсия X",cfg.invert_x==0);
        invertx->setStateChangedListener([](bool v){cfg.invert_x=v?0u:1u;save_cfg();});
        list->addItem(invertx);
        auto *inverty=new tsl::elm::ToggleListItem("Инверсия Y",cfg.invert_y!=0);
        inverty->setStateChangedListener([](bool v){cfg.invert_y=v;save_cfg();});
        list->addItem(inverty);

        slider(list,"Поворот по горизонтали","GX",(cfg.sense_x-1000)/49950,
               [](u8 i){write_field(cfg.sense_x,1000+i*49950);},
               [](u8 i){return std::to_string(1000+i*49950)+"";},
               std::to_string(cfg.sense_x));
        slider(list,"Поворот по вертикали","GY",(cfg.sense_y-1000)/49950,
               [](u8 i){write_field(cfg.sense_y,1000+i*49950);},
               [](u8 i){return std::to_string(1000+i*49950)+"";},
               std::to_string(cfg.sense_y));
        slider(list,"Усиление быстрого поворота","FT",cfg.gyro_speed_curve_pct/15,
               [](u8 i){write_field(cfg.gyro_speed_curve_pct,i*15);},
               [](u8 i){return std::to_string(i*15)+"%";},
               std::to_string(cfg.gyro_speed_curve_pct)+"%");
        slider(list,"Шум гироскопа","DZ",gyro_deadzone_index(cfg.deadzone_mrad),
               [](u8 i){write_field(cfg.deadzone_mrad,gyro_deadzone_steps[i]);},
               [](u8 i){return std::to_string(gyro_deadzone_steps[i])+" мрад/с";},
               std::to_string(cfg.deadzone_mrad)+" мрад/с");
        list->addItem(new tsl::elm::CategoryHeader(
            "ПОРОГ ИГРЫ (анти-мёртвая зона)"));
        slider(list,"Порог игры: грубо","AD",cfg.anti_deadzone/1600,
               [](u8 i){write_field(cfg.anti_deadzone,
                   (uint32_t)std::min(32000u,(uint32_t)i*1600u+
                                            cfg.anti_deadzone%1600u));},
               [](u8 i){return std::to_string(i*1600);},
               std::to_string(cfg.anti_deadzone/1600*1600));
        slider(list,"Порог игры: точно","AF",(cfg.anti_deadzone%1600)/80,
               [](u8 i){write_field(cfg.anti_deadzone,
                   (uint32_t)std::min(32000u,
                       cfg.anti_deadzone/1600u*1600u+(uint32_t)i*80u));},
               [](u8 i){return std::to_string(i*80);},
               std::to_string(cfg.anti_deadzone%1600));
        auto *fine_ad=new tsl::elm::ListItem("Порог игры ±10 (A+/Y−)",
            std::to_string(cfg.anti_deadzone));
        fine_ad->setClickListener([fine_ad](u64 keys){
            if(!(keys&(HidNpadButton_A|HidNpadButton_Y)))return false;
            const int step=(keys&HidNpadButton_A)?10:-10;
            const int desired=std::max(0,std::min(32000,
                (int)cfg.anti_deadzone+step));
            write_field(cfg.anti_deadzone,(uint32_t)desired);
            fine_ad->setValue(std::to_string(cfg.anti_deadzone));
            return true;
        });
        list->addItem(fine_ad);
        slider(list,"Запас над порогом","AB",cfg.anti_deadzone_buffer/200,
               [](u8 i){write_field(cfg.anti_deadzone_buffer,i*200);},
               [](u8 i){return std::to_string(i*200);},
               std::to_string(cfg.anti_deadzone_buffer));
        auto *shape=new tsl::elm::ListItem("Форма мёртвой зоны",
                    cfg.deadzone_shape?"По осям":"Круг");
        shape->setClickListener([shape](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.deadzone_shape=!cfg.deadzone_shape;
            shape->setValue(cfg.deadzone_shape?"По осям":"Круг");
            save_cfg();return true;
        });
        list->addItem(shape);
        slider(list,"Сглаживание гироскопа","SM",cfg.smoothing_ms/10,
               [](u8 i){write_field(cfg.smoothing_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.smoothing_ms)+" мс");
        slider(list,"Задержка сигнала","DL",cfg.delay_ms/5,
               [](u8 i){write_field(cfg.delay_ms,i*5);},
               [](u8 i){return std::to_string(i*5)+" мс";},
               std::to_string(cfg.delay_ms)+" мс");
        slider(list,"Порог физического стика","ST",(cfg.stick_gate-300)/500,
               [](u8 i){write_field(cfg.stick_gate,300+i*500);},
               [](u8 i){return std::to_string(300+i*500)+"";},
               std::to_string(cfg.stick_gate));
        slider(list,"Чувствительность стика","SP",(cfg.stick_gain_pct-50)/10,
               [](u8 i){write_field(cfg.stick_gain_pct,50+i*10);},
               [](u8 i){return std::to_string(50+i*10)+"%";},
               std::to_string(cfg.stick_gain_pct)+"%");
        slider(list,"Пауза после стика","RW",cfg.stick_release_ms/10,
               [](u8 i){write_field(cfg.stick_release_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.stick_release_ms)+" мс");
        slider(list,"Усиление резкого взмаха","AC",cfg.accel_boost/5,
               [](u8 i){write_field(cfg.accel_boost,i*5);},
               [](u8 i){return std::to_string(i*5)+"%";},
               std::to_string(cfg.accel_boost)+"%");

        list->addItem(new tsl::elm::CategoryHeader("КОМПЕНСАЦИЯ ОСЕЙ"));
        auto *cross=new tsl::elm::ToggleListItem(
            "Убирать перекрёстный увод",cfg.cross_enabled!=0);
        cross->setStateChangedListener([](bool v){
            cfg.cross_enabled=v;save_cfg();
        });
        list->addItem(cross);
        slider(list,"Увод X → Y","CX",(cfg.cross_x_to_y-50)/5,
               [](u8 i){write_field(cfg.cross_x_to_y,50+i*5);},
               [](u8 i){return cross_string(50+i*5);},
               cross_string(cfg.cross_x_to_y));
        slider(list,"Увод Y → X","CY",(cfg.cross_y_to_x-50)/5,
               [](u8 i){write_field(cfg.cross_y_to_x,50+i*5);},
               [](u8 i){return cross_string(50+i*5);},
               cross_string(cfg.cross_y_to_x));
        list->addItem(new tsl::elm::CategoryHeader(
            "0% = без коррекции; проверьте по следу"));

        list->addItem(new tsl::elm::CategoryHeader("РЕЖИМ КУРСОРА ПО КНОПКЕ"));
        auto *cursor=new tsl::elm::ToggleListItem(
            "Другие настройки по кнопке",cfg.cursor_enabled!=0);
        cursor->setStateChangedListener([](bool v){cfg.cursor_enabled=v;save_cfg();});
        list->addItem(cursor);
        auto *cursor_key=new tsl::elm::ListItem(
            "Удерживаемая кнопка",cursor_button_string(cfg.cursor_button));
        cursor_key->setClickListener([cursor_key](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.cursor_button=(cfg.cursor_button+1)%6;
            cursor_key->setValue(cursor_button_string(cfg.cursor_button));
            save_cfg();return true;
        });
        list->addItem(cursor_key);
        slider(list,"Курсор: скорость X","PX",
               (cfg.cursor_gain_x_pct-10)/10,
               [](u8 i){write_field(cfg.cursor_gain_x_pct,10+i*10);},
               [](u8 i){return std::to_string(gs_cursor_sensitivity(cfg.sense_x,10+i*10));},
               std::to_string(gs_cursor_sensitivity(cfg.sense_x,cfg.cursor_gain_x_pct)),40);
        slider(list,"Курсор: скорость Y","PY",
               (cfg.cursor_gain_y_pct-10)/10,
               [](u8 i){write_field(cfg.cursor_gain_y_pct,10+i*10);},
               [](u8 i){return std::to_string(gs_cursor_sensitivity(cfg.sense_y,10+i*10));},
               std::to_string(gs_cursor_sensitivity(cfg.sense_y,cfg.cursor_gain_y_pct)),40);
        slider(list,"Курсор: быстрый поворот","PF",
               cfg.cursor_fast_pct/15,
               [](u8 i){write_field(cfg.cursor_fast_pct,i*15);},
               [](u8 i){return std::to_string(i*15)+"%";},
               std::to_string(cfg.cursor_fast_pct)+"%");
        slider(list,"Курсор: порог грубо","PA",
               cfg.cursor_anti_deadzone/1600,
               [](u8 i){write_field(cfg.cursor_anti_deadzone,
                   (uint32_t)std::min(32000u,(uint32_t)i*1600u+
                                              cfg.cursor_anti_deadzone%1600u));},
               [](u8 i){return std::to_string(i*1600);},
               std::to_string(cfg.cursor_anti_deadzone/1600*1600));
        slider(list,"Курсор: порог точно","PB",
               (cfg.cursor_anti_deadzone%1600)/80,
               [](u8 i){write_field(cfg.cursor_anti_deadzone,
                   (uint32_t)std::min(32000u,
                       cfg.cursor_anti_deadzone/1600u*1600u+(uint32_t)i*80u));},
               [](u8 i){return std::to_string(i*80);},
               std::to_string(cfg.cursor_anti_deadzone%1600));
        auto *fine_cursor=new tsl::elm::ListItem("Курсор: порог ±10 (A+/Y−)",
            std::to_string(cfg.cursor_anti_deadzone));
        fine_cursor->setClickListener([fine_cursor](u64 keys){
            if(!(keys&(HidNpadButton_A|HidNpadButton_Y)))return false;
            const int step=(keys&HidNpadButton_A)?10:-10;
            const int desired=std::max(0,std::min(32000,
                (int)cfg.cursor_anti_deadzone+step));
            write_field(cfg.cursor_anti_deadzone,(uint32_t)desired);
            fine_cursor->setValue(std::to_string(cfg.cursor_anti_deadzone));
            return true;
        });
        list->addItem(fine_cursor);
        list->addItem(new tsl::elm::CategoryHeader(
            "Обычные настройки не меняются"));

        list->addItem(new tsl::elm::CategoryHeader("ПЕРЕМЕЩЕНИЕ ПРИСТАВКИ — X/Y"));
        auto *side=new tsl::elm::ToggleListItem("Перемещение влево/вправо",cfg.lateral_on!=0);
        side->setStateChangedListener([](bool v){cfg.lateral_on=v;save_cfg();});
        list->addItem(side);
        auto *axis=new tsl::elm::ListItem("Ось датчика X",
            cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
        axis->setClickListener([axis](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.lateral_axis=(cfg.lateral_axis+1)%3;
            axis->setValue(cfg.lateral_axis==0?"X":cfg.lateral_axis==1?"Y":"Z");
            save_cfg();return true;
        });
        list->addItem(axis);
        auto *invert_side=new tsl::elm::ToggleListItem("Инверсия перемещения X",cfg.lateral_invert!=0);
        invert_side->setStateChangedListener([](bool v){
            cfg.lateral_invert=v;save_cfg();
        });
        list->addItem(invert_side);
        slider(list,"Чувствительность перемещения X","SA",cfg.lateral_gain/20000,
               [](u8 i){write_field(cfg.lateral_gain,i*20000);},
               [](u8 i){return std::to_string(i*20000)+"";},
               std::to_string(cfg.lateral_gain));
        slider(list,"Мёртвая зона перемещения X","SD",cfg.lateral_deadzone_mg/20,
               [](u8 i){write_field(cfg.lateral_deadzone_mg,i*20);},
               [](u8 i){return std::to_string(i*20)+" мг";},
               std::to_string(cfg.lateral_deadzone_mg)+" мг");
        slider(list,"Сглаживание перемещения X","SS",cfg.lateral_smoothing_ms/10,
               [](u8 i){write_field(cfg.lateral_smoothing_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.lateral_smoothing_ms)+" мс");

        list->addItem(new tsl::elm::CategoryHeader("ВПЕРЁД/НАЗАД — ОСЬ Y"));
        auto *forward=new tsl::elm::ToggleListItem("Перемещение вперёд/назад",
                                                   cfg.lateral_y_on!=0);
        forward->setStateChangedListener([](bool v){cfg.lateral_y_on=v;save_cfg();});
        list->addItem(forward);
        auto *axisy=new tsl::elm::ListItem("Ось датчика Y",
            cfg.lateral_axis_y==0?"X":cfg.lateral_axis_y==1?"Y":"Z");
        axisy->setClickListener([axisy](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.lateral_axis_y=(cfg.lateral_axis_y+1)%3;
            axisy->setValue(cfg.lateral_axis_y==0?"X":
                            cfg.lateral_axis_y==1?"Y":"Z");
            save_cfg();return true;
        });
        list->addItem(axisy);
        auto *invertymove=new tsl::elm::ToggleListItem("Инверсия перемещения Y",
                                                       cfg.lateral_invert_y!=0);
        invertymove->setStateChangedListener([](bool v){
            cfg.lateral_invert_y=v;save_cfg();
        });
        list->addItem(invertymove);
        slider(list,"Чувствительность перемещения Y","SY",
               cfg.lateral_gain_y/20000,
               [](u8 i){write_field(cfg.lateral_gain_y,i*20000);},
               [](u8 i){return std::to_string(i*20000);},
               std::to_string(cfg.lateral_gain_y));
        slider(list,"Мёртвая зона перемещения Y","DY",
               cfg.lateral_deadzone_y_mg/20,
               [](u8 i){write_field(cfg.lateral_deadzone_y_mg,i*20);},
               [](u8 i){return std::to_string(i*20)+" мг";},
               std::to_string(cfg.lateral_deadzone_y_mg)+" мг");
        slider(list,"Сглаживание перемещения Y","FY",
               cfg.lateral_smoothing_y_ms/10,
               [](u8 i){write_field(cfg.lateral_smoothing_y_ms,i*10);},
               [](u8 i){return std::to_string(i*10)+" мс";},
               std::to_string(cfg.lateral_smoothing_y_ms)+" мс");

        list->addItem(new tsl::elm::CategoryHeader("ДВИЖЕНИЕ: ЭКСПЕРИМЕНТ"));
        auto *gesture=new tsl::elm::ListItem("Тип реакции",gesture_string(cfg.lateral_mode));
        gesture->setClickListener([gesture](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            cfg.lateral_mode=cfg.lateral_mode?0:1;
            gesture->setValue(gesture_string(cfg.lateral_mode));
            save_cfg();return true;
        });
        list->addItem(gesture);
        list->addItem(new tsl::elm::CategoryHeader(
            "Ускорение: отклик сразу, без шлейфа"));
        list->addItem(new tsl::elm::CategoryHeader(
            "Импульс: затухающее краткое движение"));
        list->addItem(new tsl::elm::CategoryHeader(
            "Датчик НЕ измеряет расстояние!"));

        list->addItem(new tsl::elm::CategoryHeader("ДИАГНОСТИКА СТИКА"));
        auto *diagnostics=new tsl::elm::ToggleListItem(
            "Запись теста (5 с)",cfg.diagnostics_on!=0);
        diagnostics->setStateChangedListener([](bool on){
            cfg.diagnostics_on=on;save_cfg();
        });
        list->addItem(diagnostics);
        auto *diag_page=new tsl::elm::ListItem("Показать результат теста","A");
        diag_page->setClickListener([](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            tsl::changeTo<GyroDiagGui>();
            return true;
        });
        list->addItem(diag_page);
        list->addItem(new tsl::elm::CategoryHeader(
            "Новый тест: выключить и включить запись"));

        list->addItem(new tsl::elm::CategoryHeader("ПРОФИЛИ 1 — 4"));
        for(unsigned profile=1;profile<=4;profile++) {
            const std::string index=std::to_string(profile);
            const std::string display=read_profile_name(profile);
            profile_names[profile-1]=display;
            auto *load=new tsl::elm::ListItem(display+": загрузить","A");
            load->setClickListener([this,load,profile](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                if(read_profile(profile))rebuild_pending=true;
                else load->setValue("Нет файла/ошибка");
                return true;
            });
            list->addItem(load);
            auto *save=new tsl::elm::ListItem(display+": сохранить","A");
            save->setClickListener([save,profile](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                save->setValue(write_profile(profile)?"Сохранено":"Ошибка");
                return true;
            });
            list->addItem(save);
            auto *rename=new tsl::elm::ListItem(display+": переименовать","A");
            rename->setClickListener([profile](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                tsl::changeTo<ProfileRenameGui>(profile);
                return true;
            });
            list->addItem(rename);
            profile_rows[profile-1]={load,save,rename};
        }

        list->addItem(new tsl::elm::CategoryHeader("ZL+ZR+X: вкл/выкл"));
        list->addItem(new tsl::elm::CategoryHeader("Tesla: L + вниз + R3"));
        auto *defaults=new tsl::elm::ListItem("Сброс: Astroneer","A");
        defaults->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            const auto previous=cfg;
            const uint32_t next=cfg.generation+1;
            cfg=gs_default_settings();
            cfg.generation=next;
            if(save_cfg())rebuild_pending=true;
            else cfg=previous;
            return true;
        });
        list->addItem(defaults);
        frame->setContent(list);
        return frame;
    }
    void slider(tsl::elm::List *list,const std::string &title,const char icon[3],
                u8 progress,std::function<void(u8)> callback,
                std::function<std::string(u8)> number={},
                const std::string &initial="",u8 steps=21) {
        const u8 actual=progress>=steps?steps-1:progress;
        auto *label=new tsl::elm::CategoryHeader(title+
                      (number?": "+(initial.empty()?number(actual):initial):""));
        list->addItem(label);
        auto *bar=new tsl::elm::StepTrackBar(icon,steps);
        bar->setProgress(actual);
        bar->setValueChangedListener([label,title,callback,number](u8 step){
            if(number)label->setText(title+": "+number(step));
            callback(step);
        });
        list->addItem(bar);
    }
    virtual void update() override {
        if(rebuild_pending) {
            rebuild_pending=false;
            rebuildUI(); // same Gui, no extra back-stack entry or stale focus
            return;
        }
        if(++frames%60!=0)return;
        for(unsigned i=0;i<4;i++) {
            const std::string name=read_profile_name(i+1);
            if(name!=profile_names[i]) {
                profile_names[i]=name;
                if(profile_rows[i][0])profile_rows[i][0]->setText(name+": загрузить");
                if(profile_rows[i][1])profile_rows[i][1]->setText(name+": сохранить");
                if(profile_rows[i][2])profile_rows[i][2]->setText(name+": переименовать");
            }
        }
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
