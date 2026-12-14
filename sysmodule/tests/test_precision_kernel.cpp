// Future host regression. No Switch SDK required.
#include "../core/precision_math.h"
#include "../hid_mitm/gs_precision_calibration.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
int main() {
    assert(std::abs(.25f*GS_TAU-1.57079632679f)<1e-6f);
    GsRateFilter f{};
    float x=.01f,y=0;
    gs_p_filter(&f,5,.005f,.02f,.08726646f,&x,&y);
    assert(std::abs(x-.01f)<1e-6f);
    x=.99f;y=.99f;
    gs_p_filter(&f,5,.005f,.02f,.08726646f,&x,&y);
    assert(f.count==1&&std::abs(x-.01f)<1e-6f&&y==0);
    for(unsigned i=2;i<=20;i++){
        x=i%2?.01f:-.01f;y=0;
        gs_p_filter(&f,i*5,.005f,.02f,.08726646f,&x,&y);
    }
    assert(std::abs(x)<1e-6f);
    x=.2f;y=-.1f;gs_p_filter(&f,105,.005f,.02f,.08726646f,&x,&y);
    assert(f.count==0&&std::abs(x-.2f)<1e-6f&&std::abs(y+.1f)<1e-6f);
    x=.001f;y=0;gs_p_filter(&f,200,.005f,.02f,.08726646f,&x,&y);
    assert(std::abs(x-.001f)<1e-6f&&f.count==1);
    x=.015f;y=0;gs_p_cutoff(&x,&y,.015f,.03f);assert(x==0&&y==0);
    x=.0225f;y=0;gs_p_cutoff(&x,&y,.015f,.03f);assert(std::abs(x-.01125f)<1e-6f);
    for(unsigned shape=0;shape<2;shape++){
        x=3000;y=1;gs_p_compensate(&x,&y,10000,0,shape);
        assert(std::abs(x/y-3000)<.01f&&y<5);
        x=-3000;y=-1;gs_p_compensate(&x,&y,10000,0,shape);
        assert(x<0&&y<0&&std::abs(x/y-3000)<.01f);
        x=0;y=0;gs_p_compensate(&x,&y,10000,0,shape);assert(x==0&&y==0);
        x=1e6f;y=1e6f;gs_p_compensate(&x,&y,10000,0,shape);
        assert(x<=32768&&y<=32768&&std::abs(x-y)<.001f);
    }
    GsPrecisionCalibration calibration;
    float bias[3]={0,0,0},prior[3]={0,0,0};
    bool accepted=false;
    for(uint64_t t=5;t<=6000;t+=5){
        if(calibration.observe(t,.005f,.002f,-.003f,.001f,0,0,1,prior,false,true,bias)){
            accepted=true;break;
        }
    }
    assert(accepted&&std::abs(bias[0]-.002f)<.0002f&&std::abs(bias[1]+.003f)<.0002f);
    for(uint64_t t=6005;t<=12000;t+=5)
        assert(!calibration.observe(t,.005f,.2f,0,0,0,0,1,prior,false,true,bias));
    for(uint64_t t=12005;t<=18000;t+=5)
        assert(!calibration.observe(t,.005f,.002f,0,0,0,0,1,prior,false,false,bias));
    std::puts("PASS precision filter, unit conversion, compensation and guarded calibration");
}
