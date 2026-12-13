#pragma once
#include <cstdint>
#include <cmath>
struct GsAutoCalibration {
    bool pending=false;
    uint64_t last_done=0,last_sample=0,first=0;
    unsigned n=0;
    double sum[3]{};
    float bias[3]{},gravity=0;
    void clear_samples(){n=0;first=0;sum[0]=sum[1]=sum[2]=0;gravity=0;}
    void request(){if(!pending){pending=true;clear_samples();}}
    void cancel(){pending=false;clear_samples();last_sample=last_done=0;}
    bool due(uint64_t now) const {return !pending && (!last_done || (now>=last_done && now-last_done>=300000));}
    bool observe(uint64_t stamp,float x,float y,float z,float ax,float ay,float az) {
        if(!pending || !stamp || stamp==last_sample)return false;
        if(last_sample && (stamp<last_sample || stamp-last_sample>100))clear_samples();
        last_sample=stamp;
        const float vel=std::sqrt(x*x+y*y+z*z),acc=std::sqrt(ax*ax+ay*ay+az*az);
        if(!std::isfinite(vel)||!std::isfinite(acc)||vel>=0.035f||acc<0.15f||
           (n && std::fabs(acc-gravity)>gravity*0.08f)) {
            clear_samples();return false;
        }
        if(!n){first=stamp;gravity=acc;}
        sum[0]+=x;sum[1]+=y;sum[2]+=z;++n;
        if(n<32 || stamp-first<250)return false;
        for(unsigned i=0;i<3;i++)bias[i]=float(sum[i]/n);
        pending=false;last_done=stamp;clear_samples();return true;
    }
};
