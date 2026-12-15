// Host-only test of injected right-stick data in a private NPAD-like ring.
// Uses the actual gyro::mirror_ring implementation after deterministic patching.
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "ring.hpp"
#include "gs_stick_target.hpp"
#include "gs_mouse.hpp"
#include "gs_auto_calibration.hpp"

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

static void patch_absolute(void *ptr,void *ctx) {
    auto &state=*static_cast<Pad *>(ptr);
    const auto &p=*static_cast<Patch *>(ctx);
    gs_apply_stick_absolute(state,p.left,p.x,p.y);
}

struct Mouse {
    uint64_t sampling_number;
    int32_t x,y,delta_x,delta_y,wheel_delta_x,wheel_delta_y;
    uint32_t buttons,attributes;
};
struct MouseEntry {uint64_t sampling_number;Mouse state;};
struct MouseRing {gyro::Header header;MouseEntry storage[17];};
static void test_mouse() {
    GsMouseMotion m;
    m.step(100,0,0,100,true,false,true);assert(!m.right);
    m.step(105,0,0,100,false,false,true);assert(!m.right);
    m.step(110,1000,-500,100,true,false,true);
    assert(m.right && m.dx==90 && m.dy==-45 && m.x==730 && m.y==315);
    m.step(115,1000,-500,100,false,false,true);
    assert(!m.right && m.dx==90 && m.dy==-45);
    m.reset();
    m.step(200,0,0,100,false,true,true);
    m.step(205,0,0,100,true,true,true);assert(m.right);
    m.step(210,0,0,100,true,true,true);assert(m.right);
    m.step(215,0,0,100,false,true,true);assert(m.right);
    m.step(220,0,0,100,true,true,true);assert(!m.right);
    m.step(225,0,0,100,false,true,true);
    m.step(230,0,0,100,true,true,true);assert(m.right);
    m.step(235,1000,1000,100,true,true,false);
    assert(!m.right && m.dx==0 && m.dy==0);
    m.step(240,0,0,100,true,true,true);assert(!m.right);
    m.step(245,0,0,100,false,true,true);
    m.step(250,0,0,100,true,true,true);assert(m.right);
    m.step(400,1000,1000,400,false,true,true);assert(m.dx==0 && m.dy==0);
    m.x=1278;m.y=1;
    m.step(405,1000,-1000,400,false,true,true);
    assert(m.x==1279 && m.y==0 && m.dx==360 && m.dy==-360);
    m.reset();m.step(500,0,0,400,false,false,true,true);assert(!m.left);
    m.step(505,0,0,400,false,false,true,false);assert(!m.left);
    m.step(510,1000,-1000,400,true,false,true,true);assert(m.left&&m.right&&m.dx==360&&m.dy==-360);
    m.step(515,0,0,400,false,false,true,true);assert(m.left&&!m.right&&m.dx==0&&m.dy==0);
    m.step(520,0,0,400,false,false,false,true);assert(!m.left&&!m.right);
    m.reset();m.step(600,1,-1,25,false,false,true);
    int dx=0,dy=0;for(uint64_t stamp=605;stamp<=1600;stamp+=5){m.step(stamp,1,-1,25,false,false,true);dx+=m.dx;dy+=m.dy;}
    assert(dx==4&&dy==-4);
    std::puts("PASS mouse gain: 400 percent max with preserved range, fractional slow movement, independent buttons");

    MouseRing ring{},copy{};
    ring.header.buffer_count=17;ring.header.count=1;ring.header.tail=0;
    ring.storage[0].sampling_number=2;
    ring.storage[0].state={1,645,358,5,-2,0,0,2,2};
    alignas(8) unsigned char scratch[sizeof(MouseRing)]{};
    gyro::RingLayout layout={0,sizeof(MouseRing),17,sizeof(MouseEntry),offsetof(MouseEntry,state),offsetof(Mouse,sampling_number)};
    assert(gyro::mirror_ring(&copy,&ring,layout,scratch,sizeof(scratch)));
    assert(std::memcmp(&copy.storage[copy.header.tail].state,&ring.storage[0].state,sizeof(Mouse))==0);
    const MouseRing before=copy;
    assert(gyro::mirror_ring(&copy,&ring,layout,scratch,sizeof(scratch)));
    assert(std::memcmp(&copy,&before,sizeof(copy))==0);
    ring.header.tail=1;ring.header.count=2;
    ring.storage[1].sampling_number=4;
    ring.storage[1].state={2,645,358,0,0,0,0,0,2};
    assert(gyro::mirror_ring(&copy,&ring,layout,scratch,sizeof(scratch)));
    assert(copy.storage[copy.header.tail].state.buttons==0);
    assert(copy.storage[copy.header.tail].state.delta_x==0);
    GsMouseMotion clutch;
    clutch.step(100,0,0,100,false,false,true,false);
    clutch.step(105,1000,-1000,100,true,false,true,true,true);
    const auto cx=clutch.x,cy=clutch.y;
    assert(clutch.clutched&&clutch.left&&clutch.right&&clutch.dx==0&&clutch.dy==0);
    clutch.step(110,2000,-2000,100,false,false,true,false,true);
    assert(clutch.x==cx&&clutch.y==cy&&!clutch.left&&!clutch.right&&clutch.fx==0&&clutch.fy==0);
    clutch.step(115,2000,-2000,100,false,false,true,false,false);
    assert(!clutch.clutched&&clutch.x==cx&&clutch.y==cy&&clutch.dx==0);
    clutch.step(120,1000,0,100,false,false,true,false,false);
    assert(clutch.dx>0&&clutch.dy==0&&clutch.x>cx);
    clutch.reset();assert(!clutch.clutched);
    std::puts("PASS mouse clutch: hold, click independence, no position jump, resume and reset");
    std::puts("PASS mouse: fractional motion, hold/toggle, release, native HID pass-through");

}

