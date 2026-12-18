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
replace("bridge.json", '    "fsp-srv",', '    "fsp-srv",\n    "hid:dbg",')
replace("source/motion.hpp", "0x4200000000475952ULL", identifier + "ULL")

# Keep SD mounted to apply Tesla overlay changes without restarting a game.
replace("source/runtime.cpp", "#include <sys/stat.h>", "")
replace("source/runtime.cpp",
"""    struct stat st{};
    const bool disabled=stat("/config/console-gyro-bridge/disabled",&st)==0;
    fsdevUnmountAll();
    fsExit();
    if(!disabled && R_SUCCEEDED(syscon::hid::mitm::Initialize()))""",
"""    if(R_SUCCEEDED(syscon::hid::mitm::Initialize()))""")

# Publish modified scratch records with original atomic guard semantics.
replace("source/ring.hpp",
"""                 void (*after_header)(void *)=nullptr,void *context=nullptr,RingResult *result=nullptr);""",
"""                 void (*after_header)(void *)=nullptr,void *context=nullptr,RingResult *result=nullptr,
                 void (*transform_state)(void *,void *)=nullptr,void *transform_ctx=nullptr,
                 void (*after_publish)(void *,void *)=nullptr,void *publish_ctx=nullptr,
                 const uint64_t *expected_newest=nullptr);""")
replace("source/ring.cpp",
"""void *context,RingResult *result) {""",
"""void *context,RingResult *result,void (*transform_state)(void *,void *),void *transform_ctx,
                 void (*after_publish)(void *,void *),void *publish_ctx,const uint64_t *expected_newest) {""")
replace("source/ring.cpp",
"""        if(before!=__atomic_load_n(guard,__ATOMIC_RELAXED)) return reject(RingResult::Changed);
        if (j==0) {""",
"""        if(before!=__atomic_load_n(guard,__ATOMIC_RELAXED)) return reject(RingResult::Changed);
        // Transform the validated private scratch copy, NOT Nintendo HID memory.
        // The original atomic publish_state then writes it coherently.
        if(j==0 && expected_newest && inner!=*expected_newest)return reject(RingResult::Changed);
        if(transform_state) transform_state(copy+offset+l.state_offset,transform_ctx);
        if (j==0) {""")

replace("source/ring.cpp",
"""        previous=sample;""",
"""        previous=sample;
        if(after_publish)after_publish(target+l.state_offset,publish_ctx);""")

replace("source/bridge.cpp", '#include "ring.hpp"',
'''#include "ring.hpp"
#include <cstdio>
#include <ctime>
#include <math.h>
#include <sys/stat.h>
#include "gs_stick_target.hpp"
#include "gs_mouse.hpp"
#include "gs_auto_calibration.hpp"
#include "gs_precision_calibration.hpp"
extern "C" {
#include "gyrostick_config.h"
#include "gyrostick_motion_math.h"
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
#include "gs_hook_globals.inc"
bool gs_target_ring(size_t offset) {
    return gs_target_offset!=GS_NO_PAD_RING && offset==gs_target_offset;
}
''')

replace("source/bridge.cpp",
'''void mirror_view(const HidSharedMemory *real,bool keep_motion=false) {''',
'''void mirror_view(const HidSharedMemory *real,bool keep_motion=false,
                 bool inject=false,bool own_mouse=false) {''')

replace("source/bridge.cpp",
'''            if (__atomic_load_n(&from.count,__ATOMIC_ACQUIRE) || to.count || to.buffer_count!=r.capacity)
                gyro::mirror_ring(dest+r.offset,source+r.offset,r,ring_scratch,sizeof(ring_scratch));''',
'''            const bool target=gs_target_ring(r.offset);
            // Never reset a published input ring for a stick-mode transition.
            // Preserve button history; the next native sample carries the new output.
            if (!(own_mouse && r.offset==offsetof(HidSharedMemory,mouse.lifo)) &&
                (__atomic_load_n(&from.count,__ATOMIC_ACQUIRE) || to.count || to.buffer_count!=r.capacity))
                {
                    const bool exact=inject && target && gs_math.precision_kernel && !gs_test_active;
                    const bool log=target && gs_cfg.target_stick!=GS_TARGET_MOUSE && (gs_capture_recording() || gs_test_active);
                    gyro::RingResult result{};
                    const bool ok=gyro::mirror_ring(dest+r.offset,source+r.offset,r,ring_scratch,sizeof(ring_scratch),
                        nullptr,nullptr,&result,
                        (inject && target) ? gs_patch_state : nullptr,nullptr,
                        log ? gs_on_published : nullptr,nullptr,
                        exact ? &gs_patch_sample : nullptr);
                    // A raced native frame is never patched with an unrelated
                    // command. One deferred tick is allowed; then fail open.
                    if(exact && !ok) {
                        if(++gs_patch_races>=2) {
                            gyro::mirror_ring(dest+r.offset,source+r.offset,r,ring_scratch,sizeof(ring_scratch),
                                nullptr,nullptr,nullptr,nullptr,nullptr,
                                log ? gs_capture_published : nullptr,nullptr);
                            gs_patch_races=0;
                        }
                    } else if(target)gs_patch_races=0;
                }''')

