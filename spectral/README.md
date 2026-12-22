# Spectral integration — phase 1

Upstream engine: https://github.com/JamesQiu2005/SpektraLab/tree/e1da1b17bffc7e6a07354f354154364a0d6b5470

This branch initially validates the upstream C ABI independently. It does not yet modify Alcedo's renderer or link GPL code into the application. No installer or engine binaries are published by the validation workflow. Preserve Apache-2.0 notices; before distributing a combined program, resolve GPL-3.0-or-later corresponding-source and CC BY-SA 4.0 resource obligations.

## Gates
- Linux software Vulkan: upstream schema and float32-to-RGBA16 ABI fixture.
- Windows MSVC: compile the same engine and fixture, run CPU schema test. No claim of physical GPU validation.
- Next: compare identical scene-linear input and parameters against the standalone engine; explicitly validate color encoding, white point, exposure, row stride and output transfer.
- Then add a fourth terminal DRT method, preserving existing grade nodes and serialization IDs. Six controls only: film, print, film exposure, print exposure, grain, diffusion.
- Use host transfer initially; synchronize submitted Vulkan work before readback. No 8-bit intermediate. Keep existing diffusion only at its correct color-domain stage; avoid duplicate effects.
- P520 acceptance: 1024/2048 preview tests, memory accounting for both engines, no silent export downscale. Full-resolution export remains unverified.
