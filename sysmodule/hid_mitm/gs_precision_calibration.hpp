#pragma once
#include "GamepadMotion.hpp"
#include <cstdint>
#include <cmath>

// GamepadMotionHelpers v10, pinned MIT dependency. The scheduler in
// gs_auto_calibration.hpp still controls requests; this object owns only
// a candidate, never the live bias until a stillness window is accepted.
// Do not copy: upstream AutoCalibration holds pointers to these members.
// Adaptive startup estimates only the gravity-observable plane; manual
// calibration explicitly assumes the user has placed the device at rest.
inline void gs_precision_bias_candidate(const float candidate[3],const float prior[3],
                                        float ax,float ay,float az,bool manual,float out[3]) {
    const float g2=ax*ax+ay*ay+az*az;
    if(manual){for(unsigned k=0;k<3;k++)out[k]=candidate[k];return;}
    if(!std::isfinite(g2)||g2<0.81f||g2>1.21f){for(unsigned k=0;k<3;k++)out[k]=prior[k];return;}
    const float delta[3]={candidate[0]-prior[0],candidate[1]-prior[1],candidate[2]-prior[2]};
    const float parallel=(delta[0]*ax+delta[1]*ay+delta[2]*az)/g2;
    out[0]=candidate[0]-parallel*ax;
    out[1]=candidate[1]-parallel*ay;
    out[2]=candidate[2]-parallel*az;
}

// A bounded, one-shot adaptive startup window, never a periodic timer.
struct GsPrecisionRequest {
    bool manual=false;
    uint64_t started=0;
    void start(uint64_t now,bool explicit_request){started=now;manual=explicit_request;}
    bool expired(uint64_t now) const {return now<started || now-started>=10000;}
    bool initial(bool enabled,bool calibrated) const {return enabled&&!calibrated;}
};
class GsPrecisionCalibration {
    GamepadMotionSettings settings{};
    GamepadMotionHelpers::GyroCalibration data{};
    GamepadMotionHelpers::AutoCalibration calibration{};
    uint64_t last=0,last_report=0;
    bool running=false;
public:
    GsPrecisionCalibration() {
        calibration.SetSettings(&settings);
        calibration.SetCalibrationData(&data);
    }
    GsPrecisionCalibration(const GsPrecisionCalibration&)=delete;
    GsPrecisionCalibration& operator=(const GsPrecisionCalibration&)=delete;
    void reset() {
        calibration.Reset();data={};last=last_report=0;running=false;
    }
    bool observe(uint64_t stamp,float dt,float x,float y,float z,
                 float ax,float ay,float az,const float old_bias[3],
                 bool already_calibrated,bool allowed,float bias[3],bool manual=true,uint64_t report_id=0) {
        if(!allowed){reset();return false;}
        const uint64_t key=report_id?report_id:stamp;
        if(last_report==key&&running)return false;
        constexpr float rad_to_deg=57.29577951308232f;
        constexpr float deg_to_rad=0.0174532925199432958f;
        const float rx=x-old_bias[0],ry=y-old_bias[1],rz=z-old_bias[2];
        const float rate=std::sqrt(rx*rx+ry*ry+rz*rz)*rad_to_deg;
        const float acc=std::sqrt(ax*ax+ay*ay+az*az);
        // A gyro+accelerometer cannot distinguish constant yaw from bias.
        // Conservative magnitude guard and no calibration while using ZL/ST.
        if(!std::isfinite(rate)||!std::isfinite(acc)||
           acc<0.90f||acc>1.10f||rate>((already_calibrated&&!manual)?0.35f:2.0f)||
           !std::isfinite(dt)||dt<=0||dt>0.05f){
            reset();return false;
        }
        if(running && (key<last_report || stamp<last || stamp-last>50))reset();
        if(!running) {
            data={old_bias[0]*rad_to_deg,old_bias[1]*rad_to_deg,
                  old_bias[2]*rad_to_deg,1.0f,1};
            calibration.Reset();
            running=true;
        }
        last=stamp;last_report=key;
        // Upstream algorithm expects deg/s and g, uses a 2 s stillness window
        // and accumulates confidence before accepting. No sensor fusion yaw guess.
        const bool changed=calibration.AddSampleStillness(
            {x*rad_to_deg,y*rad_to_deg,z*rad_to_deg},{ax,ay,az},dt,false);
        if(!changed||calibration.Confidence<0.95f||data.NumSamples<=0)return false;
        const float inv=deg_to_rad/data.NumSamples;
        const float candidate[3]={data.X*inv,data.Y*inv,data.Z*inv};
        if(!std::isfinite(candidate[0])||!std::isfinite(candidate[1])||!std::isfinite(candidate[2])){
            reset();return false;
        }
        gs_precision_bias_candidate(candidate,old_bias,ax,ay,az,manual,bias);
        reset();return true;
    }
};
