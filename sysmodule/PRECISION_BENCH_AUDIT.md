# Precision kernel — integrated audit (draft, no build)

Base: bb668787e72becd9f4d43fcf2a06498a23f0299d.
Settings ABI, saved profile format, overlay and mouse feature code remain unchanged
from that base. This is not a release.

## Changes
1. Rate filter: time-weighted raw-vector average and current vector use weights
   summing to one. This fixes the previous transition overshoot. Meaningful
   reversal (current norm >= half the fast threshold and negative dot product)
   clears old history. Tiny alternating noise does not clear it. High-speed
   bypass remains. A moving average necessarily has a finite stopping tail;
   no claim of zero latency or of eliminating every possible in-game jerk.
2. A short missing report no longer clears the rate filter; it invalidates
   the stillness calibration candidate. A gap exceeding 50 ms restarts motion
   history but preserves an accepted bias. Latest samples are used, not reconstructed
   missing samples. Duration weighting across an incomplete sample interval is
   an approximation; the hardware cadence and source switching need device tests.
3. Native sensor selection follows the selected connected pad in precision mode;
   reject a SixAxis record without IsConnected. Gravity prediction subtracts the
   accepted bias; long motion gaps reset gravity history. Old mouse path retained.
4. Absolute stick command replaces snapshot-relative delta in the precision path.
   A zero is a real override. Native HID memory, the other stick, buttons and
   sequence are unchanged. The ring does not republish an already published
   sequence. New records in a batch receive the current command; this is not
   historical per-record reconstruction and the snapshot-to-publish race still
   needs hardware verification.
5. Physical-stick release pause now commands zero in precision mode, including
   when compensation is disabled.

## Executed: independent JS mathematical reference
39450 assertions passed, not 39450 native program tests:
- units/gain scaling: 2001
- step and duplicate: 101
- stop and reversal: 2
- rest noise and slow turn: 81
- vector compensation: 12962
- deterministic irregular cadence / convex norm bounds: 24000
- gap, duplicate and invocation cadence: 301
- ZL gain and absolute HID conceptual model: 2

Step at 20 ms window / 5 ms intervals: 2.5 -> 4.9 deg/s;
old adapted filter 6.628, normalized filter 4.828.
After reversal to -4.9 and zero inputs, model outputs at 5,10,15,20 ms:
-2.45, -1.63333, -1.225, 0 deg/s before noise cutoff.
Synthetic rates +/-0.1 deg/s with 0.05 deg/s Y stay at zero with 15 mrad/s
threshold; 1.5 deg/s yields ~311 unrounded stick units for the tested gain
100000, no game compensation, settled response.
The default user profile uses different gains and window, and an unknown game
response; these results are not measured console/game latency.
Run the reference model: node sysmodule/tests/precision_bench.js.

## Prepared but NOT executed (no compiler or Switch build)
- test_precision_pipeline.c calls actual gs_math_push / gs_math_apply with
  precision_kernel=true, including ZL selection and physical takeover.
- Existing test_precision_kernel.cpp tests GamepadMotion calibration.
- Extended native ring regression checks absolute zero, unrelated fields,
  immutable sequence and guard. Future CI runs these with ASan/UBSan.

## Remaining work
- Actual C/C++ build and sanitizers, device source cadence / native input
  race and ZL behavior; performance measurements on the Switch.
- Calibration cannot distinguish small constant yaw from true bias using
  gyro+accelerometer alone. Test slow sustained yaw, manual calibration and
  source reconnect before changing the calibration policy.
- True game transfer curve, including square vs circular deadzone and the
  effect of compensation buffer, must be characterized in Astroneer.
- Existing 100 ms overlay trace is too sparse for a full device analysis.
  A per-report capture with timestamps and bounded buffered logging is a
  separate device diagnostic task; this audit did not modify the overlay.
- Exact settings migration not done. Linear gain conversion alone does not
  preserve behavior under different noise thresholds or filter dynamics.

No compiler invoked. No CI dispatch. Keep draft off build-triggering branches.