static void test_auto_calibration() {
    GsAutoCalibration a;
    assert(a.due(100));a.request();
    for(uint64_t t=100;t<400;t+=10)assert(!a.observe(t,.006f,0,0,0,0,9.8f));
    assert(!a.observe(400,.2f,0,0,0,0,9.8f));assert(a.n==0&&a.pending);
    for(uint64_t t=410;t<720;t+=10)assert(!a.observe(t,.006f,0,0,0,0,9.8f));
    assert(a.observe(720,.006f,0,0,0,0,9.8f));
    assert(std::fabs(a.bias[0]-.006f)<.00001f);
    assert(!a.due(300719)&&a.due(300720));a.request();
    assert(!a.observe(300730,.2f,0,0,0,0,9.8f));
    assert(a.pending&&std::fabs(a.bias[0]-.006f)<.00001f);
    a.cancel();assert(!a.pending&&a.due(300740));
    std::puts("PASS auto calibration: stillness, motion rejection, five minutes, preserved bias");
}
struct MockMouseApi {
    uint32_t open_result=0,set_result=0,unset_result=0;
    unsigned opens=0,sets=0,unsets=0,closes=0,neutrals=0;
    bool right=false;
    uint32_t open(){++opens;return open_result;}
    uint32_t set(const GsMouseMotion &m){++sets;if(!set_result)right=m.right;return set_result;}
    void neutral(){++neutrals;right=false;}
    uint32_t unset(){++unsets;return unset_result;}
    void close(){++closes;}
};
static void test_mouse_transport() {
    MockMouseApi api;GsMouseTransport tr;GsMouseMotion m;m.right=true;
    api.open_result=17;assert(!tr.send(api,100,m));assert(tr.result==17&&!tr.opened);
    assert(!tr.send(api,500,m)&&api.opens==1);
    api.open_result=0;assert(tr.send(api,1100,m));assert(tr.published&&api.right);
    api.set_result=37;assert(!tr.send(api,1110,m));
    assert(tr.result==37&&!tr.opened&&!api.right&&api.closes==1&&api.unsets==1);
    api.set_result=0;assert(tr.send(api,2110,m));
    api.unset_result=42;assert(!tr.release(api));
    assert(tr.opened&&tr.published&&tr.result==42&&!api.right);
    api.unset_result=0;assert(tr.release(api));assert(!tr.opened&&!tr.published&&api.closes==2);
    std::puts("PASS Mouse AutoPilot transport: initialization failure, retry, set failure, release and unset retry");
}
int main() {
    test_mouse();test_auto_calibration();test_mouse_transport();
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

    // Absolute ownership: physical axes may change after the calculation
    // snapshot. A zero command is also an override, not a no-op.
    offset={false,0,0};
    real.header.tail=0;
    real.storage[0].guard=10;
    real.storage[0].state={5,0x55AA,{123,456},{-900,800},1,0};
    const Ring before_absolute=real;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch_absolute,&offset));
    expected=real.storage[0].state;
    expected.analog_stick_r={0,0};
    assert(std::memcmp(&fake.storage[fake.header.tail].state,&expected,sizeof(Pad))==0);
    assert(std::memcmp(&real,&before_absolute,sizeof(real))==0);
    // An existing record remains immutable even after a new command.
    const Ring old_absolute=fake;
    offset={false,12000,-42};
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),
            nullptr,nullptr,&result,patch_absolute,&offset));
    assert(std::memcmp(&old_absolute,&fake,sizeof(fake))==0);

    // A raced newest sequence must leave the existing game ring unchanged.
    real.header.tail=1;real.storage[1].guard=12;
    real.storage[1].state={6,0x55AA,{123,456},{-900,800},1,0};
    uint64_t requested=5;
    const Ring before_race=fake;
    unsigned published_count=0;
    auto record=[](void *state,void *context){
        const auto &p=*static_cast<Pad *>(state);
        assert(p.sampling_number==6&&p.analog_stick_r.x==12000);
        ++*static_cast<unsigned *>(context);
    };
    assert(!gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),nullptr,nullptr,&result,
        patch_absolute,&offset,record,&published_count,&requested));
    assert(result==gyro::RingResult::Changed&&published_count==0&&std::memcmp(&before_race,&fake,sizeof(fake))==0);
    requested=6;
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),nullptr,nullptr,&result,
        patch_absolute,&offset,record,&published_count,&requested));
    assert(published_count==1&&fake.storage[fake.header.tail].state.sampling_number==6);
    assert(gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch),nullptr,nullptr,&result,
        patch_absolute,&offset,record,&published_count,&requested));
    assert(published_count==1);
    // Invalid/in-progress native writer guard never becomes an injected sample.
    real.storage[1].guard=13;
    const Ring before_invalid=fake;
    assert(!gyro::mirror_ring(&fake,&real,layout,scratch,sizeof(scratch)));
    assert(std::memcmp(&fake,&before_invalid,sizeof(fake))==0);
    std::puts("PASS ring: original button sequence, no transition replay, selected stick only, guard");
}
