# Bachata Lab: local performance diagnostics

This is an independent source implementation against the public Android baseline, not decompiled Bachata v0.2.8 code.

## Source changes

- Settings / Runtime: **Run quick test** executes the actual installed ARM64 FEX smoke and guest harness executables (25 s per probe plus bounded teardown). CPU/JIT, registers, stack, mapping, threads, TLS and HLE bridge checks. An absent runtime is reported as BLOCKED; these are not game or graphics tests.
- **Export quick test** saves a redacted text report. **Export latest game diagnostics** saves bounded app/backend/internal logs, loader checkpoints and compatibility log counts, even for a normal session. The existing diagnostic ZIP includes the new sample CSV.
- Each game launch records one sample per second for 60 seconds, including checkpoint, memory, temperature status, app process CPU time, frame event counts and frame-interval percentiles. App CPU time excludes the separate guest process; frame event intervals are not GPU timestamps. A 50 ms gap is a stutter indicator, not a count of display-dropped frames. Vulkan present tracing reports CPU-side acquire/record/submit/present durations in batches of 32 for the first minute of presentation. Pipeline compilation reports actual host wall time.
- Shader storage creates the native Vulkan pipeline cache *before* warmup, fixes a queue data race, drains queued writes on graceful shutdown, uses temporary-file replacement for live blobs, and rejects oversized/truncated blobs. Vulkan cache keys are isolated by runtime source, Android OS build, selected driver and guest backend; HOME (including save data) is unchanged. Box64 uses DynaCache unless explicitly disabled. FEX translated machine-code persistence is not enabled because this baseline has no verified persistent FEX cache API.
- Per-game settings already exist; imports now validate recognized settings before saving. Hardware reporting identifies the Snapdragon 8 Gen 2 family by SoC, not a verified GPU/driver. No forced clock or unsafe renderer override.
- The APK workflow is manual-only. No build dispatched as part of this change. Native and Android integration tests remain to be run.
- Not implemented: new in-process Bionic runtime, proprietary interpolation, PS5 runtime. Those need source or independent longer-term implementation; no stubs or fake capability flags have been added.

## Future measurement

Run the same game, same driver/settings, cool device, for 60 seconds. Compare cold vs warm launch; first-frame latency; P95/P99 and 1% low frame intervals; shader compile and present timings; thermal and memory pressure. Report logs rather than relying on displayed FPS alone. A warm shader/translation cache should reduce some repeated compilation work, but no FPS increase is established until real hardware measurements.
