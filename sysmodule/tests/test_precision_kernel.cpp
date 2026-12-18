// Future host regression. No Switch SDK required.
#include "../core/precision_math.h"
#include "../hid_mitm/gs_precision_calibration.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>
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
    // Hardware observation: ~13500 for the Astroneer cursor, not universal.
    for(unsigned shape=0;shape<2;shape++) {
        for(float v:{-0.49f,0.0f,0.49f}) {
            x=v;y=v;gs_p_compensate(&x,&y,13500,0,shape);assert(x==0&&y==0);
        }
        for(float v:{.5f,1.f,10.f,100.f,1000.f,10000.f,32767.f}) {
            x=v;y=0;gs_p_compensate(&x,&y,13500,0,shape);
            const float old=13500.f+(32767.f-13500.f)*v/32767.f;
            assert(std::abs(x-old)<.005f&&y==0);
            x=-v;y=0;gs_p_compensate(&x,&y,13500,0,shape);
            assert(std::abs(x+old)<.005f&&y==0);
        }
    }
    x=y=30000;gs_p_compensate(&x,&y,0,0,0);const float diagonal=x;
    x=y=30000;gs_p_compensate(&x,&y,0,0,1);assert(x==diagonal&&y==diagonal);
    // Sweep all postures across the previous discontinuity and compare
    // the adapted math with the actual pinned library implementation.
    for(unsigned mode=1;mode<=2;mode++) {
        float prev_x=0,prev_y=0;
        for(int i=0;i<=3600;i++) {
            const float a=i*GS_RAD_PER_DEG*.1f;
            const float gx=std::cos(a),gy=std::sin(a)*.6f,gz=std::sin(a)*.8f;
            const float wx=.12f,wy=-.2f,wz=.3f;
            float actual_x,actual_y,reference_x,reference_y;
            gs_p_orient(wx,wy,wz,gx,gy,gz,mode,&actual_x,&actual_y);
            if(mode==1)GamepadMotion::CalculatePlayerSpaceGyro(reference_y,reference_x,wx,wy,wz,gx,gy,gz);
            else GamepadMotion::CalculateWorldSpaceGyro(reference_y,reference_x,wx,wy,wz,gx,gy,gz);
            assert(std::abs(actual_x+reference_x)<.0001f&&std::abs(actual_y-reference_y)<.0001f);
            assert(std::isfinite(actual_x)&&std::isfinite(actual_y));
            if(i)assert(std::hypot(actual_x-prev_x,actual_y-prev_y)<.015f);
            prev_x=actual_x;prev_y=actual_y;
        }
    }
    float px,py;gs_p_orient(.1f,.2f,.3f,0,0,1,0,&px,&py);
    assert(px==.2f&&py==.1f);
    std::puts("PASS precision orientation: 7202 postures, pinned GamepadMotionHelpers reference");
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
    // 200 ms window must retain 400 half-millisecond samples.
    gs_p_reset(&f);
    for(uint64_t id=1;id<=400;id++) {
        x=id<=200?.01f:.03f;y=0;
        gs_p_filter_report(&f,(id+1)/2,id,.0005f,.2f,.08726646f,.04363323f,&x,&y);
    }
    assert(f.count==400&&std::abs(x-.02f)<1e-5f);
    x=.04f;y=.04f;gs_p_filter_report(&f,200,400,.0005f,.2f,.08726646f,.04363323f,&x,&y);
    assert(f.count==400&&std::abs(x-.02f)<1e-5f&&y==0);
    // Adaptive correction cannot change the component along gravity.
    const float proposed[3]={.04f,.02f,-.01f};
    const float old[3]={.001f,-.002f,.003f};
    const float g=1/std::sqrt(3.0f);
    gs_precision_bias_candidate(proposed,old,g,g,g,false,bias);
    assert(std::abs((bias[0]-old[0]+bias[1]-old[1]+bias[2]-old[2])*g)<1e-6f);
    gs_precision_bias_candidate(proposed,old,g,g,g,true,bias);
    for(unsigned i=0;i<3;i++)assert(bias[i]==proposed[i]);
    for(float deg:{.05f,.1f,.35f,.5f,1.f,2.f}) {
        const float yaw=deg*GS_RAD_PER_DEG;
        const float candidate[3]={0,0,yaw};
        gs_precision_bias_candidate(candidate,prior,0,0,1,false,bias);
        assert(std::abs(bias[2])<1e-7f);
    }
    GsPrecisionRequest request;
    request.start(100,false);assert(!request.manual&&!request.expired(10099)&&request.expired(10100));
    assert(request.initial(true,false)&&!request.initial(true,true)&&!request.initial(false,false));
    request.start(20000,true);assert(request.manual&&!request.expired(20001));
    // Full library integration: sustained yaw can be "still", but adaptive
    // acceptance may not subtract that unobservable component.
    calibration.reset();accepted=false;
    for(uint64_t t=5;t<=6000;t+=5) {
        if(calibration.observe(t,.005f,0,0,.5f*GS_RAD_PER_DEG,0,0,1,prior,false,true,bias,false,t)){
            accepted=true;break;
        }
    }
    assert(accepted&&std::abs(bias[2])<1e-7f);
    std::puts("PASS precision filter, unit conversion, compensation and guarded calibration");
}
