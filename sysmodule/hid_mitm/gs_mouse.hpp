#pragma once
#include "shared.hpp"
#include <cstdint>
#include <cstddef>
#include <algorithm>

// Gyro rate is in milliradians/s. Retain fractional motion between frames.
// No absolute-angle integration and no stick anti-deadzone.
struct GsMouseMotion {
    int32_t x=640,y=360,dx=0,dy=0;
    double fx=0,fy=0;
    uint64_t last_ms=0;
    bool right=false,was_down=false,armed=false;
    void reset() {
        dx=dy=0;fx=fy=0;last_ms=0;right=was_down=armed=false;
    }
    void step(uint64_t now,int32_t vx,int32_t vy,uint32_t gain,bool down,bool toggle,bool valid) {
        dx=dy=0;
        if(!valid) {reset();return;}
        if(!armed) {
            if(!down)armed=true;
            was_down=down;right=false;
        } else {
            if(toggle) {if(down&&!was_down)right=!right;}
            else right=down;
            was_down=down;
        }
        if(last_ms && now>=last_ms && now-last_ms<=50) {
            const double scale=double(now-last_ms)*double(gain)/100000.0;
            fx+=vx*scale;fy+=vy*scale;
            dx=static_cast<int32_t>(fx);dy=static_cast<int32_t>(fy);
            fx-=dx;fy-=dy;
            x=std::clamp(x+dx,0,1279);y=std::clamp(y+dy,0,719);
        } else fx=fy=0;
        last_ms=now;
    }
};
// Only publish in the private game view, with monotonically increasing
// mouse samples and the upstream's atomic slot publication convention.
template<class Lifo,class State> void gs_mouse_append(Lifo &lifo,State state) {
    constexpr uint64_t capacity=sizeof(lifo.storage)/sizeof(lifo.storage[0]);
    auto &h=lifo.header;
    const uint64_t tail=h.tail<capacity?h.tail:0;
    const uint64_t previous=h.count?lifo.storage[tail].state.sampling_number:0;
    state.sampling_number=previous+1;
    const uint64_t next=(tail+1)%capacity;
    auto &slot=lifo.storage[next];
    gyro::publish_state(slot.sampling_number,&slot.state,&state,sizeof(state),
        offsetof(State,sampling_number),state.sampling_number,state.sampling_number<<1);
    __atomic_store_n(&h.buffer_count,capacity,__ATOMIC_RELEASE);
    __atomic_store_n(&h.tail,next,__ATOMIC_RELEASE);
    if(h.count<capacity-1)__atomic_store_n(&h.count,h.count+1,__ATOMIC_RELEASE);
}
