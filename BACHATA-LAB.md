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
