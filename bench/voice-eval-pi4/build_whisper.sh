#!/usr/bin/env bash
# Build whisper.cpp for a Raspberry Pi 4 in an arm64 container (debian:bookworm with glslc and libvulkan-dev), not on
# the Pi: Cortex-A72 flags (no -march=native from the build host), dynamic libstdc++ (a static one from Debian 12 pulls in glibc 2.36 arc4random; the Pi runs Ubuntu 22.04,
# glibc 2.35, with GCC 12's libstdc++), CPU and Vulkan (Mesa v3dv) builds.
#   alt/whisper.cpp must be a checkout of v1.9.6. Output: alt/whisper-cpu, alt/whisper-vk
set -euo pipefail
cd "$(dirname "$0")/alt/whisper.cpp"
common=(-DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_CPU_ARM_ARCH=armv8-a
        -DCMAKE_C_FLAGS=-mcpu=cortex-a72 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a72
        -DWHISPER_BUILD_TESTS=OFF -DGGML_OPENMP=OFF)
cmake -B build-cpu "${common[@]}" >/dev/null && cmake --build build-cpu -j8 --target whisper-cli whisper-quantize >/dev/null
for m in tiny.en base.en small.en; do  # q8_0: the A72 has int8 dot products in NEON but no FP16 arithmetic
  [ -f ../ggml-$m.bin ] && [ ! -f ../ggml-$m-q8_0.bin ] && build-cpu/bin/whisper-quantize ../ggml-$m.bin ../ggml-$m-q8_0.bin q8_0 >/dev/null
done
# Debian 12's Vulkan-Hpp (1.3.239) is too old for ggml-vulkan: use Vulkan-Headers from alt/Vulkan-Headers (newer tag)
vkinc="$(cd ../Vulkan-Headers/include && pwd)"
cmake -B build-vk "${common[@]}" -DGGML_VULKAN=ON -DVulkan_INCLUDE_DIR="$vkinc" -DCMAKE_CXX_FLAGS="-mcpu=cortex-a72 -isystem $vkinc" >/dev/null && cmake --build build-vk -j8 --target whisper-cli >/dev/null
cp build-cpu/bin/whisper-cli ../whisper-cpu
cp build-vk/bin/whisper-cli ../whisper-vk
for b in ../whisper-cpu ../whisper-vk; do
  echo "$b: needs $(objdump -T "$b" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1), $(objdump -T "$b" | grep -o "GLIBCXX_[0-9.]*" | sort -uV | tail -1), $(objdump -p "$b" | grep NEEDED | awk '{print $2}' | tr '\n' ' ')"
  echo "  sdot/udot: $(objdump -d "$b" | grep -cwE 'sdot|udot')"
done
