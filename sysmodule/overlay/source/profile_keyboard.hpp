#pragma once
#include <string>
#include <vector>
#include <cstddef>

// UTF-8 editing, independent of rendering. Only complete codepoints are removed.
struct ProfileKeyboard {
    enum Action { Character, Language, Shift, Space, Backspace, Clear, Save, Cancel };
    struct Key { std::string label; Action action; };
    std::string value;
    bool russian=false,upper=false;
    explicit ProfileKeyboard(std::string initial):value(initial) {
        for(unsigned char c:value)if(c>=0xC0){russian=true;break;}
    }
    static std::vector<std::string> split(const std::string &s) {
        std::vector<std::string> out;
        for(std::size_t i=0;i<s.size();) {
            std::size_t j=i+1;
            while(j<s.size() && (static_cast<unsigned char>(s[j])&0xC0)==0x80)++j;
            out.push_back(s.substr(i,j-i));i=j;
        }
        return out;
    }
    std::vector<std::vector<Key>> rows() const {
        std::vector<std::vector<Key>> r;
        const std::string digits="1234567890";
        const std::string a=russian?(upper?"ЙЦУКЕНГШЩЗХ":"йцукенгшщзх"):(upper?"QWERTYUIOP":"qwertyuiop");
        const std::string b=russian?(upper?"ФЫВАПРОЛДЖЭ":"фывапролджэ"):(upper?"ASDFGHJKL":"asdfghjkl");
        const std::string c=russian?(upper?"ЯЧСМИТЬБЮЪЁ":"ячсмитьбюъё"):(upper?"ZXCVBNM-_":"zxcvbnm-_");
        for(const auto &s:{digits,a,b,c}) {
            std::vector<Key> row;
            for(const auto &letter:split(s))row.push_back({letter,Character});
            r.push_back(row);
        }
        r.push_back({{russian?"EN":"RU",Language},{"Aa",Shift},{"Пробел",Space},{"⌫",Backspace},{"Очист.",Clear}});
        r.push_back({{"Сохранить",Save},{"Отмена",Cancel}});
        return r;
    }
    bool edit(const Key &key) {
        switch(key.action) {
            case Language:russian=!russian;return true;
            case Shift:upper=!upper;return true;
            case Backspace:{
                if(value.empty())return true;
                std::size_t i=value.size()-1;
                while(i && (static_cast<unsigned char>(value[i])&0xC0)==0x80)--i;
                value.erase(i);return true;
            }
            case Clear:value.clear();return true;
            case Character:case Space:{
                const std::string s=key.action==Space?" ":key.label;
                if(value.size()+s.size()>48)return false;
                value+=s;return true;
            }
            default:return false;
        }
    }
};
