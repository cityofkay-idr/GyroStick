#!/usr/bin/env python3
"""Deterministic GPLv3 derivative of pinned console-gyro-bridge.

This is a *right-stick IPC/LIFO interception proof*, not a ready-to-install
gyro aiming module. Refuses to patch if upstream changes unexpectedly.
Generated patched source is provided with GitHub Actions artifacts.
"""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: patch_upstream.py <checked-out-console-gyro-bridge>")
root = Path(sys.argv[1]).resolve()

def replace(rel, old, new):
    p = root / rel
    text = p.read_text()
    n = text.count(old)
    if n != 1:
        raise SystemExit(f"STOP: {rel}: expected 1 anchor, found {n}")
    p.write_text(text.replace(old, new, 1))

def replace_between(rel, begin, end, replacement):
    p = root / rel
    text = p.read_text()
    if text.count(begin) != 1 or text.count(end) != 1:
        raise SystemExit(f"STOP: {rel}: exact function anchors missing/ambiguous")
    start = text.index(begin)
    finish = text.index(end, start)
    p.write_text(text[:start] + replacement + "\n" + text[finish:])

# Independent title identifier. Never reuse Console Gyro Bridge's ID.
identifier = "0x4200000047595354" # "GYST"
p = root / "bridge.json"
rest = p.read_text()
if rest.count("0x4200000000475952") != 3:
    raise SystemExit("STOP: bridge.json: expected exactly 3 title IDs")
p.write_text(rest.replace("0x4200000000475952", identifier))
replace("bridge.json", '"name": "console-gyro"', '"name": "gyrostick-mitm"')
replace("source/motion.hpp", "0x4200000000475952ULL", identifier + "ULL")

# Boot only when Atmosphère's module flag is installed.
# No config files or one-shot authorization.
replace("source/runtime.cpp", "#include <sys/stat.h>", "")
replace("source/runtime.cpp",
"""    struct stat st{};
    const bool disabled=stat("/config/console-gyro-bridge/disabled",&st)==0;
    fsdevUnmountAll();
    fsExit();
    if(!disabled && R_SUCCEEDED(syscon::hid::mitm::Initialize()))""",
"""    fsdevUnmountAll();
    fsExit();
    if(R_SUCCEEDED(syscon::hid::mitm::Initialize()))""")

# Publish modified scratch records with original atomic guard semantics.
replace("source/ring.hpp",
"""                 void (*after_header)(void *)=nullptr,void *context=nullptr,RingResult *result=nullptr);""",
"""                 void (*after_header)(void *)=nullptr,void *context=nullptr,RingResult *result=nullptr,
                 void (*transform_state)(void *,void *)=nullptr,void *transform_ctx=nullptr);""")
replace("source/ring.cpp",
"""void *context,RingResult *result) {""",
"""void *context,RingResult *result,void (*transform_state)(void *,void *),void *transform_ctx) {""")
replace("source/ring.cpp",
"""        if(before!=__atomic_load_n(guard,__ATOMIC_RELAXED)) return reject(RingResult::Changed);
        if (j==0) {""",
"""        if(before!=__atomic_load_n(guard,__ATOMIC_RELAXED)) return reject(RingResult::Changed);
        // Transform the validated private scratch copy, NOT Nintendo HID memory.
        // The original atomic publish_state then writes it coherently.
        if(transform_state) transform_state(copy+offset+l.state_offset,transform_ctx);
        if (j==0) {""")

replace("source/bridge.cpp", '#include "ring.hpp"',
'''#include "ring.hpp"
extern "C" {
#include "gyrostick_pulse.h"
}
''')

# Motion-only helpers are retained from upstream for provenance, but the
# stick-only experiment deliberately does not invoke them.
replace("source/bridge.cpp",
        "gyro::Lifo &motion_lifo() {",
        "[[maybe_unused]] gyro::Lifo &motion_lifo() {")
replace("source/bridge.cpp",
'''bool sensor_poisoned=false; // serialized by the manager together with sensor I/O''',
'''bool sensor_poisoned=false; // serialized by the manager together with sensor I/O
GyroStickPulse gs_pulse{};
bool gs_patch_enabled=false;
constexpr s32 GS_PROBE_X=16000; // 49% of full stick scale, finite impulses.
constexpr u64 GS_TRIGGER_COMBO=HidNpadButton_ZL|HidNpadButton_ZR|HidNpadButton_X;
static s32 gs_clamp(s64 x) {
    return static_cast<s32>(x>32767?32767:x<(-32767)?(-32767):x);
}
void gs_patch_state(void *state,void *) {
    auto *pad=static_cast<HidNpadCommonState *>(state);
    if(!(pad->attributes&HidNpadAttribute_IsConnected)) return;
    pad->analog_stick_r.x=gs_clamp(static_cast<s64>(pad->analog_stick_r.x)+GS_PROBE_X);
    // No changes to buttons, left stick, Y, attributes or sampling number.
}
bool gs_target_ring(size_t offset) {
    constexpr size_t base=offsetof(HidSharedMemory,npad);
    constexpr size_t stride=sizeof(HidNpadSharedMemoryEntry);
    constexpr size_t npad=offsetof(HidNpadSharedMemoryEntry,internal_state);
    return offset==base+8*stride+npad+offsetof(HidNpadInternalState,handheld_lifo) ||
           offset==base+0*stride+npad+offsetof(HidNpadInternalState,joy_dual_lifo) ||
           offset==base+0*stride+npad+offsetof(HidNpadInternalState,full_key_lifo);
}
''')

