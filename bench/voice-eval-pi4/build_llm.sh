#!/usr/bin/env bash
# Build the local-LLM engines for a Raspberry Pi 4 in the arm64 container (pi4-build: debian:bookworm, GCC 12), not
# on the Pi. Same rules as build_whisper.sh: Cortex-A72 flags, no -march=native, dynamic libstdc++ (the Pi runs
# Ubuntu 22.04, glibc 2.35).
#   alt/llama.cpp and alt/MNN must be checkouts (llm_fetch.sh does not clone them; see README).
#   Output: alt/llm/bin/{llama-bench,llama-cli,llama-server,llama-completion,mnn-llm_demo,mnn-llm_bench}
set -euo pipefail
cd "$(dirname "$0")/alt"; mkdir -p llm/bin
a72=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-mcpu=cortex-a72 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a72)
what=${1:-all}
if [ "$what" = all ] || [ "$what" = llama ]; then
  (cd llama.cpp
   cmake -B build-pi "${a72[@]}" -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_CPU_ARM_ARCH=armv8-a \
         -DGGML_OPENMP=OFF -DLLAMA_CURL=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_BUILD_TESTS=OFF >/dev/null
   cmake --build build-pi -j8 --target llama-bench llama-cli llama-server llama-completion >/dev/null
   for t in llama-bench llama-cli llama-server llama-completion; do cp build-pi/bin/$t ../llm/bin/; done)
fi
if [ "$what" = all ] || [ "$what" = mnn ]; then
  # MNN_ARM82 builds FP16 kernels too, chosen at run time; the A72 has no FP16 arithmetic, so they stay unused.
  (cd MNN
   cmake -B build-pi "${a72[@]}" -DMNN_BUILD_LLM=ON -DMNN_LOW_MEMORY=ON -DMNN_CPU_WEIGHT_DEQUANT_GEMM=ON \
         -DMNN_SUPPORT_TRANSFORMER_FUSE=ON -DMNN_BUILD_SHARED_LIBS=OFF -DMNN_SEP_BUILD=OFF -DMNN_BUILD_TOOLS=OFF \
         -DMNN_ARM82=ON >/dev/null
   cmake --build build-pi -j8 --target llm_demo llm_bench >/dev/null
   cp build-pi/llm_demo ../llm/bin/mnn-llm_demo; cp build-pi/llm_bench ../llm/bin/mnn-llm_bench)
fi
for b in llm/bin/*; do
  echo "$b: needs $(objdump -T "$b" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1), $(objdump -T "$b" | grep -o 'GLIBCXX_[0-9.]*' | sort -uV | tail -1)"
done
