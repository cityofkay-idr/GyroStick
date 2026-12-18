#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <gyro_config.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <sys/stat.h>
#include <string>
#include <vector>
#include <array>
#include <chrono>
#include <functional>
#include "profile_keyboard.hpp"

namespace {
std::string fit_text(tsl::gfx::Renderer *r,const std::string &s,float size,int width) {
    if(s.empty()||width<=0)return "";
    const auto measured=r->drawString(s.c_str(),false,0,0,size,tsl::style::color::ColorTransparent);
    if(measured.first<=static_cast<unsigned>(width))return s;
    const auto dots=r->drawString("…",false,0,0,size,tsl::style::color::ColorTransparent);
    return r->limitStringLength(s,false,size,std::max(1,width-int(dots.first)));
}
GyroStickSettings cfg=gs_default_settings();
GyroStickStatus status{};
bool have_status=false;
u64 capture_request_ms=0;
std::atomic<bool> capture_hud{false};
u64 capture_now(){return armTicksToNs(armGetSystemTick())/1000000ULL;}
bool read_capture_result(GsCaptureResult &r){
    FILE *f=fopen(GS_CAPTURE_RESULT_PATH,"rb");if(!f)return false;
    const bool ok=fread(&r,1,sizeof(r),f)==sizeof(r) && fgetc(f)==EOF && !ferror(f);
    fclose(f);return ok && r.magic==GS_CAPTURE_MAGIC && r.request_ms==capture_request_ms;
}
bool start_capture(){
    if(cfg.target_stick==GS_TARGET_MOUSE)return false;
    const u64 now=capture_now();
    if(capture_request_ms && now-capture_request_ms<GS_CAPTURE_WAIT_MS+GS_CAPTURE_LENGTH_MS+1000)return false;
    u64 epoch=0;timeGetCurrentTime(TimeType_UserSystemClock,&epoch);
    GsCaptureCommand cmd{now,epoch,GS_CAPTURE_MAGIC,0};
    mkdir("sdmc:/config",0777);mkdir("sdmc:/config/gyrostick",0777);
    FILE *f=fopen(GS_CAPTURE_COMMAND_PATH ".tmp","wb");if(!f)return false;
    bool ok=fwrite(&cmd,1,sizeof(cmd),f)==sizeof(cmd);ok=fclose(f)==0&&ok;
    if(ok){remove(GS_CAPTURE_COMMAND_PATH);ok=rename(GS_CAPTURE_COMMAND_PATH ".tmp",GS_CAPTURE_COMMAND_PATH)==0;}
    if(!ok){remove(GS_CAPTURE_COMMAND_PATH ".tmp");return false;}
    capture_request_ms=now;capture_hud.store(true);return true;
}
std::string capture_state_label(){
    if(!capture_request_ms)return "A";
    const u64 elapsed=capture_now()-capture_request_ms;
    if(elapsed<GS_CAPTURE_WAIT_MS)return "Старт через "+std::to_string((GS_CAPTURE_WAIT_MS-elapsed+999)/1000)+" с";
    if(elapsed<GS_CAPTURE_WAIT_MS+GS_CAPTURE_LENGTH_MS)return "REC "+std::to_string((GS_CAPTURE_WAIT_MS+GS_CAPTURE_LENGTH_MS-elapsed+999)/1000)+" с";
    GsCaptureResult r{};
    if(read_capture_result(r) && r.state>=3) {
        if(r.state==3)return r.dropped?"Сохранено / пропуски":"Сохранено";
        if(r.state==5)return "Запись прервана / сохранена";
        if(r.state==6)return "Нет записанных данных";
        return "Ошибка SD";
    }
    return elapsed<GS_CAPTURE_WAIT_MS+GS_CAPTURE_LENGTH_MS+3000?"Сохранение":"Нет ответа модуля";
}
std::atomic<bool> overlay_visible{false},test_page_active{false};
u64 diag_local_buttons=0;

bool read_valid_cfg(const char *path,GyroStickSettings &value,bool *replaceable=nullptr) {
    if(replaceable)*replaceable=false;
    FILE *f=fopen(path,"rb");
    if(!f) {
        if(replaceable)*replaceable=errno==ENOENT;
        return false;
    }
    GyroStickSettings temp{};
    const size_t bytes=fread(&temp,1,sizeof(temp),f);
    const bool exact=fgetc(f)==EOF;
    const bool read_ok=!ferror(f);
    const bool close_ok=fclose(f)==0;
    if(!read_ok || !close_ok)return false;
    if(replaceable)*replaceable=true;
    if(!exact || bytes!=sizeof(temp) || !gs_validate_settings(&temp))return false;
    value=temp;
    return true;
}
bool read_cfg() {
    const std::string backup=std::string(GS_CONFIG_PATH)+".bak";
    return read_valid_cfg(GS_CONFIG_PATH,cfg) || read_valid_cfg(backup.c_str(),cfg);
}
bool read_status() {
    FILE *f=fopen(GS_STATUS_PATH,"rb");
    if(!f)return false;
    GyroStickStatus tmp{};
    const bool good=fread(&tmp,1,sizeof(tmp),f)==sizeof(tmp) && fgetc(f)==EOF && !ferror(f);
    const bool closed=fclose(f)==0;
    if(good&&closed&&gs_validate_status(&tmp)){status=tmp;return true;}
    return false;
}
// Commit a completed temporary file. Never rotate an invalid primary over
// its recovery copy, and never delete an unreadable primary after I/O failure.
bool replace_validated_file(const std::string &path,const std::string &tmp,
                            bool primary_valid,bool replaceable) {
    const std::string backup=path+".bak";
    if(!replaceable){remove(tmp.c_str());return false;}
    if(primary_valid) {
        if(remove(backup.c_str())!=0 && errno!=ENOENT){remove(tmp.c_str());return false;}
        if(rename(path.c_str(),backup.c_str())!=0){remove(tmp.c_str());return false;}
    } else if(remove(path.c_str())!=0 && errno!=ENOENT){remove(tmp.c_str());return false;}
    if(rename(tmp.c_str(),path.c_str())!=0){remove(tmp.c_str());return false;}
    return true;
}
bool remove_if_present(const std::string &path) {
    return remove(path.c_str())==0 || errno==ENOENT;
}
bool save_cfg() {
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    cfg.generation++;
    gs_seal_settings(&cfg);
    if(!gs_validate_settings(&cfg))return false;
    const char *tmp="sdmc:/config/gyrostick/settings-v15.tmp";
    FILE *f=fopen(tmp,"wb");
    if(!f)return false;
    bool ok=fwrite(&cfg,1,sizeof(cfg),f)==sizeof(cfg);
    ok=(fclose(f)==0)&&ok;
    if(!ok){remove(tmp);return false;}
    // FAT rename is not guaranteed atomic on a crash, but the checksum
    // rejects a partial/invalid configuration and the module uses last good.
    GyroStickSettings previous{};
    bool replaceable=false;
    const bool primary_valid=read_valid_cfg(GS_CONFIG_PATH,previous,&replaceable);
    return replace_validated_file(GS_CONFIG_PATH,tmp,primary_valid,replaceable);
}
std::string source_string(unsigned source) {
    if(source==1)return "Joy-Con";
    if(source==2)return "Консоль";
    return "Авто";
}
// Four numbered, independent snapshots. Profiles contain the complete
// validated settings. Loading never changes the current enable state
// or accidentally re-requests sensor calibration.
std::string profile_name_path(unsigned slot) {
    return "sdmc:/config/gyrostick/profile-v15-"+
           std::to_string(slot)+".name";
}
bool valid_profile_name(const std::string &name) {
    return !name.empty() && name.size()<=48 &&
        name.find('\0')==std::string::npos && name.find('\n')==std::string::npos &&
        name.find('\r')==std::string::npos;
}
bool read_valid_profile_name(const std::string &path,std::string &value,bool *replaceable=nullptr) {
    if(replaceable)*replaceable=false;
    FILE *f=fopen(path.c_str(),"rb");
    if(!f){if(replaceable)*replaceable=errno==ENOENT;return false;}
    char buf[65]{};
    const size_t bytes=fread(buf,1,64,f);
    const bool read_ok=!ferror(f),close_ok=fclose(f)==0;
    if(!read_ok || !close_ok)return false;
    if(replaceable)*replaceable=true;
    const std::string name(buf,bytes);
    if(!valid_profile_name(name))return false;
    value=name;return true;
}
std::string read_profile_name(unsigned slot) {
    if(slot<1||slot>4)return "Профиль";
    const std::string path=profile_name_path(slot);
    std::string name;
    if(read_valid_profile_name(path,name)||read_valid_profile_name(path+".bak",name))return name;
    return "Профиль "+std::to_string(slot);
}
bool write_profile_name(unsigned slot,const std::string &name) {
    if(slot<1||slot>4 || !valid_profile_name(name))return false;
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    const std::string path=profile_name_path(slot);
    const std::string tmp=path+".tmp";
    FILE *f=fopen(tmp.c_str(),"wb");
    if(!f)return false;
    bool ok=fwrite(name.data(),1,name.size(),f)==name.size();
    ok=fclose(f)==0&&ok;
    if(!ok){remove(tmp.c_str());return false;}
    std::string previous;
    bool replaceable=false;
    const bool primary_valid=read_valid_profile_name(path,previous,&replaceable);
    return replace_validated_file(path,tmp,primary_valid,replaceable);
}
std::string profile_path(unsigned slot) {
    return "sdmc:/config/gyrostick/profile-v15-"+
           std::to_string(slot)+".bin";
}
bool write_profile(unsigned slot) {
    if(slot<1 || slot>4)return false;
    mkdir("sdmc:/config",0777);
    mkdir("sdmc:/config/gyrostick",0777);
    GyroStickSettings stored=cfg;
    gs_seal_settings(&stored);
    if(!gs_validate_settings(&stored))return false;
    const std::string path=profile_path(slot);
    const std::string temp=path+".tmp";
    FILE *f=fopen(temp.c_str(),"wb");
    if(!f)return false;
    bool ok=fwrite(&stored,1,sizeof(stored),f)==sizeof(stored);
    ok=fclose(f)==0 && ok;
    if(!ok){remove(temp.c_str());return false;}
    GyroStickSettings previous{};
    bool replaceable=false;
    const bool primary_valid=read_valid_cfg(path.c_str(),previous,&replaceable);
    return replace_validated_file(path,temp,primary_valid,replaceable);
}
bool read_profile(unsigned slot) {
    if(slot<1 || slot>4)return false;
    const std::string path=profile_path(slot);
    GyroStickSettings value{};
    if(!read_valid_cfg(path.c_str(),value)&&!read_valid_cfg((path+".bak").c_str(),value))return false;
    const GyroStickSettings previous=cfg;
    value.active=cfg.active;
    value.generation=cfg.generation; // save_cfg increments for HID reload
    value.calibrate_nonce=cfg.calibrate_nonce;
    // HUD and automatic calibration are application preferences, not game profiles.
    value.hud_stick=cfg.hud_stick;value.hud_clock=cfg.hud_clock;
    value.auto_calibrate=cfg.auto_calibrate;value.diagnostics_on=cfg.diagnostics_on;
    cfg=value;
    if(!save_cfg()){cfg=previous;return false;}
    return true;
}
std::string cursor_button_string(unsigned v) {
    static const char *names[]={"ZL","ZR","L","R","X","Y"};
    return v<6?names[v]:"ZL";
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
}


class GyroPlot : public tsl::elm::Element {
public:
    virtual void draw(tsl::gfx::Renderer *r) override {
        const int left=this->getX()+16,top=this->getY();
        const auto color=[](u16 c){return tsl::gfx::Renderer::a(c);};
        auto line=[&](int y,const std::string &v,u16 c=0xFFFF) {
            r->drawString(fit_text(r,v,17,std::max(1,int(getWidth())-24)).c_str(),false,left,top+y,17,color(c));
        };
        if(!have_status) {
            line(36,"Нет свежих данных модуля",0xF55F);
            line(65,"Запустите игру и включите GyroStick");
            line(94,std::string("ZL (HID): ")+((diag_local_buttons&HidNpadButton_ZL)?"DOWN":"UP"));
            return;
        }
        const bool mouse=status.live_target==GS_TARGET_MOUSE;
        const char *target=mouse?"МЫШЬ":status.live_target==GS_STICK_LEFT?"LS":"RS";
        line(30,std::string("Режим: ")+target+(status.active?" / ON":" / OFF"));
        line(58,std::string("Контроллер: ")+(status.live_pad?"OK":"нет")+
                "   Датчик: "+(status.live_sensor?"OK":"нет"));
        line(86,"Калибровка: "+calibration_string(status.calibration_state));
        const u64 keys[6]={HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_L,HidNpadButton_R,HidNpadButton_X,HidNpadButton_Y};
        const u64 mouse_keys[5]={HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR,0};
        const u64 selected=mouse?mouse_keys[cfg.mouse_button]:keys[cfg.cursor_button];
        line(114,std::string("Кнопка (HID): ")+((diag_local_buttons&selected)?"DOWN":"UP")+
                 "  Модуль: "+(status.live_key_down?"DOWN":"UP"));
        if(!mouse)line(166,std::string("Доп. режим: ")+(status.cursor_held?"ON":"OFF")+
                 (status.live_saturated?"  MAX":""));
        line(142,"Гиро: "+std::to_string(status.gyro_mrad)+" мрад/с");
        if(mouse) {
            line(180,std::string("Виртуальная мышь: ")+(status.live_mouse_virtual?"ON":"OFF"));
            line(208,std::string("Системный HID: ")+(status.live_mouse_native?"ON":"OFF"));
            line(236,"X "+std::to_string(status.live_mouse_x)+"  Y "+std::to_string(status.live_mouse_y));
            line(264,"dX "+std::to_string(status.live_mouse_dx)+"  dY "+std::to_string(status.live_mouse_dy));
            line(292,std::string("ЛКМ: ")+(status.live_mouse_left?"ON":"OFF")+"  ПКМ: "+(status.live_mouse_right?"ON":"OFF"));
            line(320,"HID # "+std::to_string(status.live_mouse_sample)+
                     "  attr "+std::to_string(status.live_mouse_attributes));
            line(354,"AutoPilot: "+std::to_string(status.live_mouse_result));
            line(382,"Activate: "+std::to_string(status.live_mouse_activation_result));
            line(410,status.live_mouse_activated?"HID активирован":"HID не активирован");
            line(438,std::string("Блокировка движения: ")+(status.live_mouse_clutch?"ON":"OFF"));
        } else {
            line(194,"Физ. X "+std::to_string(status.live_native_x)+" Y "+std::to_string(status.live_native_y));
            line(222,status.fresh?"Выход X "+std::to_string(status.live_output_x)+" Y "+std::to_string(status.live_output_y):"Нет подтверждённого HID");
            line(250,"Усиление X "+std::to_string(status.live_sense_x)+" Y "+std::to_string(status.live_sense_y));
            line(278,"Компенсация: "+std::to_string(status.live_ad)+"/"+std::to_string(status.live_st_ad));
            line(306,"Фильтр "+std::to_string(cfg.smoothing_ms)+" мс; порог "+std::to_string(cfg.deadzone_mrad)+" мрад/с");
            const int cx=this->getX()+this->getWidth()/2,cy=top+401,radius=70;
            r->drawCircle(cx,cy,radius,false,color(0xFEEE));
            r->drawRect(cx-radius,cy,2*radius,1,color(0xB888));
            r->drawRect(cx,cy-radius,1,2*radius,color(0xB888));
            auto point=[&](int x,int y,u16 c) {
                const int px=cx+std::clamp(x,-32767,32767)*radius/32767;
                const int py=cy-std::clamp(y,-32767,32767)*radius/32767;
                r->drawCircle(px,py,6,true,color(c));
            };
            point(status.live_native_x,status.live_native_y,0xFFB5);
            if(status.fresh)point(status.live_output_x,status.live_output_y,0xA5F9);
            line(486,"Жёлтый: стик; зелёный: выход HID");
        }
        line(512,"HID: данные модуля, не пиксели игры",0xFBBB);
    }
    // OverlayFrame already assigns the content rectangle; do not overwrite it
    // with the parent's full 448x720 rectangle during invalidate().
    virtual void layout(u16,u16,u16,u16) override {}
    virtual tsl::elm::Element *requestFocus(tsl::elm::Element *,tsl::FocusDirection) override {return nullptr;}
};

class GyroDiagGui : public tsl::Gui {
    unsigned frame=0,unchanged=0;
    uint32_t last_counter=0;
public:
    virtual tsl::elm::Element *createUI() override {
        have_status=read_status();
        last_counter=status.sample_counter;
        auto *base=new tsl::elm::OverlayFrame("GyroStick","Текущие данные HID");
        base->setContent(new GyroPlot());
        return base;
    }
    virtual bool handleInput(u64 down,u64 held,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        diag_local_buttons=down|held;return false;
    }
    virtual void update() override {
        if(++frame%15!=0)return;
        const bool ok=read_status();
        if(ok && status.sample_counter!=last_counter) {
            last_counter=status.sample_counter;unchanged=0;
        } else if(unchanged<16)++unchanged;
        have_status=ok && unchanged<12;
    }
};

// One screen, real touch targets; no system applet or cyclic letter picker.
class ProfileKeyboardView : public tsl::elm::Element {
    ProfileKeyboard &model;
    std::function<void(ProfileKeyboard::Action)> finish;
    std::string message;
    int selected_row=0,selected_col=0,pressed_row=-1,pressed_col=-1;
    bool dragging=false;
    ProfileKeyboardLayout geometry(){return {getWidth(),getHeight()};}
    bool locate(int x,int y,int &row,int &col) {
        return geometry().hit(x-getX(),y-getY(),model.rows(),row,col);
    }
    void activate(int row,int col) {
        const auto keys=model.rows();
        if(row<0 || row>=static_cast<int>(keys.size()) || col<0 || col>=static_cast<int>(keys[row].size()))return;
        const auto &key=keys[row][col];
        if(key.action==ProfileKeyboard::Save) {
            if(!valid_profile_name(model.value)){message="Введите название";return;}
            finish(key.action);
        } else if(key.action==ProfileKeyboard::Cancel)finish(key.action);
        else {
            message=model.edit(key)?"":"Достигнут предел имени";
            selected_col=std::min(selected_col,static_cast<int>(model.rows()[selected_row].size())-1);
        }
    }
public:
    ProfileKeyboardView(ProfileKeyboard &m,std::function<void(ProfileKeyboard::Action)> f):model(m),finish(std::move(f)){}
    void error(const std::string &s){message=s;}
    void layout(u16,u16,u16,u16) override {}
    tsl::elm::Element *requestFocus(tsl::elm::Element *,tsl::FocusDirection) override {return this;}
    void drawFocusBackground(tsl::gfx::Renderer *) override {}
    void drawHighlight(tsl::gfx::Renderer *) override {}
    bool onClick(u64 keys) override {
        if(keys&HidNpadButton_B)return false;
        const auto rows=model.rows();
        const int count=static_cast<int>(rows[selected_row].size());
        if(keys&HidNpadButton_A){activate(selected_row,selected_col);return true;}
        if(keys&HidNpadButton_Y){model.edit({"",ProfileKeyboard::Backspace});message.clear();return true;}
        if(keys&HidNpadButton_L){model.move(-1);return true;}
        if(keys&HidNpadButton_R){model.move(1);return true;}
        if(keys&HidNpadButton_X){model.edit({"",ProfileKeyboard::Language});selected_col=0;return true;}
        if(keys&HidNpadButton_AnyLeft){selected_col=std::max(0,selected_col-1);return true;}
        if(keys&HidNpadButton_AnyRight){selected_col=std::min(count-1,selected_col+1);return true;}
        if(keys&(HidNpadButton_AnyUp|HidNpadButton_AnyDown)) {
            const float fraction=(selected_col+.5f)/count;
            selected_row=std::clamp(selected_row+((keys&HidNpadButton_AnyUp)?-1:1),0,static_cast<int>(rows.size())-1);
            const int n=static_cast<int>(rows[selected_row].size());
            selected_col=std::min(n-1,static_cast<int>(fraction*n));return true;
        }
        return false;
    }
    bool onTouch(tsl::elm::TouchEvent event,s32 x,s32 y,s32,s32,s32 ix,s32 iy) override {
        int row=-1,col=-1;
        const bool inside=locate(x,y,row,col);
        using E=tsl::elm::TouchEvent;
        if(event==E::Touch) {
            const bool text_field=inBounds(x,y) && y<getY()+78;
            pressed_row=inside?row:(text_field?-2:-1);pressed_col=inside?col:-1;dragging=false;
        } else if(event==E::Scroll)dragging=true;
        else if(event==E::Release) {
            int first_row=-1,first_col=-1;
            const bool match=inside && locate(ix,iy,first_row,first_col) &&
                first_row==row && first_col==col && pressed_row==row && pressed_col==col && !dragging;
            const bool text_tap=pressed_row==-2 && !dragging && inBounds(x,y) && y<getY()+78 &&
                inBounds(ix,iy) && iy<getY()+78;
            pressed_row=pressed_col=-1;
            if(match){selected_row=row;selected_col=col;activate(row,col);}
            else if(text_tap)model.place(geometry().caret(x-getX(),y-getY()));
        }
        return true;
    }
    void draw(tsl::gfx::Renderer *r) override {
        const auto color=[](u16 c){return tsl::gfx::Renderer::a(c);};
        const int x=getX(),y=getY(),w=getWidth();
        r->drawRect(x,y,w,78,color(0xE333));
        const auto letters=ProfileKeyboard::split(model.value);
        const int cell=std::max(1,(w-12)/16);
        for(size_t i=0;i<letters.size();++i) {
            const int lx=x+6+static_cast<int>(i%16)*cell,ly=y+21+static_cast<int>(i/16)*23;
            r->drawString(letters[i].c_str(),false,lx+2,ly,17,color(0xFFFF),cell-3);
        }
        const size_t caret=std::min(model.cursor,letters.size());
        const int line=static_cast<int>(std::min<size_t>(caret/16,2)),column=static_cast<int>(caret-line*16);
        r->drawRect(x+6+column*cell,y+4+line*23,2,20,color(0xA5F9));
        const std::string info=message.empty()?std::to_string(model.value.size())+"/48 байт · L/R: курсор":message;
        r->drawString(info.c_str(),false,x,y+96,14,color(message.empty()?0xFBBB:0xF55F),w);
        const auto keys=model.rows();
        for(int row=0;row<static_cast<int>(keys.size());++row) {
            const int count=static_cast<int>(keys[row].size());
            for(int col=0;col<count;++col) {
                const auto rect=geometry().key(row,col,count);
                const int left=x+rect.x,width=rect.w,ky=y+rect.y;
                const bool chosen=selected_row==row&&selected_col==col;
                r->drawRect(left,ky,width,rect.h,color(chosen?0xF586:row==5?0xF454:0xE444));
                const int font=row<4?20:row==4?13:18;
                const auto &label=keys[row][col].label;
                const int estimate=static_cast<int>(ProfileKeyboard::split(label).size())*font*3/5;
                r->drawString(label.c_str(),false,left+std::max(2,(width-estimate)/2),ky+34,font,color(0xFFFF),width-3);
            }
        }
    }
};
class ProfileRenameGui : public tsl::Gui {
    unsigned slot;
    ProfileKeyboard keyboard;
    ProfileKeyboardView *view=nullptr;
    bool back_pending=false;
public:
    explicit ProfileRenameGui(unsigned n):slot(n),keyboard(read_profile_name(n)){}
    tsl::elm::Element *createUI() override {
        auto *frame=new tsl::elm::OverlayFrame("GyroStick","Название профиля");
        view=new ProfileKeyboardView(keyboard,[this](ProfileKeyboard::Action action){
            if(action==ProfileKeyboard::Cancel || write_profile_name(slot,keyboard.value))back_pending=true;
            else if(view)view->error("Ошибка сохранения на SD");
        });
        frame->setContent(view);return frame;
    }
    bool handleInput(u64 down,u64,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if(down&HidNpadButton_B){back_pending=true;return true;}
        return false;
    }
    void update() override {if(back_pending){back_pending=false;tsl::goBack();return;}}
};

// Separate pages: mode edits never push another copy of the root.
namespace {
enum class Page {Main,Profiles,Slot,GS,ST,Deadzone,Extra,Mouse,Movement,Diagnostics,System};
unsigned active_profile=0;
using List=tsl::elm::List;
class MenuItem : public tsl::elm::ListItem {
public:
    using tsl::elm::ListItem::ListItem;
    void draw(tsl::gfx::Renderer *r) override {
        const int x=getX()+12,y=getY(),w=std::max(1,int(getWidth())-24);
        const auto color=[](u16 c){return tsl::gfx::Renderer::a(c);};
        r->drawRect(getX(),y,getWidth(),1,color(0xF555));
        const auto &name=getText();const auto &value=getValue();
        const int title_y=value.empty()?y+44:y+26;
        const auto title=fit_text(r,name,20,w);
        r->drawString(title.c_str(),false,x,title_y,20,color(0xFFFF),w);
        if(!value.empty()){
            const auto shown=fit_text(r,value,17,w);
            r->drawString(shown.c_str(),false,x,y+53,17,color(0xA5F9),w);
        }
    }
};
using Item=MenuItem;
using Clock=std::chrono::steady_clock;
Clock::time_point last_save{};
uint32_t last_observed_status=0;
bool observed_status=false;
Clock::time_point last_observed_change{};
bool fresh_status() {
    if(!read_status())return false;
    const auto now=Clock::now();
    if(!observed_status){observed_status=true;last_observed_status=status.sample_counter;return false;}
    if(status.sample_counter!=last_observed_status) {
        last_observed_status=status.sample_counter;last_observed_change=now;
    }
    return last_observed_change.time_since_epoch().count()!=0 &&
           now-last_observed_change<std::chrono::seconds(3);
}
std::string mode_name(unsigned v) {return v==GS_TARGET_MOUSE?"Мышь":v==GS_STICK_LEFT?"LS":"RS";}
std::string shape_name(unsigned v){return v?"Квадрат (вектор)":"Круг";}
std::string mouse_key_name(unsigned v){static const char *n[]={"L","R","ZL","ZR","OFF"};return n[v<=4?v:4];}
std::string axis_name(unsigned v){return v==0?"X":v==1?"Y":"Z";}
std::string pct(unsigned v){return std::to_string(v)+"%";}
std::string ms(unsigned v){return std::to_string(v)+" мс";}
std::string clutch_key_name(unsigned v){
    static const char *n[]={"Влево","Вправо","Вниз","L3","R3","X","Y","ZL","ZR","OFF"};
    return n[v<=GS_CLUTCH_OFF?v:GS_CLUTCH_OFF];
}
bool commit_field(uint32_t &field,uint32_t value,bool active_edit=false) {
    const auto previous=cfg;
    if(!active_edit && fresh_status() && status.applied_generation==cfg.generation)
        cfg.active=status.active;
    field=value;
    if(!save_cfg()){cfg=previous;return false;}
    last_save=Clock::now();return true;
}
bool profile_exists(unsigned slot) {
    if(slot<1||slot>4)return false;
    const std::string path=profile_path(slot);
    GyroStickSettings value{};
    return read_valid_cfg(path.c_str(),value)||read_valid_cfg((path+".bak").c_str(),value);
}
bool action_key(u64 k) {return (k&HidNpadButton_A) && !(k&HidNpadButton_B);}
Item *action(List *l,const std::string &name,const std::string &value,std::function<void()> fn) {
    auto *i=new Item(name,value);
    i->setClickListener([fn](u64 k){if(!action_key(k))return false;fn();return true;});
    l->addItem(i);return i;
}
Item *cycle(List *l,const std::string &name,uint32_t &field,unsigned count,
            std::function<std::string(unsigned)> label,bool active=false) {
    auto *i=new Item(name,label(field));
    auto *f=&field;
    i->setClickListener([i,f,count,label,active](u64 k){
        if(!action_key(k))return false;
        if(commit_field(*f,(*f+1)%count,active))i->setValue(label(*f));
        return true;
    });
    l->addItem(i);return i;
}
Item *toggle(List *l,const std::string &name,uint32_t &field,bool reverse=false,bool active=false) {
    return cycle(l,name,field,2,[reverse](unsigned v){return std::string((bool(v)!=reverse)?"ON":"OFF");},active);
}
// Integer slider: no 8-bit trackbar quantisation, no repeated preset buttons.
// The independent decimal step editor never changes the current value.
class ExactSlider : public Item {
    uint32_t &value,&step;uint32_t lo,hi;
    std::string name;
    std::function<std::string(unsigned)> label;
    std::function<bool(uint32_t)> apply;
    Clock::time_point repeat{};
    int last_dir=0;
    bool set(uint32_t v) {
        if(v==value)return true;
        return apply(v);
    }
public:
    ExactSlider(std::string n,uint32_t &v,uint32_t &s,uint32_t l,uint32_t h,
                std::function<std::string(unsigned)> fmt,std::function<bool(uint32_t)> cb)
      :Item(n),value(v),step(s),lo(l),hi(h),name(n),label(fmt),apply(cb){}
    void draw(tsl::gfx::Renderer *r) override {
        const int x=getX()+14,y=getY(),w=std::max(1,int(getWidth())-28);
        auto col=[](u16 c){return tsl::gfx::Renderer::a(c);};
        r->drawString(fit_text(r,name,16,w).c_str(),false,x,y+18,16,col(0xFFFF));
        const auto val=label(value);
        const auto [vw,vh]=r->drawString(val.c_str(),false,0,0,17,tsl::style::color::ColorTransparent);
        (void)vh;r->drawString(val.c_str(),false,x+std::max(0,w-int(vw)),y+37,17,col(0xA5F9),w);
        const int p=int(uint64_t(value-lo)*w/(hi-lo));
        r->drawRect(x,y+54,w,4,col(0xF666));
        r->drawRect(x,y+54,p,4,col(0xA5F9));
        r->drawCircle(x+p,y+56,7,true,col(0xFFFF));
    }
    bool handleInput(u64 down,u64 held,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if(down&HidNpadButton_B)return false;
        const bool l=held&HidNpadButton_AnyLeft,r=held&HidNpadButton_AnyRight;
        const int dir=l==r?0:r?1:-1;
        if(!dir){last_dir=0;return false;}
        const auto now=Clock::now();
        if(dir!=last_dir || now>=repeat) {
            const bool first=dir!=last_dir;last_dir=dir;
            set(gs_step_value(value,step,dir,lo,hi));
            repeat=now+std::chrono::milliseconds(first?350:110);
        }
        return true;
    }
    bool onTouch(tsl::elm::TouchEvent event,s32 x,s32 y,s32,s32,s32 ix,s32 iy) override {
        if(event!=tsl::elm::TouchEvent::Release || tsl::elm::Element::getInputMode()!=tsl::InputMode::Touch || !inBounds(ix,iy) || !inBounds(x,y) || iy<getY()+38 || y<getY()+38)return false;
        const int w=std::max(1,int(getWidth())-28);
        const uint64_t off=uint64_t(std::clamp(x-int(getX())-14,0,w))*(hi-lo)/w;
        set(gs_snap_value(static_cast<uint32_t>(off),step,lo,hi));
        return true;
    }
};
class StepField : public Item {
    uint32_t &step;uint32_t max_step,original=1;
    unsigned digit=0;bool editing=false;
    void refresh(){
        if(!editing){setValue(std::to_string(step));return;}
        std::string v=std::to_string(step);
        const unsigned digits=std::to_string(max_step).size();
        v.insert(0,digits-v.size(),'0');
        const auto at=v.size()-1-digit;
        v.insert(at+1,"]");v.insert(at,"[");setValue(v);
    }
public:
    StepField(uint32_t &s,uint32_t max):Item("Шаг ползунка",std::to_string(s)),step(s),max_step(max){}
    bool isEditing()const{return editing;}
    void cancel(){step=original;editing=false;refresh();}
    bool onClick(u64 k) override {
        if(k&HidNpadButton_B)return false;
        if(k&HidNpadButton_A){if(!editing){original=step;digit=0;}editing=!editing;refresh();return true;}
        return false;
    }
    bool handleInput(u64 down,u64,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if(!editing)return false;
        if(down&HidNpadButton_B)return true;
        const unsigned digits=std::to_string(max_step).size();
        if(down&HidNpadButton_Left)digit=std::min(digits-1,digit+1);
        if(down&HidNpadButton_Right && digit)digit--;
        int64_t place=1;for(unsigned i=0;i<digit;i++)place*=10;
        if(down&HidNpadButton_Up)step=static_cast<uint32_t>(std::clamp<int64_t>(int64_t(step)+place,1,max_step));
        if(down&HidNpadButton_Down)step=static_cast<uint32_t>(std::clamp<int64_t>(int64_t(step)-place,1,max_step));
        refresh();return true;
    }
};
std::array<uint32_t,GS_SETTINGS_FIELDS> editor_steps{};
uint32_t &editor_step(uint32_t &v,uint32_t initial) {
    const auto index=(reinterpret_cast<uintptr_t>(&v)-reinterpret_cast<uintptr_t>(&cfg))/sizeof(uint32_t);
    auto &s=editor_steps.at(index);if(!s)s=initial;return s;
}
class ValueGui : public tsl::Gui {
    std::string name;uint32_t &value;uint32_t lo,hi;uint32_t &step;
    std::function<std::string(unsigned)> label;Item *parent;StepField *field=nullptr;
public:
    ValueGui(std::string n,uint32_t &v,uint32_t l,uint32_t h,uint32_t s,
             std::function<std::string(unsigned)> f,Item *p)
      :name(n),value(v),lo(l),hi(h),step(editor_step(v,s)),label(f),parent(p){}
    tsl::elm::Element *createUI() override {
        auto *frame=new tsl::elm::OverlayFrame("GyroStick",name);
        auto *l=new List;
        l->addItem(new ExactSlider(name,value,step,lo,hi,label,[this](uint32_t v){
            if(!commit_field(value,v))return false;
            parent->setValue(label(value));return true;
        }));
        field=new StepField(step,hi-lo);l->addItem(field);
        frame->setContent(l);return frame;
    }
    bool handleInput(u64 down,u64,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if((down&HidNpadButton_B)&&field&&field->isEditing()){field->cancel();return true;}
        return false;
    }
};
Item *number(List *l,const std::string &name,uint32_t &field,int low,int high,int step,
             std::function<std::string(unsigned)> label={}) {
    if(!label)label=[](unsigned v){return std::to_string(v);};
    auto *i=new Item(name,label(field));auto *f=&field;
    i->setClickListener([i,f,name,low,high,step,label](u64 k){
        if(!action_key(k))return false;
        tsl::changeTo<ValueGui>(name,*f,low,high,step,label,i);return true;
    });
    l->addItem(i);return i;
}
void stop_test() {remove(GS_TEST_PATH);remove(GS_TEST_PATH ".tmp");}
uint32_t next_test_id() {
    static uint32_t last=0;
    uint32_t id=static_cast<uint32_t>(armTicksToNs(armGetSystemTick())/1000000ULL);
    if(!id || (last && static_cast<int32_t>(id-last)<=0))id=last+1;
    if(!id)id=1;
    last=id;return id;
}
bool write_test(uint32_t value,uint32_t direction,uint32_t id) {
    int32_t x=0,y=0;if(!gs_test_vector(value,direction,&x,&y))return false;
    GsTestCommand cmd{GS_CONFIG_MAGIC,static_cast<uint32_t>(armTicksToNs(armGetSystemTick())/1000000ULL),id,x,y,cfg.target_stick,0};
    gs_seal_test(&cmd);
    mkdir("sdmc:/config",0777);mkdir("sdmc:/config/gyrostick",0777);
    FILE *f=fopen(GS_TEST_PATH ".tmp","wb");if(!f)return false;
    bool good=fwrite(&cmd,1,sizeof(cmd),f)==sizeof(cmd);
    good=fclose(f)==0&&good;
    if(!good){remove(GS_TEST_PATH ".tmp");return false;}
    if(remove(GS_TEST_PATH)!=0 && errno!=ENOENT){remove(GS_TEST_PATH ".tmp");return false;}
    if(rename(GS_TEST_PATH ".tmp",GS_TEST_PATH)!=0){remove(GS_TEST_PATH ".tmp");return false;}
    return true;
}
class DeadzoneTestGui : public tsl::Gui {
    uint32_t value=0,step=50,direction=0,request_id=0;StepField *field=nullptr;
    Clock::time_point last{};
    bool focus_released=false,write_ok=false;
    Item *actual=nullptr,*confirmation=nullptr,*requested=nullptr;
    static std::string direction_name(uint32_t d) {
        static const char *names[]={"→","↗","↑","↖","←","↙","↓","↘"};
        return names[d%8];
    }
    void changed(){
        request_id=next_test_id();last={};write_ok=false;
        int32_t x=0,y=0;gs_test_vector(value,direction,&x,&y);
        if(requested)requested->setValue(std::to_string(x)+" / "+std::to_string(y));
        if(confirmation)confirmation->setValue("Ожидание");
    }
public:
    tsl::elm::Element *createUI() override {
        stop_test();test_page_active.store(true);
        auto *frame=new tsl::elm::OverlayFrame("Измерение зоны","Прямой выход HID");
        auto *l=new List;
        auto *dir=new Item("Направление",direction_name(direction));
        dir->setClickListener([this,dir](u64 k){
            if(!action_key(k))return false;
            direction=(direction+1)%8;dir->setValue(direction_name(direction));changed();return true;
        });l->addItem(dir);
        l->addItem(new ExactSlider("Амплитуда",value,step,0,32767,
            [](unsigned v){return std::to_string(v)+" / "+std::to_string((v*100U+16383U)/32767U)+"%";},
            [this](uint32_t v){value=v;changed();return true;}));
        field=new StepField(step,32767);l->addItem(field);
        requested=new Item("Задано X / Y","0 / 0");l->addItem(requested);
        actual=new Item("HID X / Y","—");l->addItem(actual);
        confirmation=new Item("Публикация","Ожидание");l->addItem(confirmation);
        l->addItem(new tsl::elm::CategoryHeader("Курсор: удерживайте кнопку игры"));
        l->addItem(new tsl::elm::CategoryHeader("B: завершить тест"));
        changed();
        frame->setContent(l);return frame;
    }
    ~DeadzoneTestGui() override {test_page_active.store(false);stop_test();}
    void update() override {
        if(!overlay_visible.load()){focus_released=false;last={};request_id=0;return;}
        if(tsl::Overlay::get()->fadeAnimationPlaying())return;
        if(cfg.target_stick==GS_TARGET_MOUSE){stop_test();if(confirmation)confirmation->setValue("Нужен выход на стик");return;}
        if(!focus_released){tsl::hlp::requestForeground(false);focus_released=true;value=0;changed();}
        const auto now=Clock::now();
        if(now-last>=std::chrono::milliseconds(150) && overlay_visible.load()){
            last=now;write_ok=write_test(value,direction,request_id);
            if(!overlay_visible.load())stop_test();
            const bool valid=fresh_status() && status.fresh && status.live_target==cfg.target_stick;
            const bool ack=valid && status.live_test && status.test_ack==request_id;
            if(actual)actual->setValue(valid?std::to_string(status.live_output_x)+" / "+std::to_string(status.live_output_y):"—");
            if(confirmation)confirmation->setValue(!write_ok?"Ошибка SD":ack?"Подтверждена":!valid?"Нет HID":!status.active?"Гироскоп выключен":"Ожидание");
        }
    }
    bool handleInput(u64 down,u64,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if(down&HidNpadButton_B){
            if(field&&field->isEditing()){field->cancel();return true;}
            stop_test();if(focus_released)tsl::hlp::requestForeground(true);
            focus_released=false;return false;
        }
        return false;
    }
};
void heading(List *l,const std::string &v){l->addItem(new tsl::elm::CategoryHeader(v));}
}
class GyroGui : public tsl::Gui {
    Page page;unsigned slot;
    bool rebuild_pending=false,back_pending=false;
    unsigned frames=0;
    Item *enabled=nullptr,*calibration=nullptr,*profile_title=nullptr,*slot_name=nullptr;
    Item *mode_row=nullptr,*hud_row=nullptr,*clock_row=nullptr,*extra_row=nullptr,*capture_row=nullptr,*config_row=nullptr;
    std::array<Item*,4> profile_rows{};
    Item *sub(List *l,const std::string &name,Page p,const std::string &value=">") {
        return action(l,name,value,[p]{tsl::changeTo<GyroGui>(p);});
    }
    void confirm(List *l,const std::string &name,std::function<bool()> fn) {
        auto *i=new Item(name,"A");
        i->setClickListener([i,fn,armed=false](u64 k) mutable {
            if(!action_key(k))return false;
            if(!armed){armed=true;i->setValue("A ещё раз");return true;}
            armed=false;i->setValue(fn()?"Готово":"Ошибка");return true;
        });
        l->addItem(i);
    }
public:
    explicit GyroGui(Page p=Page::Main,unsigned n=0):page(p),slot(n){}
    virtual tsl::elm::Element *createUI() override {
        enabled=calibration=profile_title=slot_name=mode_row=hud_row=clock_row=extra_row=capture_row=config_row=nullptr;
        profile_rows.fill(nullptr);
        auto *frame=new tsl::elm::OverlayFrame("GyroStick","v0.15.1 · Precision");
        auto *list=new List();
        switch(page) {
        case Page::Main:
            enabled=toggle(list,"GyroStick",cfg.active,false,true);
            mode_row=cycle(list,"Режим управления",cfg.target_stick,3,mode_name);
            calibration=action(list,"Ручная калибровка",have_status?calibration_string(status.calibration_state):"A",[]{
                commit_field(cfg.calibrate_nonce,cfg.calibrate_nonce+1);
            });
            profile_title=action(list,"Профили",active_profile?read_profile_name(active_profile):">",[]{tsl::changeTo<GyroGui>(Page::Profiles);});
            hud_row=toggle(list,"Плавающий индикатор",cfg.hud_stick);
            clock_row=toggle(list,"Батарея и время",cfg.hud_clock);
            sub(list,"Настройки гироскопа",Page::GS);
            sub(list,"Физический стик",Page::ST);
            sub(list,"Компенсация мёртвой зоны игры",Page::Deadzone);
            extra_row=sub(list,"Режим удержания кнопки",Page::Extra,cfg.cursor_enabled?cursor_button_string(cfg.cursor_button):"OFF");
            sub(list,"Настройки мыши",Page::Mouse);
            sub(list,"Перемещение консоли",Page::Movement);
            sub(list,"Диагностика",Page::Diagnostics);
            sub(list,"Системные настройки",Page::System);
            config_row=new Item("Настройки модуля","Ожидание");list->addItem(config_row);
            heading(list,"ZL+ZR+↑: GyroStick");
            heading(list,"L+R+↑+R3: Tesla");
            heading(list,"ZL+ZR+X: вкл/выкл");
            heading(list,"B: назад / игра с HUD");
            break;
        case Page::Profiles:
            heading(list,"Профили");
            for(unsigned n=1;n<=4;n++) {
                profile_rows[n-1]=action(list,read_profile_name(n),profile_exists(n)?(active_profile==n?"Активен":">"):"Пусто",
                    [n]{tsl::changeTo<GyroGui>(Page::Slot,n);});
            }
            heading(list,"Сохранить в пустой слот = создать");
            break;
        case Page::Slot:
            slot_name=new Item(read_profile_name(slot),"");
            list->addItem(slot_name);
            action(list,"Загрузить","A",[this]{
                if(read_profile(slot)){active_profile=slot;last_save=Clock::now();back_pending=true;}
                else if(slot_name)slot_name->setValue("Нет файла / ошибка");
            });
            if(profile_exists(slot)) {
                confirm(list,"Перезаписать профиль",[this]{
                    const bool ok=write_profile(slot);if(ok)active_profile=slot;return ok;
                });
            } else {
                action(list,"Сохранить новый профиль","A",[this]{
                    if(write_profile(slot)){active_profile=slot;rebuild_pending=true;}
                    else if(slot_name)slot_name->setValue("Ошибка SD");
                });
            }
            action(list,"Переименовать","A",[this]{tsl::changeTo<ProfileRenameGui>(slot);});
            confirm(list,"Удалить профиль",[this]{
                const std::string path=profile_path(slot),name=profile_name_path(slot);
                // Delete recovery first so a deleted slot cannot reappear.
                const bool ok=remove_if_present(path+".bak") && remove_if_present(path);
                if(ok){
                    const bool name_ok=remove_if_present(name+".bak") && remove_if_present(name);
                    if(active_profile==slot)active_profile=0;
                    rebuild_pending=true;return name_ok;
                }
                return false;
            });
            break;
        case Page::GS:
            heading(list,"Единицы стика на 1 рад/с");
            number(list,"Чувствительность X",cfg.sense_x,GS_GAIN_MIN,GS_GAIN_MAX,1000);
            number(list,"Чувствительность Y",cfg.sense_y,GS_GAIN_MIN,GS_GAIN_MAX,1000);
            number(list,"Быстрый поворот",cfg.gyro_speed_curve_pct,0,300,15,pct);
            number(list,"Резкий взмах",cfg.accel_boost,0,100,5,pct);
            number(list,"Окно фильтра",cfg.smoothing_ms,0,200,5,ms);
            number(list,"Порог шума гироскопа",cfg.deadzone_mrad,0,300,1,[](unsigned v){return std::to_string(v)+" мрад/с";});
            toggle(list,"Инверсия X",cfg.invert_x);
            toggle(list,"Инверсия Y",cfg.invert_y);
            break;
        case Page::ST:
            number(list,"Чувствительность стика",cfg.stick_gain_pct,50,250,10,pct);
            number(list,"Порог перехвата стиком",cfg.stick_gate,300,10300,50);
            number(list,"Чувствительность стика у центра",cfg.st_micro_pct,5,100,5,pct);
            break;
        case Page::Deadzone:
            action(list,"Общая компенсация",cfg.st_sync?"ON":"OFF",[this]{
                if(commit_field(cfg.st_sync,!cfg.st_sync))rebuild_pending=true;
            });
            number(list,"Компенсация гироскопа",cfg.anti_deadzone,0,32000,50);
            if(!cfg.st_sync)number(list,"Компенсация стика",cfg.st_anti_deadzone,0,32000,50);
            cycle(list,"Форма зоны гироскопа",cfg.deadzone_shape,2,shape_name);
            if(!cfg.st_sync)cycle(list,"Форма зоны стика",cfg.st_shape,2,shape_name);
            number(list,"Запас компенсации",cfg.anti_deadzone_buffer,0,4000,50);
            heading(list,"Обычный режим; при удержании — свой порог");
            heading(list,"0: компенсация выключена");
            heading(list,"Общая: один порог для обоих");
            break;
        case Page::Extra:
            toggle(list,"Дополнительный режим",cfg.cursor_enabled);
            cycle(list,"Удерживаемая кнопка",cfg.cursor_button,6,cursor_button_string);
            heading(list,"Независимые X/Y, единиц на рад/с");
            number(list,"Чувствительность X",cfg.cursor_sense_x,GS_GAIN_MIN,GS_GAIN_MAX,1000);
            number(list,"Чувствительность Y",cfg.cursor_sense_y,GS_GAIN_MIN,GS_GAIN_MAX,1000);
            number(list,"Компенсация гироскопа",cfg.cursor_anti_deadzone,0,32000,50);
            if(!cfg.st_sync)number(list,"Компенсация стика",cfg.cursor_st_anti_deadzone,0,32000,50);
            number(list,"Чувствительность стика у центра",cfg.cursor_st_micro_pct,5,100,5,pct);
            cycle(list,"Форма зоны гироскопа",cfg.cursor_shape,2,shape_name);
            number(list,"Чувствительность стика",cfg.cursor_stick_gain_pct,50,250,10,pct);
            number(list,"Быстрый поворот",cfg.cursor_fast_pct,0,300,15,pct);
            heading(list,"Действует только при удержании");
            heading(list,"Компенсация меняет выход стика");
            break;
        case Page::Mouse: {
            auto *left=new Item("Левая кнопка мыши",mouse_key_name(cfg.mouse_left_button));
            auto *right=new Item("Правая кнопка мыши",mouse_key_name(cfg.mouse_button));
            auto *clutch=new Item("Блокировка движения",clutch_key_name(cfg.mouse_clutch_button));
            auto remap=[left,right](bool is_left,u64 k){
                if(!action_key(k))return false;
                const auto old=cfg;
                if(fresh_status() && status.applied_generation==cfg.generation)cfg.active=status.active;
                auto &a=is_left?cfg.mouse_left_button:cfg.mouse_button;
                auto &b=is_left?cfg.mouse_button:cfg.mouse_left_button;
                auto next=(a+1)%5;
                // Skip conflicting clutch assignments without changing it.
                while(gs_mouse_clutch_conflict(cfg.mouse_clutch_button,next))next=(next+1)%5;
                // A collision swaps the assignments, never duplicates a physical key.
                if(next!=GS_MOUSE_BUTTON_OFF && next==b)b=a;
                a=next;
                if(!save_cfg())cfg=old;else last_save=Clock::now();
                left->setValue(mouse_key_name(cfg.mouse_left_button));
                right->setValue(mouse_key_name(cfg.mouse_button));
                return true;
            };
            left->setClickListener([remap](u64 k){return remap(true,k);});
            right->setClickListener([remap](u64 k){return remap(false,k);});
            clutch->setClickListener([clutch](u64 k){
                if(!action_key(k))return false;
                auto next=(cfg.mouse_clutch_button+1)%(GS_CLUTCH_OFF+1);
                while(gs_mouse_clutch_conflict(next,cfg.mouse_button)||
                      gs_mouse_clutch_conflict(next,cfg.mouse_left_button))next=(next+1)%(GS_CLUTCH_OFF+1);
                if(commit_field(cfg.mouse_clutch_button,next))clutch->setValue(clutch_key_name(next));
                return true;
            });
            list->addItem(left);list->addItem(right);list->addItem(clutch);
            heading(list,"Удержание: курсор неподвижен");
            cycle(list,"Действие ПКМ",cfg.mouse_toggle,2,[](unsigned v){return v?"Переключатель":"Удержание";});
            number(list,"Чувствительность мыши",cfg.mouse_gain_pct,25,GS_MOUSE_GAIN_MAX,25,pct);
            heading(list,"ЛКМ: удержание; OFF: без подмены");
            heading(list,"При совпадении кнопки меняются местами");
            heading(list,"Для USB-мыши выключите режим");
            break;
        }
        case Page::Movement: {
            for(bool y:{false,true}) {
            heading(list,y?"Ось Y":"Ось X");
            toggle(list,y?"Перемещение Y":"Перемещение X",y?cfg.lateral_y_on:cfg.lateral_on);
            number(list,"Чувствительность",y?cfg.lateral_gain_y:cfg.lateral_gain,0,400000,20000);
            number(list,"Мёртвая зона",y?cfg.lateral_deadzone_y_mg:cfg.lateral_deadzone_mg,0,400,20,
                [](unsigned v){return std::to_string(v)+" мг";});
            number(list,"Сглаживание",y?cfg.lateral_smoothing_y_ms:cfg.lateral_smoothing_ms,0,200,10,ms);
            cycle(list,"Ось датчика",y?cfg.lateral_axis_y:cfg.lateral_axis,3,axis_name);
            toggle(list,"Инверсия",y?cfg.lateral_invert_y:cfg.lateral_invert);
            }
            cycle(list,"Тип реакции X/Y",cfg.lateral_mode,2,gesture_string);
            break;
        }
        case Page::Diagnostics:
            capture_row=action(list,"Тест GyroStick",capture_state_label(),[this]{
                if(!fresh_status() || !status.active || status.live_target==GS_TARGET_MOUSE) {
                    if(capture_row)capture_row->setValue("Включите гироскоп");return;
                }
                if(start_capture()){if(capture_row)capture_row->setValue("3 с: B в игру");}
                else if(capture_row)capture_row->setValue("Занято / ошибка SD");
            });
            heading(list,"3 с до старта, 5 с запись");
            heading(list,"B — в игру; квадрат / круг");
            action(list,"Текущие сигналы",">",[]{tsl::changeTo<GyroDiagGui>();});
            action(list,"Измерение мёртвой зоны",">",[]{tsl::changeTo<DeadzoneTestGui>();});
            heading(list,"Тест записи: выход на стик");
            break;
        case Page::System:
            cycle(list,"Источник",cfg.source,3,source_string);
            cycle(list,"Ориентация приставки",cfg.orientation_mode,3,orientation_string);
            toggle(list,cfg.target_stick==GS_TARGET_MOUSE?"Автокалибровка мыши (5 мин)":"Адаптивная калибровка при старте",cfg.auto_calibrate);
            toggle(list,"Частые показания HID",cfg.diagnostics_on);
            heading(list,"Ручная: положи приставку неподвижно");
            if(cfg.target_stick!=GS_TARGET_MOUSE) {
                heading(list,"Адаптивная: при старте, без повтора");
                heading(list,"Для точного нуля всех осей — ручная");
            }
            confirm(list,"Сброс настроек",[this]{
                const auto old=cfg;
                cfg=gs_default_settings();cfg.generation=old.generation;
                cfg.hud_stick=old.hud_stick;cfg.hud_clock=old.hud_clock;
                cfg.calibrate_nonce=old.calibrate_nonce+1;
                if(!save_cfg()){cfg=old;return false;}
                last_save=Clock::now();active_profile=0;rebuild_pending=true;return true;
            });
            action(list,"Закрыть оверлей полностью","A",[]{tsl::Overlay::get()->close();});
            heading(list,"GyroStick / v0.15.1");
            break;
        }
        frame->setContent(list);return frame;
    }
    virtual void update() override {
        if(back_pending){back_pending=false;tsl::goBack();return;}
        if(rebuild_pending) {
            rebuild_pending=false;rebuildUI();return;
        }
        if(++frames%15)return;
        have_status=fresh_status();
        if(page==Page::Main) {
            if(have_status && status.applied_generation==cfg.generation)cfg.active=status.active;
            if(enabled)enabled->setValue(cfg.active?"ON":"OFF");
            if(config_row)config_row->setValue(!have_status?"Нет связи":status.applied_generation==cfg.generation?"Приняты":"Ожидание");
            if(mode_row)mode_row->setValue(mode_name(cfg.target_stick));
            if(hud_row)hud_row->setValue(cfg.hud_stick?"ON":"OFF");
            if(clock_row)clock_row->setValue(cfg.hud_clock?"ON":"OFF");
            if(extra_row)extra_row->setValue(cfg.cursor_enabled?cursor_button_string(cfg.cursor_button):"OFF");
            if(calibration)calibration->setValue(have_status?calibration_string(status.calibration_state):"A");
            if(profile_title)profile_title->setValue(active_profile?read_profile_name(active_profile):">");
        }
        if(page==Page::Diagnostics && capture_row && capture_request_ms)capture_row->setValue(capture_state_label());
        if(page==Page::Slot && slot_name && slot_name->getText()!=read_profile_name(slot))slot_name->setText(read_profile_name(slot));
        if(page==Page::Profiles)for(unsigned n=1;n<=4;n++)if(profile_rows[n-1]) {
            const auto name=read_profile_name(n);if(profile_rows[n-1]->getText()!=name)profile_rows[n-1]->setText(name);
            profile_rows[n-1]->setValue(profile_exists(n)?(active_profile==n?"Активен":">"):"Пусто");
        }
    }
    virtual bool handleInput(u64 down,u64,const HidTouchState &,HidAnalogStickState,HidAnalogStickState) override {
        if(page==Page::Diagnostics && (down&HidNpadButton_B) && capture_hud.load()) {
            tsl::Overlay::get()->hide();return true;
        }
        if(page==Page::Main && (down&HidNpadButton_B) && (cfg.hud_stick||cfg.hud_clock)) {
            // Return to gameplay without exiting the background HUD.
            tsl::Overlay::get()->hide();return true;
        }
        return false;
    }
};

class GyroOverlay : public tsl::Overlay {
    bool psm_ok=false,time_ok=false;
    u32 battery=0;bool battery_valid=false;
    std::string clock_text="--:--";
    Clock::time_point battery_poll{},time_poll{};
    void refresh_clock() {
        const auto now=Clock::now();
        if(now-battery_poll>=std::chrono::seconds(30)) {
            battery_poll=now;battery_valid=psm_ok&&R_SUCCEEDED(psmGetBatteryChargePercentage(&battery))&&battery<=100;
        }
        if(now-time_poll>=std::chrono::seconds(1)) {
            time_poll=now;u64 seconds=0;TimeCalendarTime c{};TimeCalendarAdditionalInfo info{};
            if(time_ok && R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock,&seconds)) &&
               R_SUCCEEDED(timeToCalendarTimeWithMyRule(seconds,&c,&info))) {
                char b[8];snprintf(b,sizeof(b),"%02u:%02u",unsigned(c.hour),unsigned(c.minute));clock_text=b;
            } else clock_text="--:--";
        }
    }
