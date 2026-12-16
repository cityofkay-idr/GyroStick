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
    puts("PASS profile keyboard: all RU/EN letters, case, digits, UTF-8 deletion, byte limit, save/cancel separation");
}
