#pragma once
#include <string>
#include <vector>
#include <cstddef>
#include <algorithm>

// UTF-8 editing, independent of rendering. Only complete codepoints are removed.
struct ProfileKeyboard {
    enum Action { Character, Language, Shift, Space, Backspace, Clear, Save, Cancel };
    struct Key { std::string label; Action action; };
    std::string value;
    std::size_t cursor=0; // index of complete UTF-8 codepoint, not byte
    bool russian=false,upper=false;
    explicit ProfileKeyboard(std::string initial):value(initial) {
        cursor=split(value).size();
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
    void place(std::size_t index){cursor=std::min(index,split(value).size());}
    void move(int direction) {
        if(direction<0 && cursor) --cursor;
        else if(direction>0)place(cursor+1);
    }
    std::size_t byte_offset() const {
        const auto chars=split(value);
        std::size_t offset=0;
        for(std::size_t i=0;i<std::min(cursor,chars.size());++i)offset+=chars[i].size();
        return offset;
    }
    bool edit(const Key &key) {
        switch(key.action) {
            case Language:russian=!russian;return true;
            case Shift:upper=!upper;return true;
            case Backspace:{
                if(!cursor)return true;
                const auto end=byte_offset();--cursor;
                const auto start=byte_offset();
                value.erase(start,end-start);return true;
            }
            case Clear:value.clear();cursor=0;return true;
            case Character:case Space:{
                const std::string s=key.action==Space?" ":key.label;
                if(value.size()+s.size()>48)return false;
                value.insert(byte_offset(),s);cursor+=split(s).size();return true;
            }
            default:return false;
        }
    }
};

// Shared renderer/hit test geometry, local to the content rectangle.
struct ProfileKeyboardLayout {
    static constexpr int top=112,row_height=57,gap=3;
    struct Rect {int x,y,w,h;bool contains(int px,int py)const{return px>=x&&py>=y&&px<x+w&&py<y+h;}};
    int width,height;
    Rect key(int row,int col,int count)const {
        const int left=width*col/count,right=width*(col+1)/count;
        return {left,top+row*row_height,right-left-gap,row_height-gap};
    }
    bool hit(int x,int y,const std::vector<std::vector<ProfileKeyboard::Key>> &rows,int &row,int &col)const {
        if(x<0||x>=width||y<top||y>=height)return false;
        row=(y-top)/row_height;
        if(row<0||row>=static_cast<int>(rows.size()))return false;
        const int count=static_cast<int>(rows[row].size());
        for(col=0;col<count;++col)if(key(row,col,count).contains(x,y))return true;
        return false;
    }
    std::size_t caret(int x,int y)const {
        const int cell=std::max(1,(width-12)/16);
        const int line=std::clamp((y-4)/23,0,2);
        const int column=std::clamp((x-6+cell/2)/cell,0,16);
        return static_cast<std::size_t>(line*16+column);
    }
};
