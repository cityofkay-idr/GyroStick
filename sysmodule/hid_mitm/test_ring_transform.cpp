// Host-only test of injected right-stick data in a private NPAD-like ring.
// Uses the actual gyro::mirror_ring implementation after deterministic patching.
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "ring.hpp"
#include "gs_stick_target.hpp"

struct Pad {
    uint64_t sampling_number;
    uint64_t buttons;
    struct Stick { int32_t x,y; } analog_stick_l,analog_stick_r;
    uint32_t attributes, padding;
};
struct Entry { uint64_t guard; Pad state; };
struct Ring { gyro::Header header; Entry storage[4]; };
static_assert(sizeof(Ring)==sizeof(gyro::Header)+4*sizeof(Entry));

struct Patch {bool left;int32_t x,y;};
static void patch(void *ptr,void *ctx) {
    auto &state=*static_cast<Pad *>(ptr);
    const auto &p=*static_cast<Patch *>(ctx);
    gs_apply_stick_delta(state,p.left,p.x,p.y);
}

int main() {
    Ring real{};
    real.header.buffer_count=4;
    real.header.tail=0;
    real.header.count=1;
    real.storage[0].guard=2;
    real.storage[0].state={1,0x55AA55AA,{100,200},{0,300},1,0};
    const Ring original=real;
    Ring fake{};
    alignas(8) unsigned char scratch[sizeof(Ring)]{};
    gyro::RingLayout layout={
        0,sizeof(Ring),4,sizeof(Entry),offsetof(Entry,state),offsetof(Pad,sampling_number)
    };
    Patch offset{false,16000,0};
    gyro::RingResult result{};

    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch,&offset));
    assert(fake.header.count==1);
    assert(fake.storage[fake.header.tail].state.analog_stick_r.x==16000);
    assert(fake.storage[fake.header.tail].state.analog_stick_r.y==300);
    assert(fake.storage[fake.header.tail].state.buttons==0x55AA55AA);
    assert(fake.storage[fake.header.tail].state.analog_stick_l.x==100);
    assert(fake.storage[fake.header.tail].state.analog_stick_l.y==200);
    assert(fake.storage[fake.header.tail].state.sampling_number==1);
    assert(std::memcmp(&real,&original,sizeof(real))==0); // native untouched

    // Disable without clearing the published ring: a repeated native sample
    // is not republished and cannot replay its buttons.
    const Ring before_transition=fake;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch)));
    assert(std::memcmp(&fake,&before_transition,sizeof(fake))==0);
    assert(std::memcmp(&real,&original,sizeof(real))==0);

    // New native sample restores the physical stick and releases every button.
    real.header.tail=1; real.header.count=2;
    real.storage[1].guard=4;
    real.storage[1].state={2,0,{100,200},{12,34},1,0};
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch)));
    assert(fake.header.count==2);
    assert(fake.storage[fake.header.tail].state.sampling_number==2);
    assert(fake.storage[fake.header.tail].state.buttons==0);
    assert(fake.storage[fake.header.tail].state.analog_stick_r.x==12);
    assert(fake.storage[(fake.header.tail+3)%4].state.buttons==0x55AA55AA);

    // Re-enable on a new sample, with Plus and Minus bit positions set.
    real.header.tail=2; real.header.count=3;
    real.storage[2].guard=6;
    real.storage[2].state={3,(1ULL<<10)|(1ULL<<11),{-100,500},{100,200},1,0};
    const Ring native_before=real;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch,&offset));
    assert(fake.header.count==3);
    Pad expected=real.storage[2].state;
    expected.analog_stick_r.x+=offset.x;
    assert(std::memcmp(&fake.storage[fake.header.tail].state,&expected,sizeof(Pad))==0);
    assert(std::memcmp(&real,&native_before,sizeof(real))==0);

    // Switch to left without replaying the existing sample. Next sample
    // must restore RS and modify only LS, including saturation and both axes.
    offset={true,40000,-40000};
    const Ring before_switch=fake;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch,&offset));
    assert(std::memcmp(&fake,&before_switch,sizeof(fake))==0);
    real.header.tail=3; real.header.count=4;
    real.storage[3].guard=8;
    real.storage[3].state={4,0xFFFFFFFFFFFFFFFFULL,{-100,500},{100,200},1,0};
    const Ring before_left=real;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch,&offset));
    expected=real.storage[3].state;
    expected.analog_stick_l={32767,-32767};
    assert(std::memcmp(&fake.storage[fake.header.tail].state,&expected,sizeof(Pad))==0);
    assert(std::memcmp(&real,&before_left,sizeof(real))==0);
    assert(gs_selected_stick(expected,false).x==100);
    assert(gs_selected_stick(expected,true).x==32767);

    // Invalid/in-progress native writer guard never becomes an injected sample.
    real.storage[3].guard=9;
    const Ring before_invalid=fake;
    assert(!gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch)));
    assert(std::memcmp(&fake,&before_invalid,sizeof(fake))==0);
    std::puts("PASS ring: original button sequence, no transition replay, selected stick only, guard");
}