replace("source/bridge.cpp",
'''void mirror_view(const HidSharedMemory *real,bool keep_motion=false) {''',
'''void mirror_view(const HidSharedMemory *real,bool keep_motion=false,
                 bool inject=false,bool transition=false) {''')

replace("source/bridge.cpp",
'''            if (__atomic_load_n(&from.count,__ATOMIC_ACQUIRE) || to.count || to.buffer_count!=r.capacity)
                gyro::mirror_ring(dest+r.offset,source+r.offset,r,ring_scratch,sizeof(ring_scratch));''',
'''            const bool target=gs_target_ring(r.offset);
            if(target && transition) {
                // Force safe re-publication on BOTH enable and disable, even if
                // the real LIFO's last sample number has not advanced.
                auto *reset=const_cast<HidCommonLifoHeader *>(&to);
                __atomic_store_n(&reset->count,0,__ATOMIC_RELEASE);
            }
            if (__atomic_load_n(&from.count,__ATOMIC_ACQUIRE) || to.count || to.buffer_count!=r.capacity)
                gyro::mirror_ring(dest+r.offset,source+r.offset,r,ring_scratch,sizeof(ring_scratch),
                    nullptr,nullptr,nullptr,
                    (inject && target) ? gs_patch_state : nullptr,nullptr);''')

# Read physical buttons from ORIGINAL HID view, not our patched private copy.
replace("source/bridge.cpp",
'''bool active_handheld(const HidSharedMemory *real,u64 now,u64 &last_connected_read) {''',
'''u64 gs_real_buttons(const HidSharedMemory *real) {
    u64 buttons=0;
    for(size_t slot=0;slot<9;slot++) {
        const auto &pad=real->npad.entries[slot].internal_state;
        const HidNpadCommonLifo *rings[]={
            &pad.handheld_lifo,&pad.joy_dual_lifo,&pad.full_key_lifo,
            &pad.joy_left_lifo,&pad.joy_right_lifo
        };
        for(const auto *ring:rings) {
            HidNpadCommonState sample{};
            if(read_latest(*ring,sample) &&
                (sample.attributes&HidNpadAttribute_IsConnected))
                buttons|=sample.buttons;
        }
    }
    return buttons;
}
[[maybe_unused]] bool active_handheld(const HidSharedMemory *real,u64 now,u64 &last_connected_read) {''')

# Explicitly disable old Console Gyro Bridge motion fallback for this experiment.
# Only original game HID requests will run, forwarded normally.
replace_between("source/bridge.cpp",
"bool HidSharedMemoryEntry::MotionCommand(u64 pid,u32 cmd,const void *data,size_t size,Result native_rc,MotionReply &reply) {",
"bool HidSharedMemoryEntry::MatchesConsoleCommand(",
'''bool HidSharedMemoryEntry::MotionCommand(u64, u32, const void *, size_t, Result, MotionReply &) {
    return false; // Transparent forwarding of all original motion IPC commands.
}''')
replace_between("source/bridge.cpp",
"bool HidSharedMemoryEntry::MatchesConsoleCommand(u64 pid,u32 cmd,u64 aruid) const {",
"bool HidSharedMemoryEntry::BeforeConsoleCommand(",
'''bool HidSharedMemoryEntry::MatchesConsoleCommand(u64,u32,u64) const {
    return false; // Do not intercept console sensor setup in the stick-only probe.
}''')
replace_between("source/bridge.cpp",
"void HidSharedMemoryEntry::Tick() {",
"HidSharedMemoryManager &HidSharedMemoryManager::GetHidSharedMemoryManager()",
'''void HidSharedMemoryEntry::Tick() {
    const auto *real=static_cast<const HidSharedMemory *>(shmemGetAddr(&real_));
    const u64 now=now_ns()/1000000ULL;
    const u64 raw=gs_real_buttons(real);
    const bool previous=gs_patch_enabled;
    gyrostick_pulse_tick(&gs_pulse,now,
        (raw&GS_TRIGGER_COMBO)==GS_TRIGGER_COMBO);
    gs_patch_enabled=gyrostick_pulse_on(&gs_pulse,now);
    // Between the finite impulses and on expiry, republish ORIGINAL state.
    // Never terminate active game HID sessions from this timed test.
    mirror_view(real,false,gs_patch_enabled,previous!=gs_patch_enabled);
}''')

# Include original safety source and header under upstream's source/ folder.
project=Path(__file__).resolve().parents[1]
(root/"source"/"gyrostick_pulse.h").write_bytes((project/"core"/"pulse.h").read_bytes())
(root/"source"/"gyrostick_pulse.c").write_text(
    (project/"core"/"pulse.c").read_text().replace('#include "pulse.h"','#include "gyrostick_pulse.h"'))

replace("build.sh",
'''for name in sm_mitm mitm_bootstrap; do''',
'''for name in sm_mitm mitm_bootstrap gyrostick_pulse; do''')
replace("build.sh",
'''build/sm_mitm.o build/mitm_bootstrap.o -Wl,''',
'''build/sm_mitm.o build/mitm_bootstrap.o build/gyrostick_pulse.o -Wl,''')

print("PATCHED: ten 70ms X pulses on ZL+ZR+X, edge-triggered repeat, 10-minute cap; original HID untouched")
