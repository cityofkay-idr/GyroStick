#include "../overlay/source/profile_keyboard.hpp"
#include <cassert>
#include <set>
#include <cstdio>
int main() {
    using K=ProfileKeyboard;
    K k("Astroneer");
    assert(!k.russian&&k.value=="Astroneer");
    auto check=[&](const std::string &letters){
        std::set<std::string> found;
        const auto rows=k.rows();assert(rows.size()==6);
        for(const auto &row:rows) {
            assert(!row.empty()&&row.size()<=11);
            for(const auto &key:row)if(key.action==K::Character)found.insert(key.label);
        }
        for(const auto &c:K::split(letters))assert(found.count(c)==1);
    };
    check("abcdefghijklmnopqrstuvwxyz0123456789-_");
    assert(k.edit({"",K::Language}));
    check("абвгдеёжзийклмнопрстуфхцчшщъыьэюя0123456789");
    assert(k.edit({"",K::Shift}));
    check("АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ");
    k.edit({"",K::Clear});assert(k.value.empty());
    for(int i=0;i<24;i++)assert(k.edit({"Я",K::Character}));
    assert(k.value.size()==48&&!k.edit({"x",K::Character}));
    assert(k.edit({"",K::Backspace})&&k.value.size()==46);
    assert(k.edit({"",K::Space})&&k.value.size()==47);
    assert(k.edit({"7",K::Character})&&k.value.size()==48);
    assert(!k.edit({"",K::Save})&&!k.edit({"",K::Cancel})&&k.value.size()==48);
    for(int i=0;i<25;i++)assert(k.edit({"",K::Backspace}));
    assert(k.value.empty()&&k.edit({"",K::Backspace}));
    K old("Профиль 1");assert(old.russian);
    K edit("АБВ");edit.place(1);assert(edit.edit({"7",K::Character})&&edit.value=="А7БВ");
    assert(edit.edit({"",K::Backspace})&&edit.value=="АБВ");
    edit.move(1);assert(edit.edit({"",K::Backspace})&&edit.value=="АВ");
    edit.place(999);assert(edit.cursor==2);edit.move(-1);
    assert(edit.edit({"ё",K::Character})&&edit.value=="АёВ");
    ProfileKeyboardLayout g{363,522};
    for(bool ru:{false,true})for(bool upper:{false,true}){
        edit.russian=ru;edit.upper=upper;const auto rows=edit.rows();
        for(int row=0;row<int(rows.size());row++)for(int col=0;col<int(rows[row].size());col++){
            const auto rect=g.key(row,col,int(rows[row].size()));
            assert(rect.x>=0&&rect.y>=0&&rect.x+rect.w<=g.width&&rect.y+rect.h<=g.height);
            assert(rect.w>=29&&rect.h>=50);
            for(int y=rect.y;y<rect.y+rect.h;y++)for(int x=rect.x;x<rect.x+rect.w;x++){
                int rr=-1,cc=-1;assert(g.hit(x,y,rows,rr,cc)&&rr==row&&cc==col);
            }
            int rr=-1,cc=-1;assert(!g.hit(rect.x+rect.w,rect.y,rows,rr,cc));
        }
    }
    assert(g.caret(6,4)==0&&g.caret(6+21,4)==1&&g.caret(6,27)==16);
    puts("PASS profile keyboard: all RU/EN letters, case, digits, UTF-8 deletion, byte limit, save/cancel separation");
}
