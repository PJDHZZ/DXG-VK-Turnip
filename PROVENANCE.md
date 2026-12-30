# Where the interface knowledge comes from

D3DKMT and `/dev/dxg` are public interfaces. The *private driver data* that a user-mode driver
passes through them is not documented by Qualcomm.

The layouts and constants used here for allocations, contexts and submissions come from one public
source: the WSL path of Mesa's `src/freedreno/decode/replay.c` (Copyright 2022 Igalia S.L., MIT).
It was added in [merge request 26101](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/26101).
The code that reuses them carries Igalia's copyright line. That file does not say how its authors
obtained them. This project did not decompile, disassemble or
trace Qualcomm's driver.

| Item | Source |
| :--- | :--- |
| Allocation, context and submit layouts, including fields named `unk` | `replay.c`. Their meaning is unknown to us, and they are passed as found there |
| `0xc1c` in the context data | Value also from `replay.c`. Its meaning was found by testing, see below |
| Adreno 690 parameters (GMEM, UBWC) | The values used with the open-source Linux driver |
| GPU commands | Mesa |
| `d3dkmthk.h` | Microsoft's Linux kernel header, taken from the Mesa tree. Not included in this repository |

## Checked against the source

`tests/run.sh` records the private data that this driver really sends for contexts, allocations and
submits. It then lets Mesa's own `replay.c` build the same buffers for the same sizes and command
buffers, and compares every byte. Run on 2026-12-30: 3 contexts, 730 allocations and 86 submits, no
difference.

`replay.c` is changed in one place for this: its fixed allocation size becomes a variable. The length
of the fence command buffer is not compared, because each side writes its own. For submits with a
single command buffer the reference is shortened by one entry, because `replay.c` always sends two.

## The submit size limit

`0xc1c` (3100) is the maximum size in bytes of the private data of one submit, as declared by the
user-mode driver when it creates the context. `tests/submit_limit.c` shows it:

| Declared | Largest submit that works | Smallest that loses the device |
| ---: | ---: | ---: |
| 3100 | 3100 bytes | 3101 bytes |
| 2048 | 2036 bytes (79 command buffers) | 2060 bytes (80 command buffers) |

With 140 bytes of header and 24 bytes per command buffer, 123 command buffers fit. The driver uses
one of them for its fence and splits larger submits.

The byte-exact result at 3100 only shows that the device survives: those submits carried padding
that the driver does not expect, and only their first command buffer ran.

This repository contains no Qualcomm code or binaries and no captured buffers. If you hold rights in
something here and see a problem, please open an issue.
