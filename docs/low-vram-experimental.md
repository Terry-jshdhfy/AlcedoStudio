# Experimental low-VRAM Vulkan mode

Unofficial development branch for Windows GPUs with 2 GiB local memory. Based on the fork's main commit b4c2402f83e50696a5c22dff5fb76a928769b10a; the three original source blobs match upstream v0.3.8.

## Changes
- Automatically enable on Windows discrete GPUs with local heap <= 2 GiB; set ALCEDO_LOW_VRAM=1 or 0 before launch to override.
- Disable retained export allocations in low-VRAM mode, bypassing the hard DEVICE_LOCAL keepable allocation path.
- On device OOM, retry ordinary compute buffers/images with an explicit mask of compatible host-visible, non-device-local memory types. VMA intersects it with the resource requirements. Do not mask the original OOM if fallback fails.
- Allow VMA to attempt allocations above the local-heap single-allocation threshold in low-VRAM mode when a host fallback type exists; retain explicit application memory limits and fault injection.
- Cap presented interactive previews at 2048 px; on OOM or the exact missing-frame-target error, release renderer resources and retry once at 1024 px, with half RAW decode if previously full. The reduced preview may differ (including AI denoise); full-resolution export is unchanged.
- Log low_vram.enabled, low_vram.heap, low_vram.type, low_vram.buffer_host_fallback, low_vram.image_host_fallback and low_vram.preview_retry.

## Limits
No external shared-frame memory type change, no full typed error propagation, no tiled export, no disk offload. A driver may not support host-memory placement for a particular resource. Full-size RAW input may still dominate peak memory. This is not a verified binary release.

## Acceptance checklist
Build the Windows Release configuration using the upstream build instructions. Test with the same raw file and edits, compare ALCEDO_LOW_VRAM=0 vs 1, confirm logs identify the mode and actual fallback type, check preview adjustment/zoom/crop/masks, original-size JPEG and 16-bit TIFF output and compare to a high-memory reference, export 20 photos sequentially and check dedicated/shared GPU memory and system commit. Preserve .alcd project backups. Test high-memory GPU with mode off. Record any failures and their logs (remove personal paths before public posting).

The changes were checked against exact source hunks; no compilation or GPU execution was performed in the editing environment.
