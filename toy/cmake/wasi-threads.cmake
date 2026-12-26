# WebAssembly with threads and no browser, for the Rust simulator. Needs a clang
# with the WebAssembly target, wasm-ld, and the WASI C and C++ libraries:
#   macOS: brew install llvm lld wasi-libc wasi-runtimes
#   elsewhere: wasi-sdk, with WASI_SDK_PATH set to its folder
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR wasm32)
set(triple wasm32-wasip1-threads)

if(DEFINED ENV{WASI_SDK_PATH})
  set(llvm "$ENV{WASI_SDK_PATH}")
  set(CMAKE_SYSROOT "${llvm}/share/wasi-sysroot")
else()
  foreach(prefix /opt/homebrew /usr/local)
    if(EXISTS "${prefix}/opt/llvm/bin/clang++" AND EXISTS "${prefix}/share/wasi-sysroot")
      set(llvm "${prefix}/opt/llvm")
      set(CMAKE_SYSROOT "${prefix}/share/wasi-sysroot")
      set(resources "-resource-dir=${prefix}/share/wasi-runtimes")
      break()
    endif()
  endforeach()
endif()
if(NOT llvm)
  message(FATAL_ERROR "No WASI toolchain. macOS: brew install llvm lld wasi-libc wasi-runtimes. Elsewhere: unpack wasi-sdk and set WASI_SDK_PATH.")
endif()

set(CMAKE_CXX_COMPILER "${llvm}/bin/clang++")
set(CMAKE_AR "${llvm}/bin/llvm-ar")
set(CMAKE_RANLIB "${llvm}/bin/llvm-ranlib")
set(CMAKE_CXX_COMPILER_TARGET ${triple})
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
# No C++ exceptions: the WASI C++ library comes without them.
set(CMAKE_CXX_FLAGS_INIT "-pthread -fno-exceptions ${resources}")
