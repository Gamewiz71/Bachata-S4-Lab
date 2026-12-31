# Bachata S4 Lab — Android baseline

This development branch starts at the public GPL-2.0-or-later Android source snapshot preserved by zFitness/Bachata-S4, commit 67dbf4e5b54b0467bf8a93de3de0a557a71f9f43 (app version 0.1.8). It intentionally keeps the matching Android frontend, runtime scripts, native sources and locks together. The fork's main branch remains the newer core-only source export; the two are not presumed compatible.

## CI checkpoints

- Build the actual ARM64/FEX and x86-64 runtimes (disable the upstream fast x86 stub).
- Verify the runtime archive before packaging; retain its archive separately from Android Gradle.
- Reuse content-addressed compiler cache entries across successful and failed builds. Keep successful runtime artifacts for 14 days and cache Gradle dependencies and build outputs. Do not restore arbitrary prior native libraries as current output.
- Assemble the F-Droid debug APK and matching Android instrumentation APK with the snapshot's pinned SDK, NDK and Gradle. Verify the actual nested runtime, not only the app shell.
- Run the compiled FEX smoke and guest/HLE harness on a native ARM64 Linux runner, with a 45-second timeout per test. Require zero exit status and exact success markers; keep a JSON report even on failure. Linux tests do not replace Android device validation or game compatibility tests.
- The existing Android instrumentation classes FexCoreSmokeDeviceTest and FexGuestHarnessDeviceTest each have 30-second probe timeouts. Both are packaged separately for device testing; no Android hardware is assumed available in CI.

The first build is exploratory. The APK is not a copy of a later official release, and no playable-game or performance claim is made. The debug build uses the original package identity and debug signing, so it cannot replace an official APK signed with a different key. Do not uninstall or erase a user's existing installation automatically.

Workflows are on the android-baseline branch. Inspect the Actions run logs and artifacts for current build status. Preserve upstream licenses and component notices.

## Fast incremental Android builds

Pushes that modify the Android app, emulator sources, runtime scripts, locks or native build inputs now start the workflow automatically. The runtime job first hashes committed Git tree entries (including submodule pins, native build scripts, locks, Android C/C++ and runtime assets). Kotlin/UI-only changes do not change this identity. A verified exact-key hit skips the native submodule checkout, cross-toolchain installation, FEX/Box64/shadPS4 compilation and runtime staging. The APK and ARM64 probe jobs consume the same checked archive independently.

- **Normal workflow:** reuse a verified exact-input runtime, or build and seed it on a miss. Cache entries are not restored using a partial binary key.
- **android_only** (manual dispatch): require a verified exact-input cache; fail clearly on a miss rather than starting an expensive native compile.
- **force_native_rebuild** (manual dispatch): ignore both binary cache tiers and Box64 staging, but retain safe compiler object reuse. The existing immutable fast cache is not overwritten by a forced run.
- **Toolchain refresh:** set repository Actions variable `BACHATA_RUNTIME_CACHE_EPOCH` to a new value and run normally. The runtime key includes the build image family, architecture, inputs and epoch. The producer's full Debian package fingerprint is recorded in diagnostics; a cache hit intentionally reuses that verified toolchain snapshot rather than querying mutable APT repositories. Refresh the epoch when changing the toolchain policy or recovering from a corrupt immutable cache.
- The first run at a new native identity may take a full native build (including when CI build scripts change). Compiler object caches survive source edits and are bounded; the native job selects up to four compile workers from available CPU and memory, and FEX uses that cap explicitly. ARM64 and x86 native stages remain sequential because they modify shared source trees. Android Gradle is capped at two workers and has an optional NDK compiler cache. Existing debug signing, version properties and APK validation are unchanged.
- Check the runtime provenance and SHA-256 diagnostic files, runtime cache messages and ccache statistics in the Actions artifacts. An APK build success still does not establish Metal Gear compatibility. GitHub cache eviction or expiry can force a new native build.
