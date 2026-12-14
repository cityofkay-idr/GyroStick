#pragma once
#include <cstdint>
// Shared by device code and host regression tests.
template<class Pad> auto &gs_selected_stick(Pad &pad,bool left) {
    return left?pad.analog_stick_l:pad.analog_stick_r;
}
inline int32_t gs_target_clamp(int64_t x) {
    return static_cast<int32_t>(x>32767?32767:x<(-32767)?(-32767):x);
}
template<class Pad> void gs_apply_stick_delta(Pad &pad,bool left,int32_t dx,int32_t dy) {
    auto &stick=gs_selected_stick(pad,left);
    stick.x=gs_target_clamp(static_cast<int64_t>(stick.x)+dx);
    stick.y=gs_target_clamp(static_cast<int64_t>(stick.y)+dy);
}

// Absolute output for exclusive stick/gyro ownership. Leave all other
// buttons, stick and sample metadata untouched.
template<class Pad> void gs_apply_stick_absolute(Pad &pad,bool left,int32_t x,int32_t y) {
    auto &stick=gs_selected_stick(pad,left);
    stick.x=gs_target_clamp(x);stick.y=gs_target_clamp(y);
}
