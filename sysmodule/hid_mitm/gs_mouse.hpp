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
    bool right=false,left=false,was_down=false,armed=false,left_armed=false,clutched=false;
    void reset() {
        dx=dy=0;fx=fy=0;last_ms=0;right=left=was_down=armed=left_armed=clutched=false;
    }
    void step(uint64_t now,int32_t vx,int32_t vy,uint32_t gain,bool down,bool toggle,bool valid,bool left_down=false,bool clutch=false) {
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
        // LMB always follows the physical button; require release after reset.
        if(!left_armed && !left_down)left_armed=true;
        left=left_armed && left_down;
        // Keep connection and clicks alive; discard fractional and elapsed motion.
        if(clutch || clutched) {fx=fy=0;last_ms=now;clutched=clutch;return;}
        if(last_ms && now>=last_ms && now-last_ms<=50) {
            const double scale=18.0*double(now-last_ms)*double(gain)/100000.0;
            fx+=vx*scale;fy+=vy*scale;
            dx=static_cast<int32_t>(fx);dy=static_cast<int32_t>(fy);
            fx-=dx;fy-=dy;
            x=std::clamp(x+dx,0,1279);y=std::clamp(y+dy,0,719);
        } else fx=fy=0;
        last_ms=now;
    }
};
// Transport lifetime is independent of motion. Test the exact same state
// machine with a mock IPC backend on the host and hiddbg on Switch.
struct GsMouseTransport {
    bool opened=false,published=false;
    uint64_t retry_ms=0;
    uint32_t result=0;
    template<class Api> bool release(Api &api) {
        if(opened && published) {
            // A failed unset must not discard ownership or the service handle.
            api.neutral();
            result=api.unset();
            if(result)return false;
            published=false;
        }
        if(opened){api.close();opened=false;}
        retry_ms=0;return true;
    }
    template<class Api> bool send(Api &api,uint64_t now,const GsMouseMotion &m) {
        if(retry_ms && now>=retry_ms && now-retry_ms<1000)return false;
        if(!opened) {
            result=api.open();
            if(result){retry_ms=now;return false;}
            opened=true;
        }
        result=api.set(m);
        if(result){
            const uint32_t failed=result;
            release(api);
            result=failed;retry_ms=now;return false;
        }
        published=true;retry_ms=0;return true;
    }
};
