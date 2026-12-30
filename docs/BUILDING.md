# Building

Tested on Ubuntu 26.04 (arm64) in WSL2, with clang 21 and Meson 1.10. Build in a Linux directory such
as your home directory, not under `/mnt/c`.

## 1. Dependencies

```sh
sudo apt install git clang meson ninja-build pkgconf bison flex python3-mako python3-yaml \
  python3-packaging libdrm-dev zlib1g-dev glslang-tools libvulkan1 vulkan-tools
```

This list was derived from a machine where the packages were unpacked by hand, so a package may be
missing. Meson downloads expat and libarchive by itself if they are not installed.

## 2. Prepare the source

This downloads the pinned Mesa commit, applies the three patches and checks the result.

```sh
python3 mesa/prepare.py --output ../turnip-src
```

## 3. Build

```sh
cd ..
CC=clang CXX=clang++ meson setup turnip-build turnip-src -Dbuildtype=release \
  -Dvulkan-drivers=freedreno -Dfreedreno-kmds=wsl -Dgallium-drivers= -Dplatforms= \
  -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
  -Dllvm=disabled -Dxmlconfig=disabled -Dzstd=disabled -Dvideo-codecs= -Dbuild-tests=false
ninja -C turnip-build src/freedreno/vulkan/libvulkan_freedreno.so \
  src/freedreno/vulkan/freedreno_devenv_icd.aarch64.json
```

Mesa's internal checks stay enabled in this configuration. That is what was tested.

## 4. Use it

```sh
export VK_DRIVER_FILES=$PWD/turnip-build/src/freedreno/vulkan/freedreno_devenv_icd.aarch64.json
vulkaninfo --summary
```

## 5. Test it

```sh
DXG-VK-Turnip/tests/run.sh turnip-src turnip-build
```

These tests use the GPU and take about a minute.
