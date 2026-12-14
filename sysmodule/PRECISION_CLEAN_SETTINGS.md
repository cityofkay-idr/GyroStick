# Precision v0.14 draft — clean settings cutover

Base: b47a10217fd73ac9d4b224f9edf869c47e1cf655. No build authorized.

- New settings ABI 15 (59 words, 236 bytes), status ABI 16. New filenames settings-v15.bin, status-v16.bin, test-v15.bin and profile-v15-*; previous files untouched. No old schema migration.
- Ordinary and held-button (ZL by default) X/Y are independent absolute stick units per rad/s. Input normalization still occurs once at the HID boundary. No hidden gain conversion or percent-of-normal calculation.
- Provisional X/Y 95000/95000 and held X/Y 105000/67000, filter window 10 ms, cutoff 15 mrad/s, ST 100%, game compensation and acceleration off by default. These are initial values, not hardware-validated Astroneer settings.
- Remove compatibility fields, slow-turn duplicates, artificial input delay, cross-axis correction, ST release pause and unreachable old calibration routine. Preserve physical-stick hysteresis, vector compensation, optional boosts, movement gestures, profiles and mouse. Existing mouse raw-rate path retained with former default cutoff and EMA fixed internally so physical gyro units do not alter mouse behavior.
- New configuration save keeps a previous-file backup; FAT does not guarantee atomic power-loss behavior. Profile writes still use their existing mechanism.
- Menu retains exact integer slider and editable step. All four gain settings use the same bounds. Inversion labels now reflect the stored flags. Square means vector-preserving square boundary, not per-axis boosts.

Validation performed without compiling:
- Static scan of 12 changed source/test/workflow files: 59 config words, 261 references with recognized field names; no removed settings symbols or old path references in scanned runtime.
- Updated independent JavaScript mathematical reference: 39450 assertions passed. Step 2.5 -> 4.9 deg/s peaks at 4.828. Synthetic 1.5 deg/s output with direct gain 100000: 1951.267 before rounding, no game compensation.
- Native C/C++ tests updated for current schema and precision path; not executed. Prior regression sources remain in Git history.
- Hardware behavior, compilation, calibration validation, per-report device logging and Astroneer game response still pending. No guarantee of absence of bugs.

Do not dispatch CI or merge to build-triggering branches without explicit authorization.
