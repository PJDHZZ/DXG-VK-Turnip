# DXG-VK-Turnip

[简体中文](README.zh-CN.md)

Run Mesa's open-source **Turnip** Vulkan driver for Qualcomm Adreno GPUs in **WSL2**, on top of the
Windows graphics kernel through `/dev/dxg`. The stock Qualcomm Windows driver stays installed and
keeps managing the GPU. Turnip replaces only the Vulkan user-mode driver.

**Status: v0.1.0, experimental.** It works on one GPU model that we could test. Expect bugs. Do not
use it for work you cannot afford to lose.

## Supported hardware

| Device | State |
| :--- | :--- |
| Snapdragon 8cx Gen 3 (Adreno 690) | Tested on one machine, Windows driver 30.0.3611.3300, Windows 11 build 26300 |
| Everything else, including Snapdragon X | Not supported. The driver does not touch other GPUs |

## What works

- `tests/run.sh` passes: compute, 1080p rendering, copies, 8-bit storage, timeline semaphores,
  700 command buffers in one submit, 3 GB of live allocations, four processes at once, and recovery
  after a busy process is killed.
- llama.cpp runs on the GPU and writes sensible text. Its wording can differ from the CPU's after a
  while, because rounding differs. In `test-backend-ops`, all 12,018 supported cases that were selected
  passed: 18 operation types including all matrix multiplications, and flash attention with f16 and f32
  keys. Flash attention with quantized keys did not finish within 15 minutes. The 1,759 cases it
  reached passed. This full run was done before the binning change below, which only affects rendering.
  Four of the operation types were run again after it and passed.
- With Mesa's Dozen (Vulkan on D3D12) built from the same Mesa commit, llama.cpp refused to start on
  this machine because 16-bit storage is missing.

## Speed

llama.cpp in WSL2, tokens/s, higher is better. Two alternating rounds each, 2 repetitions per round:

| Model (Q4_K_M) | Test | GPU, this driver | CPU, 4 threads |
| :--- | :--- | ---: | ---: |
| Qwen2.5-0.5B | prompt (pp512) | **474, 474** | 183, 198 |
| Qwen2.5-0.5B | generation (tg32) | 51, 52 | **60, 62** |
| Qwen2.5-1.5B | prompt (pp512) | 128, 128 | 130, 112 |
| Qwen2.5-1.5B | generation (tg32) | 24, 23 | 23, 15 |

So the GPU is clearly faster only for prompts on the small model. Both sides slow down when the laptop
is hot. Conditions: llama.cpp `2bbde6c`, `-p 512 -n 32 -r 2 -t 4`, measured on 2026-12-30.

## Build

See [docs/BUILDING.md](docs/BUILDING.md). In short:

```sh
python3 mesa/prepare.py --output ../turnip-src
# then meson and ninja, as described there
```

There are no prebuilt binaries.

## How it works

Turnip already has an internal interface for different kernels. `tu_knl_dxg.cc` implements it with
D3DKMT calls: open the adapter, create a device and context, allocate memory, map it at a GPU address,
submit command buffers, and wait until the GPU has written a sequence number.

The driver-private data of one submit may not exceed the size declared when the context is created,
3100 bytes here. That is room for 123 command buffers. One more loses the device, so larger submits
are split. [PROVENANCE.md](PROVENANCE.md) shows how this was found.

The other two patches do not depend on WSL. They emulate 8-bit storage buffers, which this GPU lacks
and llama.cpp needs, and fix two problems in Mesa's shader compiler.

## Known issues

- Several fields in the private data have no known meaning. They are passed as found in Mesa. Another
  Windows driver version may expect something else.
- The GPU sometimes hung during tiled rendering with the hardware binning pass. In our worst case,
  13 of 16 runs lost the device. The cause is unknown. This driver therefore never uses that pass, and most
  large render targets are drawn without tiling. With it off, 100 of 100 test runs passed, while 5 of
  25 runs with it on, taken in turn with them, hung. `TU_DEBUG=forcebin` turns it back on for debugging.
- One queue only. No sparse memory, no dma-buf import or export, no calibrated timestamps.
- A single allocation must be smaller than 4 GiB.
- Window output was not tested.
- With 8-bit storage emulation, `.length()` of a runtime array can be too large when the bound range is
  not a multiple of 4 bytes.
- The Vulkan conformance tests were not run.

## Layout

| Path | Contents |
| :--- | :--- |
| `mesa/` | Three Mesa patches, their lock file, and the source preparation script |
| `tests/` | Hardware tests |
| `docs/` | Build instructions |

## How this was made

Most of the code was written by AI models, directed by the maintainer and tested on real hardware.
Where the driver interface knowledge comes from is written down in [PROVENANCE.md](PROVENANCE.md).

## Credits

- [Mesa](https://mesa3d.org) and the Turnip and freedreno developers. This project is a backend for
  their driver.
- Igalia, whose WSL support in Mesa's `replay.c` made this possible.

DXG-VK-Turnip is not affiliated with or endorsed by Qualcomm, Microsoft, Igalia or the Mesa project.

## Licence

[MIT](LICENSE). Mesa files touched by the patches keep their own licences.