public:
    virtual void initServices() override {
        fsdevMountSdmc();stop_test();read_cfg();
        psm_ok=R_SUCCEEDED(psmInitialize());time_ok=R_SUCCEEDED(timeInitialize());
    }
    virtual void onShow() override {overlay_visible.store(true);}
    virtual void onHide() override {overlay_visible.store(false);if(test_page_active.load())stop_test();}
    virtual void exitServices() override {overlay_visible.store(false);stop_test();if(psm_ok)psmExit();if(time_ok)timeExit();}
    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {return initially<GyroGui>();}
    virtual bool backgroundEnabled() const override {return cfg.hud_stick||cfg.hud_clock||capture_hud.load();}
    virtual void drawBackground(tsl::gfx::Renderer *r) override {
        const auto color=[](u16 c){return tsl::gfx::Renderer::a(c);};
        // Reuse the 448px Tesla layer. Clock alone is at the right screen
        // edge; when both are on, clock sits next to the stick indicator.
        r->gsSetLayerPosition((cfg.hud_stick||capture_hud.load())?0:tsl::cfg::ScreenWidth-tsl::cfg::LayerWidth,0);
        if(cfg.hud_stick) {
            have_status=fresh_status();
            r->drawRect(8,8,208,100,color(0xC111));
            const int cx=42,cy=48,rad=27;
            r->drawCircle(cx,cy,rad,false,color(0xFCCC));
            r->drawRect(cx-rad,cy,rad*2,1,color(0x9888));r->drawRect(cx,cy-rad,1,rad*2,color(0x9888));
            if(have_status&&status.active&&status.fresh) {
                const int x=cx+std::clamp(status.live_output_x,-32767,32767)*rad/32767;
                const int y=cy-std::clamp(status.live_output_y,-32767,32767)*rad/32767;
                r->drawCircle(x,y,4,true,color(0xA5F9));
            }
            const unsigned target=have_status?status.live_target:cfg.target_stick;
            const std::string mode=mode_name(target)+(have_status?(status.active?" ON":" OFF"):" --");
            r->drawString(mode.c_str(),false,77,30,16,color(0xFFFF));
            const std::string key=(target==GS_TARGET_MOUSE?mouse_key_name(cfg.mouse_button):cursor_button_string(cfg.cursor_button))+
                (have_status?(status.live_key_down?" DOWN":" UP"):" --");
            r->drawString(key.c_str(),false,77,50,15,color(0xFFFF));
            std::string value="Нет данных";
            if(have_status) {
                if(target==GS_TARGET_MOUSE) {
                    if(status.live_mouse_clutch)value="БЛОКИРОВКА";
                    else value=std::string(status.live_mouse_left?"ЛКМ ON":"ЛКМ OFF")+(status.live_mouse_right?" / ПКМ ON":" / ПКМ OFF");
                }
                else value=status.fresh?"HID "+std::to_string(status.virtual_radius*100/32767)+"%":"Нет HID";
                if(status.calibration_state==1)value="CAL...";
            }
            r->drawString(value.c_str(),false,77,70,15,color(0xFFFF));
            if(have_status && target!=GS_TARGET_MOUSE) {
                const bool st=status.control_mode==1;
                const std::string ad=status.live_test?"Прямой тест":
                    !status.active?"Выключено":status.control_mode==0?"Нет движения":
                    std::string(st?"Стик ":"Гиро ")+(status.cursor_held?"кн. ":"")+
                    std::to_string(st?status.live_st_ad:status.live_ad);
                r->drawString(ad.c_str(),false,15,97,13,color(0xFFFF));
            }
        }
        if(capture_hud.load()) {
            const std::string label=capture_state_label();
            const int y=cfg.hud_stick?114:48;
            r->drawRect(8,y,250,32,color(0xC111));
            r->drawString(label.c_str(),false,15,y+23,16,color(0xFFFF));
            if(capture_now()-capture_request_ms>=GS_CAPTURE_WAIT_MS+GS_CAPTURE_LENGTH_MS+3500)capture_hud.store(false);
        }
        if(cfg.hud_clock) {
            refresh_clock();
            const int x=cfg.hud_stick?224:264;
            r->drawRect(x,8,176,32,color(0xC111));
            r->drawRect(x+8,18,22,13,color(0xFFFF));r->drawRect(x+10,20,18,9,color(0xF111));
            if(battery_valid)r->drawRect(x+10,20,18*int(battery)/100,9,color(0xFEEE));
            r->drawRect(x+30,22,3,5,color(0xFFFF));
            const std::string charge=battery_valid?std::to_string(battery)+"%":"--%";
            r->drawString(charge.c_str(),false,x+37,30,16,color(0xFFFF));
            r->drawCircle(x+101,24,8,false,color(0xFFFF));
            r->drawRect(x+100,19,1,6,color(0xFFFF));r->drawRect(x+100,24,5,1,color(0xFFFF));
            r->drawString(clock_text.c_str(),false,x+114,30,16,color(0xFFFF));
        }
    }
};
int main(int argc,char **argv) {return tsl::loop<GyroOverlay>(argc,argv);}
