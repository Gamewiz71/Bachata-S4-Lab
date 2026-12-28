# Source-only performance pass

- HLE adapter lookup: the first 4096 immutable registered operations have a release/acquire-published direct lookup table; late operations retain the existing locked fallback. Registration remains serialized. An already-registered adapter cannot be reassigned.
- HLE range validation: sorted non-overlapping host ranges support logarithmic validation/revoke and neighbor-only overlap checks. Executable veneer ranges are likewise sorted for logarithmic lookup. Permission, overflow, mapping and range checks remain in place.
- Driver Vulkan cache: optional live cache for direct Vulkan (not Vortek); validates the standard vendor/device/UUID header, caps stored data at 16 MiB, retries creation with an empty cache if initial data fails. The existing version/driver-separated storage asynchronously writes periodic checkpoints and on normal sync. Sparse driver-data extraction runs on pipeline creation, not every frame; its overhead and benefit are not measured.
- Hot-path verbose syscall/draw tracing requires debug.bachata.verbose_hotpath=1; per-frame scanout-retirement logging is demoted to debug. Errors remain enabled.
- No diagnostic runs, builds or device tests were initiated. Changes require validation before claiming speedups. No scheduler synchronization relaxation or guessed GPU/CPU clocks.