# Original read_latest is retained; the tick selects one connected controller.
replace("source/bridge.cpp",
        "bool active_handheld(const HidSharedMemory *real,u64 now,u64 &last_connected_read) {",
        "[[maybe_unused]] bool active_handheld(const HidSharedMemory *real,u64 now,u64 &last_connected_read) {")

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
'''#include "gs_hook_tick.inc"''')

replace("source/SwitchMITMManager.h",
'''    u64 aruid_,pid_;''',
'''    u64 aruid_,pid_;
    bool native_started_=false;
    u32 native_handle_=0;
    u64 native_attempt_ms_=0,native_last_ms_=0,native_last_sample_=0;
    u64 last_fused_sample_=0;''')
replace("source/bridge.cpp",
'''    StopSensor();
    close_memory(real_);''',
'''    if(gs_owner_pid==pid_) {
        if(gs_capture_state==1 || gs_capture_state==2)gs_capture_save(false);
        gs_release_mouse();
    }
    if(native_started_) {
        struct {u32 handle;u32 pad;u64 aruid;} cmd{native_handle_,0,aruid_};
        SensorCommand(67,&cmd,sizeof(cmd));
        native_started_=false;
    }
    StopSensor();
    close_memory(real_);''')

# Copy common C core and hook fragments to pinned GPL source directory.
project=Path(__file__).resolve().parents[1]
source=root/"source"
for filename,relative in {
    "gyrostick_config.h": "core/gyro_config.h",
    "gyrostick_config.c": "core/gyro_config.c",
    "gyrostick_motion_math.h": "core/motion_math.h",
    "gyrostick_motion_math.c": "core/motion_math.c",
    "gs_hook_globals.inc": "hid_mitm/gs_hook_globals.inc",
    "gs_capture.inc": "hid_mitm/gs_capture.inc",
    "gs_stick_target.hpp": "hid_mitm/gs_stick_target.hpp",
    "gs_mouse.hpp": "hid_mitm/gs_mouse.hpp",
    "gs_auto_calibration.hpp": "hid_mitm/gs_auto_calibration.hpp",
    "gs_precision_calibration.hpp": "hid_mitm/gs_precision_calibration.hpp",
    "GamepadMotion.hpp": "hid_mitm/GamepadMotion.hpp",
    "GamepadMotion.LICENSE": "hid_mitm/GamepadMotion.LICENSE",
    "precision_math.h": "core/precision_math.h",
    "JoyShockMapper.LICENSE": "core/JoyShockMapper.LICENSE",
    "gs_hook_tick.inc": "hid_mitm/gs_hook_tick.inc",
}.items():
    (source/filename).write_bytes((project/relative).read_bytes())
p=source/"gyrostick_config.c"
p.write_text(p.read_text().replace('"gyro_config.h"','"gyrostick_config.h"'))
p=source/"gyrostick_motion_math.h"
p.write_text(p.read_text().replace('"gyro_config.h"','"gyrostick_config.h"'))
p=source/"gyrostick_motion_math.c"
p.write_text(p.read_text().replace('"motion_math.h"','"gyrostick_motion_math.h"'))

replace("build.sh",
'''for name in sm_mitm mitm_bootstrap; do''',
'''for name in sm_mitm mitm_bootstrap gyrostick_config gyrostick_motion_math; do''')
replace("build.sh",
'''build/sm_mitm.o build/mitm_bootstrap.o -Wl,''',
'''build/sm_mitm.o build/mitm_bootstrap.o build/gyrostick_config.o build/gyrostick_motion_math.o -Wl,''')

print("PATCHED: exclusive stick/gyro control with independent speeds and no timeout; live Tesla settings")
