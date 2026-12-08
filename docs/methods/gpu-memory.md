# GPU buffer memory

All buffers go through VMA (`src/gpu/buffer.cpp`, `VMA_MEMORY_USAGE_AUTO`).
By default VMA suballocates them from shared `VkDeviceMemory` blocks. With the
default preferred block size (256 MiB) the first block in a memory type is
32 MiB, the next 64 MiB, then 128 MiB.

## On NVIDIA the grid buffer gets its own allocation

`GpuSimulator` allocates `grid_` with `Buffer::device_local(..., dedicated)`,
where `dedicated = GpuContext::dedicated_grid()`: true on NVIDIA (vendor ID
0x10DE), false elsewhere. With it the grid gets its own `VkDeviceMemory`;
every other buffer is always suballocated. `--run` prints `grid memory:
dedicated|suballocated`, and the `--bench` JSON has `dedicated_grid`.

Reason (RTX 3050 Laptop, NVIDIA 610.91, Windows): with the grid suballocated
in VMA's 32 MiB first block, `p2g` and `g2p` ran about 2x slower than with the
same buffer at the same offset in a block of 64 MiB or more, or in its own
allocation. Measured on `uniform` 64^3 Q, S-atom-fx merged:

| grid placement | ms/substep |
|---|---|
| suballocated, first block 20-48 MiB | 1.45-1.51 |
| suballocated, first block 64-256 MiB | 0.79-0.81 |
| dedicated (this fix) | 0.77-0.79 |

Offset alignment inside the block (256 B to 2 MiB) made no difference, and
neither did which allocation came first. Only the grid matters: giving x, v, F,
C or affine their own allocations changes nothing. The grid takes the scattered
atomics of `p2g` and the scattered reads of `g2p`; streaming passes
(`clear_grid`, `grid_update`) were not affected. A plausible mechanism is the
driver choosing a smaller GPU page size, or a different physical placement,
for mid-sized allocations, but this was not measured.

This placement effect also made `--strategy select` look faster than the fixed
run of the strategy it picked. The selector creates every candidate up front,
so the winner's grid usually sat in a later, larger block. With the fix, fixed
and selected runs agree on the RTX 3050 (select / fixed-same 0.990 on
`uniform` 64^3 Q, 1.005 on `clustered` 32^3 CK, 5 alternating repeats). Every
RTX 3050 time measured before the fix (2026-12-08 and earlier) had the grid
in the first block: fixed-strategy times were 4-7 % too slow for G-link and
S-atom, and up to ~1.9x for S-atom-fx on `uniform` 64^3.

## Why not on Intel

Intel UHD showed no change at `uniform` 64^3 (6.46 ms/substep either way). On
Iris Xe (Mesa 26.3.1; paired, interleaved runs, `balanced` profile, so a
check, not a result) a dedicated grid made no difference at 64^3 (ratios
0.97-1.02) but was 2-6 % slower at 32^3 in 4 of 5 cases (CK `clustered`
S-atom-fx 1.029 over 10 blocks; Q `clustered` S-atom-fx 1.063, CK `block`
1.031, CK `jelly` 1.029, CK `clustered` G-link 1.021; Q `uniform` S-atom-fx
direct 0.987). So the grid stays suballocated off NVIDIA, and the Iris Xe
measurements of 2026-12-08 match the code as shipped.
