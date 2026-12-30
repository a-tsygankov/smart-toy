cmake_minimum_required(VERSION 3.20)
project(smart_toy LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TOY_BUILD_SIM "Build the desktop simulator (ADR 0002)" ON)
option(TOY_SIM_WINDOW "Build the simulator window (needs SDL2); OFF = headless only" ON)
option(TOY_FETCH_SDL2 "Download and build SDL2 if it is not installed" ON)
# tiny-voca, the AMOLED ESP32 front device's English voice (bench/voice-eval):
# its portable reference kernels use POSIX calls, so it is off on Windows.
if(WIN32)
  set(TOY_TINYVOCA_DEFAULT OFF)
else()
  set(TOY_TINYVOCA_DEFAULT ON)
endif()
option(TOY_SIM_TINYVOCA "Download and build tiny-voca, the AMOLED ESP32 device's voice" ${TOY_TINYVOCA_DEFAULT})
option(TOY_BUILD_TESTS "Build tests" ON)

if(MSVC)
  set(TOY_WARNINGS /W4 /permissive- /utf-8)
  add_compile_options(/MP)  # Visual Studio compiles a target's files at once
else()
  set(TOY_WARNINGS -Wall -Wextra -Wpedantic)
endif()

# The toy as WebAssembly for the Rust simulator (backends/rust, ADR 0016): no
# browser and no Emscripten, only clang and the WASI libraries. Its build script
# turns this on together with cmake/wasi-threads.cmake.
option(TOY_BUILD_WASI "Build toy-host.wasm for the Rust simulator" OFF)

# --- HAL: interfaces only, no platform headers (ADR 0001) -------------------
add_library(toy_hal INTERFACE)
target_include_directories(toy_hal INTERFACE hal/include)

# --- Core: portable C++17, depends on the HAL and nothing else -------------
add_library(toy_core STATIC
  core/src/toy_core.cpp
  core/src/character.cpp
  core/src/eyes_renderer.cpp
  core/src/plush_face.cpp
  core/src/goggle_eye.cpp
  core/src/scene_renderer.cpp
  core/src/text.cpp
  core/src/duplex_ear.cpp
  core/src/voice_detector.cpp)
target_include_directories(toy_core PUBLIC core/include)
target_link_libraries(toy_core PUBLIC toy_hal)
target_compile_options(toy_core PRIVATE ${TOY_WARNINGS})

# --- Local brain: scenarios, profile, RU/EN understanding --------------------
# Pure C++17 with no HAL and no core: text in, text and scenes out. The same
# logic can run in the simulator, on a Linux board, or be ported to the house.
add_library(toy_brain STATIC
  brain/src/text.cpp
  brain/src/nlu.cpp
  brain/src/profile.cpp
  brain/src/babble_voice.cpp
  brain/src/voices.cpp
  brain/src/voice_effects.cpp
  brain/src/introduction.cpp
  brain/src/wording.cpp
  brain/src/moment.cpp
  brain/src/json.cpp
  brain/src/safety.cpp
  brain/src/llm.cpp
  brain/src/companion.cpp
  brain/src/word_games.cpp
  brain/src/chain_games.cpp
  brain/src/facts_games.cpp
  brain/src/companion_songs.cpp
  brain/src/companion_leads.cpp
  brain/src/music.cpp
  brain/src/sing_phonemes.cpp
  brain/src/songs.cpp
  brain/src/held_games.cpp
  brain/src/move_games.cpp
  brain/src/phrases.cpp
  brain/src/overheard.cpp
  brain/src/mood.cpp
  brain/src/age.cpp
  brain/src/feedback.cpp
  brain/src/memory.cpp
  brain/src/practice.cpp
  brain/src/homework.cpp
  brain/src/companion_homework.cpp
  brain/src/companion_checkpoint.cpp)
target_include_directories(toy_brain PUBLIC brain/include)
target_compile_options(toy_brain PRIVATE ${TOY_WARNINGS})

# --- Bridge: the local brain behind the core's BrainLink ---------------------
add_library(toy_bridge STATIC bridge/src/local_brain_link.cpp bridge/src/diagnostics.cpp
  bridge/src/scenario_run.cpp bridge/src/scenario_desk.cpp bridge/src/perf_rows.cpp
  bridge/src/toy_state.cpp)
target_include_directories(toy_bridge PUBLIC bridge/include)
target_link_libraries(toy_bridge PUBLIC toy_core toy_brain)
target_compile_options(toy_bridge PRIVATE ${TOY_WARNINGS})

# --- Front link (docs/protocols/front-link-v1.md) ---------------------------
# The wire codec, WebSocket and sockets for the laptop <-> ESP32 front device
# link: toy-sim's device mode and the fake device use it. Not for the web build.
if(NOT EMSCRIPTEN AND NOT TOY_BUILD_WASI)
  find_package(Threads REQUIRED)
  add_library(toy_link STATIC
    link/src/net.cpp
    link/src/websocket.cpp
    link/src/connection.cpp
    link/src/device_protocol.cpp
    link/src/device_server.cpp
    link/src/fake_device.cpp)
  target_include_directories(toy_link PUBLIC link/include)
  target_link_libraries(toy_link PUBLIC toy_brain Threads::Threads)
  if(WIN32)
    target_link_libraries(toy_link PUBLIC ws2_32)
  endif()
  target_compile_options(toy_link PRIVATE ${TOY_WARNINGS})
endif()

# --- Web build (ADR 0004): core + brain to WebAssembly ------------------------
# emcmake cmake -S toy -B build/web && cmake --build build/web
# Produces toy-web.js + toy-web.wasm for web/public. The desktop simulator and
# the tests are not built for the web.
if(EMSCRIPTEN)
  set(TOY_BUILD_SIM OFF)
  set(TOY_BUILD_TESTS OFF)
  foreach(t toy_core toy_brain toy_bridge)
    target_compile_options(${t} PRIVATE -pthread)
  endforeach()
  add_executable(toy-web backends/web/src/web_main.cpp backends/sim/src/sim_board.cpp)
  target_include_directories(toy-web PRIVATE backends/sim/src)
  target_link_libraries(toy-web PRIVATE toy_core toy_bridge toy_brain)
  target_compile_options(toy-web PRIVATE ${TOY_WARNINGS} -pthread)
  # The brain runs the LLM on std::async threads: pthreads need a pool made
  # ahead (the page cannot wait for a worker to start) and cross-origin
  # isolation headers (the Worker sets them).
  target_link_options(toy-web PRIVATE
    -pthread
    -sPTHREAD_POOL_SIZE=8
    -sALLOW_MEMORY_GROWTH=1
    -sMODULARIZE=1
    -sEXPORT_NAME=createToy
    -sENVIRONMENT=web,worker
    -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_toy_preload,_toy_start,_toy_tick,_toy_press,_toy_child_says,_toy_set_power,_toy_set_display,_toy_frame,_toy_frame_width,_toy_frame_height,_toy_drain_audio,_toy_audio_pending,_toy_speaker_stops,_toy_take_events,_toy_status,_toy_mark,_toy_mark_line,_toy_set_band,_toy_state,_toy_llm_trace,_toy_llm_health,_toy_llm_check,_toy_own_done,_toy_details,_toy_scenario_models,_toy_scenario_start,_toy_scenario_stop,_toy_scenario_decide,_toy_scenario_look,_toy_companion_mesh,_toy_companion_count,_toy_trumbo_rig,_toy_trumbo_pose,_toy_preview_voice,_toy_hand_voice,_toy_voice_ready
    -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,UTF8ToString,stringToNewUTF8,HEAPU8,HEAP16,HEAP32,HEAPF32)
  return()
endif()

# --- The same toy without a browser (ADR 0016) --------------------------------
if(TOY_BUILD_WASI)
  add_executable(toy-host backends/web/src/web_main.cpp backends/web/src/wasi_support.cpp backends/sim/src/sim_board.cpp)
  set_target_properties(toy-host PROPERTIES SUFFIX .wasm)
  target_include_directories(toy-host PRIVATE backends/sim/src)
  target_link_libraries(toy-host PRIVATE toy_core toy_bridge toy_brain)
  target_compile_options(toy-host PRIVATE ${TOY_WARNINGS})
  # The program owns the memory, so that every thread can share it; it starts a
  # thread by calling wasi_thread_start in a second instance of the module.
  target_link_options(toy-host PRIVATE
    -mexec-model=reactor
    LINKER:--import-memory,--export-memory,--shared-memory,--max-memory=1073741824
    LINKER:-z,stack-size=2097152
    LINKER:--export=malloc,--export=free,--export=wasi_thread_start)
  # What backends/rust/src/toy.rs calls.
  foreach(f preload start tick press child_says frame frame_width frame_height drain_audio audio_pending
            speaker_stops take_events status mark_line set_band llm_trace llm_health llm_check details
            scenario_models scenario_start scenario_stop companion_touch companion_mesh use_mic mic_started
            feed_mic set_pitch show_face trumbo_rig trumbo_pose set_power set_display state set_face
            set_lively use_llm preview_voice notes change_note)
    target_link_options(toy-host PRIVATE LINKER:--export=toy_${f})
  endforeach()
  return()
endif()

# --- Front end: the device side of front link v1 (ADR 0005) ----------------
# Portable logic of the ESP32 front-end firmware (backends/esp32), tested here
# on the laptop. Depends on the core's renderers and the brain's JSON reader.
add_library(toy_front STATIC
  front/src/playout.cpp
  front/src/improv.cpp
  front/src/gestures.cpp
  front/src/front_session.cpp
  front/src/front_screen.cpp
  front/src/discovery.cpp)
target_include_directories(toy_front PUBLIC front/include)
target_link_libraries(toy_front PUBLIC toy_core toy_brain)
target_compile_options(toy_front PRIVATE ${TOY_WARNINGS})
# The front end's logic against a real toy-sim --device, without a board.
# Needs the laptop side's WebSocket code (toy_link).
if(TARGET toy_link)
  add_executable(toy-front-host front/tools/front_host_main.cpp)
  target_link_libraries(toy-front-host PRIVATE toy_front toy_link)
  target_compile_options(toy-front-host PRIVATE ${TOY_WARNINGS})
endif()

# --- Simulator backend -------------------------------------------------------
if(TOY_BUILD_SIM)
  # The simulator's page (ADR 0010), built into the executable: the shared
  # interface and wording come from web/public, the rest from backends/sim/ui.
  set(TOY_WEB_PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../web/public")
  file(GLOB TOY_SIM_UI_JS RELATIVE "${TOY_WEB_PUBLIC}" CONFIGURE_DEPENDS "${TOY_WEB_PUBLIC}/sim-ui/*.js")
  set(TOY_UI_PAIRS "")
  set(TOY_UI_DEPENDS "")
  foreach(f ${TOY_SIM_UI_JS} sim-ui/sim-ui.css toy-ui.js toy-hints.js toy-state.js toy-ui.css own-llm.js own-llm-panel.js own-llm.css scenario-lab.js scenarios.json diagnostics.js favicon.svg fur.js trumbo-fur.js characters.js bubo-fur.js pip.js)
    list(APPEND TOY_UI_PAIRS "/${f}=${TOY_WEB_PUBLIC}/${f}")
    list(APPEND TOY_UI_DEPENDS "${TOY_WEB_PUBLIC}/${f}")
  endforeach()
  foreach(f index.html desktop.js)
    list(APPEND TOY_UI_PAIRS "/${f}=${CMAKE_CURRENT_SOURCE_DIR}/backends/sim/ui/${f}")
    list(APPEND TOY_UI_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/backends/sim/ui/${f}")
  endforeach()
  string(REPLACE ";" "|" TOY_UI_PAIRS "${TOY_UI_PAIRS}")
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/ui_files.cpp"
    COMMAND ${CMAKE_COMMAND} "-DFILES=${TOY_UI_PAIRS}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/ui_files.cpp"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed-ui.cmake"
    DEPENDS ${TOY_UI_DEPENDS} tools/embed-ui.cmake VERBATIM)

  add_library(toy_sim_backend STATIC
    backends/sim/src/sim_board.cpp
    backends/sim/src/sim_support.cpp
    backends/sim/src/headless.cpp
    backends/sim/src/sim_speech.cpp
    backends/sim/src/sim_tts.cpp
    backends/sim/src/sim_stt.cpp
    backends/sim/src/sim_tinyasr.cpp
    backends/sim/src/sim_sing.cpp
    backends/sim/src/sim_llm.cpp
    backends/sim/src/sim_models.cpp
    backends/sim/src/sim_device.cpp
    backends/sim/src/sim_link_sim.cpp
    backends/sim/src/sim_actions.cpp
    backends/sim/src/sim_conversation.cpp
    backends/sim/src/sim_scenarios.cpp
    backends/sim/src/sim_page.cpp
    backends/sim/src/sim_perf.cpp
    backends/sim/src/sim_ui_server.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/generated/ui_files.cpp"
    backends/sim/src/sim_cloud_marks.cpp
    backends/sim/src/sim_cloud_runs.cpp)
  find_package(Threads REQUIRED)
  # HTTPS for the LLM understanding: WinHTTP on Windows, libcurl elsewhere
  # (optional: without it the toy uses the offline script).
  if(WIN32)
    target_link_libraries(toy_sim_backend PUBLIC winhttp)
  else()
    find_package(CURL QUIET)
    if(CURL_FOUND)
      target_link_libraries(toy_sim_backend PUBLIC CURL::libcurl)
      target_compile_definitions(toy_sim_backend PRIVATE TOY_SIM_HAS_CURL=1)
    else()
      message(STATUS "toy-sim: libcurl not found; LLM understanding off (offline script only)")
    endif()
  endif()
  target_include_directories(toy_sim_backend PUBLIC backends/sim/src)
  # The commit marks sent to D1 say they came from (read when CMake configures).
  find_package(Git QUIET)
  if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                    OUTPUT_VARIABLE TOY_SIM_GIT_SHA OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  endif()
  if(TOY_SIM_GIT_SHA)
    set_source_files_properties(backends/sim/src/headless.cpp PROPERTIES
                                COMPILE_DEFINITIONS "TOY_SIM_GIT_SHA=\"${TOY_SIM_GIT_SHA}\"")
  endif()
  # sherpa-onnx is loaded at run time; only its C header is needed here.
  target_include_directories(toy_sim_backend PRIVATE backends/sim/third_party)
  target_link_libraries(toy_sim_backend PUBLIC toy_core toy_bridge toy_link Threads::Threads ${CMAKE_DL_LIBS})
  target_compile_options(toy_sim_backend PRIVATE ${TOY_WARNINGS})

  # The same engine, phonemizer and sentence splitter as the AMOLED board, at
  # the commit bench/voice-eval/fetch_deps.sh pins (Apache-2.0). The model files
  # are downloaded by toy/tools/get-tts.
  if(TOY_SIM_TINYVOCA)
    enable_language(C)
    include(FetchContent)
    FetchContent_Declare(tinyvoca
      URL https://github.com/ngxson/tiny-voca-esp32s3/archive/272c24d6842925e659009912ba405b3bc7fb0fa2.tar.gz
      URL_HASH SHA256=ecaca77ceb99881fd26ff45181a0b89f65c67488c8057184b9f1ffbb93bd6cde
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(tinyvoca)
    set(TV_SRC ${tinyvoca_SOURCE_DIR})
    file(GLOB TV_DIZIONE ${TV_SRC}/third_party/dizione/*.cpp)
    add_library(toy_tinyvoca STATIC
      ${TV_SRC}/engine/tv.c ${TV_SRC}/engine/tv_dsp.c ${TV_SRC}/engine/tv_kernels_ref.c
      ${TV_SRC}/firmware/main/sentences.c ${TV_DIZIONE})
    target_include_directories(toy_tinyvoca SYSTEM PUBLIC
      ${TV_SRC}/engine ${TV_SRC}/third_party/dizione ${TV_SRC}/firmware/main)
    set_target_properties(toy_tinyvoca PROPERTIES C_STANDARD 11 CXX_STANDARD 17)
    # Third-party code: no warnings, and optimised even in Debug (the
    # reference kernels are scalar loops).
    target_compile_options(toy_tinyvoca PRIVATE -w -O2)
    target_link_libraries(toy_tinyvoca PUBLIC m)
    target_sources(toy_sim_backend PRIVATE backends/sim/src/sim_tinyvoca.cpp)
    target_link_libraries(toy_sim_backend PUBLIC toy_tinyvoca)
    target_compile_definitions(toy_sim_backend PRIVATE TOY_SIM_HAS_TINYVOCA=1)
  endif()

  set(TOY_SDL_TARGET "")
  if(TOY_SIM_WINDOW)
    find_package(SDL2 CONFIG QUIET)
    if(TARGET SDL2::SDL2)
      set(TOY_SDL_TARGET SDL2::SDL2)
      message(STATUS "toy-sim: using installed SDL2 ${SDL2_VERSION}")
    elseif(TOY_FETCH_SDL2)
      message(STATUS "toy-sim: SDL2 not found, downloading SDL 2.30.10")
      include(FetchContent)
      set(SDL_SHARED OFF CACHE BOOL "" FORCE)
      set(SDL_STATIC ON CACHE BOOL "" FORCE)
      set(SDL_TEST OFF CACHE BOOL "" FORCE)
      set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
      FetchContent_Declare(SDL2
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.10/SDL2-2.30.10.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
      FetchContent_MakeAvailable(SDL2)
      set(TOY_SDL_TARGET SDL2::SDL2-static)
    else()
      message(WARNING "toy-sim: SDL2 not found and TOY_FETCH_SDL2=OFF; building headless only")
    endif()
  endif()

  set(TOY_SIM_SOURCES backends/sim/src/main.cpp)
  if(TOY_SDL_TARGET)
    set(TOY_FUR_JS "${CMAKE_CURRENT_SOURCE_DIR}/../web/public/fur.js")
    set(TOY_FUR_SHADERS "${CMAKE_CURRENT_BINARY_DIR}/generated/fur_shaders.hpp")
    add_custom_command(OUTPUT "${TOY_FUR_SHADERS}"
      COMMAND ${CMAKE_COMMAND} "-DFUR_JS=${TOY_FUR_JS}" "-DOUT=${TOY_FUR_SHADERS}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/fur-shaders.cmake"
      DEPENDS "${TOY_FUR_JS}" tools/fur-shaders.cmake VERBATIM)
    add_library(toy_sim_fur STATIC backends/sim/src/sim_fur.cpp "${TOY_FUR_SHADERS}")
    target_include_directories(toy_sim_fur PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(toy_sim_fur PUBLIC ${TOY_SDL_TARGET})
    target_compile_features(toy_sim_fur PUBLIC cxx_std_17)
    target_compile_options(toy_sim_fur PRIVATE ${TOY_WARNINGS})
    list(APPEND TOY_SIM_SOURCES backends/sim/src/sdl_window.cpp)
  endif()
  add_executable(toy-sim ${TOY_SIM_SOURCES})
  target_link_libraries(toy-sim PRIVATE toy_sim_backend)
  if(WIN32)
    target_link_libraries(toy-sim PRIVATE shell32)  # CommandLineToArgvW: UTF-8 arguments
  endif()
  target_compile_options(toy-sim PRIVATE ${TOY_WARNINGS})
  if(TOY_SDL_TARGET)
    target_link_libraries(toy-sim PRIVATE toy_sim_fur ${TOY_SDL_TARGET})
    target_compile_definitions(toy-sim PRIVATE TOY_SIM_HAS_SDL=1)
  else()
    target_compile_definitions(toy-sim PRIVATE TOY_SIM_HAS_SDL=0)
  endif()

  # A stand-in for the ESP32 front device: try device mode with no hardware.
  add_executable(toy-fake-device link/tools/fake_device_main.cpp)
  target_link_libraries(toy-fake-device PRIVATE toy_sim_backend)
  target_compile_options(toy-fake-device PRIVATE ${TOY_WARNINGS})
endif()

# --- Tests -------------------------------------------------------------------
if(TOY_BUILD_TESTS AND TOY_BUILD_SIM)
  enable_testing()
  add_executable(toy_companion3d_tests tests/companion3d_tests.cpp)
  target_compile_options(toy_companion3d_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME companion3d COMMAND toy_companion3d_tests)
  if(TARGET toy_sim_fur)
    # Draws the fur when there is a screen and OpenGL 3.3, else reports "skipped".
    add_executable(toy_fur_tests tests/fur_tests.cpp)
    target_link_libraries(toy_fur_tests PRIVATE toy_sim_fur)
    target_compile_options(toy_fur_tests PRIVATE ${TOY_WARNINGS})
    add_test(NAME fur COMMAND toy_fur_tests)
    set_tests_properties(fur PROPERTIES SKIP_RETURN_CODE 77 PROCESSORS 2)  # software OpenGL draws on several cores
  endif()
  add_executable(toy_core_tests tests/core_tests.cpp)
  target_link_libraries(toy_core_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_core_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME core COMMAND toy_core_tests)

  add_executable(toy_duplex_tests tests/duplex_tests.cpp)
  target_link_libraries(toy_duplex_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_duplex_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME duplex COMMAND toy_duplex_tests)

  add_executable(toy_brain_tests tests/brain_tests.cpp)
  target_link_libraries(toy_brain_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_brain_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME brain COMMAND toy_brain_tests)

  add_executable(toy_songs_tests tests/songs_tests.cpp)
  target_link_libraries(toy_songs_tests PRIVATE toy_brain)
  target_compile_options(toy_songs_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME songs COMMAND toy_songs_tests)

  add_executable(toy_wording_tests tests/wording_tests.cpp)
  target_link_libraries(toy_wording_tests PRIVATE toy_brain)
  target_compile_options(toy_wording_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME wording COMMAND toy_wording_tests)

  add_executable(toy_leads_tests tests/leads_tests.cpp)
  target_link_libraries(toy_leads_tests PRIVATE toy_brain)
  target_compile_options(toy_leads_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME leads COMMAND toy_leads_tests)

  add_executable(toy_memory_tests tests/memory_tests.cpp)
  target_link_libraries(toy_memory_tests PRIVATE toy_brain)
  target_compile_options(toy_memory_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME memory COMMAND toy_memory_tests)
  add_executable(toy_practice_tests tests/practice_tests.cpp)
  target_link_libraries(toy_practice_tests PRIVATE toy_brain)
  target_compile_options(toy_practice_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME practice COMMAND toy_practice_tests)

  add_executable(toy_homework_tests tests/homework_tests.cpp)
  target_link_libraries(toy_homework_tests PRIVATE toy_brain)
  target_compile_options(toy_homework_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME homework COMMAND toy_homework_tests)

  add_executable(toy_state_tests tests/state_tests.cpp)
  target_link_libraries(toy_state_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_state_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME state COMMAND toy_state_tests)

  # How well old facts are found, against the memory before ADR 0017. --check
  # fails when it finds fewer than it did when it was built; times are printed only.
  add_executable(toy_memory_bench tests/memory_bench.cpp)
  target_link_libraries(toy_memory_bench PRIVATE toy_brain)
  target_compile_options(toy_memory_bench PRIVATE ${TOY_WARNINGS})
  add_test(NAME memory_bench COMMAND toy_memory_bench --check)

  add_executable(toy_llm_tests tests/llm_tests.cpp)
  target_link_libraries(toy_llm_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_llm_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME llm COMMAND toy_llm_tests)

  add_executable(toy_local_llm_tests tests/local_llm_tests.cpp)
  target_link_libraries(toy_local_llm_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_local_llm_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME local_llm COMMAND toy_local_llm_tests)
  add_executable(toy_models_tests tests/models_tests.cpp)
  target_link_libraries(toy_models_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_models_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME models COMMAND toy_models_tests)

  add_executable(toy_scenario_tests tests/scenario_tests.cpp)
  target_link_libraries(toy_scenario_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_scenario_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME scenarios COMMAND toy_scenario_tests ${CMAKE_CURRENT_SOURCE_DIR}/../web/public/scenarios.json)

  add_executable(toy_perf_tests tests/perf_tests.cpp)
  target_link_libraries(toy_perf_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_perf_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME perf COMMAND toy_perf_tests ${CMAKE_CURRENT_BINARY_DIR})

  add_executable(toy_front_tests tests/front_tests.cpp)
  target_link_libraries(toy_front_tests PRIVATE toy_front)
  target_compile_options(toy_front_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME front COMMAND toy_front_tests)

  # The front end's own logic (toy-front-host) against toy-sim in device mode.
  if(TARGET toy-front-host)
    add_test(NAME sim_device_front
      COMMAND ${CMAKE_COMMAND} -DSIM=$<TARGET_FILE:toy-sim> -DFRONT=$<TARGET_FILE:toy-front-host>
              -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/device_front_run.cmake)
  endif()

  add_executable(toy_device_link_tests tests/device_link_tests.cpp)
  target_link_libraries(toy_device_link_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_device_link_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME device_link COMMAND toy_device_link_tests)

  add_executable(toy_sim_ui_tests tests/sim_ui_tests.cpp)
  target_link_libraries(toy_sim_ui_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_sim_ui_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME sim_ui COMMAND toy_sim_ui_tests)
  add_executable(toy_sim_page_tests tests/sim_page_tests.cpp)
  target_link_libraries(toy_sim_page_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_sim_page_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME sim_page COMMAND toy_sim_page_tests)
  add_executable(toy_cloud_marks_tests tests/cloud_marks_tests.cpp)
  target_link_libraries(toy_cloud_marks_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_cloud_marks_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME cloud_marks COMMAND toy_cloud_marks_tests)
  add_executable(toy_cloud_runs_tests tests/cloud_runs_tests.cpp)
  target_link_libraries(toy_cloud_runs_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_cloud_runs_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME cloud_runs COMMAND toy_cloud_runs_tests)

  # toy-sim in device mode and the fake device as two processes, over loopback.
  add_test(NAME sim_device_fake
    COMMAND ${CMAKE_COMMAND} -DSIM=$<TARGET_FILE:toy-sim> -DFAKE=$<TARGET_FILE:toy-fake-device>
            -DOUT=${CMAKE_CURRENT_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/device_fake_run.cmake)
  # --laptop-speaker with no device linked: the voice crosses the link model.
  add_test(NAME sim_device_link_model
    COMMAND toy-sim --headless --storage "" --brain parrot --device --device-port 18768 --no-discovery
            --laptop-speaker --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/squeeze_once.txt --duration 6000)
  set_tests_properties(sim_device_link_model PROPERTIES
    PASS_REGULAR_EXPRESSION "sim link: reply [0-9.]+ s, first sound after [0-9]+ ms.*summary mode=idle .* turns=1 ")
  add_test(NAME sim_device_laptop_speaker
    COMMAND ${CMAKE_COMMAND} -DSIM=$<TARGET_FILE:toy-sim> -DFAKE=$<TARGET_FILE:toy-fake-device> -DLAPTOP_SPEAKER=1
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/laptop-speaker -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/device_fake_run.cmake)

  add_executable(toy_voice_tests tests/voice_tests.cpp)
  target_link_libraries(toy_voice_tests PRIVATE toy_sim_backend)
  target_compile_options(toy_voice_tests PRIVATE ${TOY_WARNINGS})
  add_test(NAME voice COMMAND toy_voice_tests)

  # The whole simulator, headless, on a scripted session.
  add_test(NAME sim_headless_turn
    COMMAND toy-sim --headless --storage "" --brain parrot --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/turn.txt
            --screenshot ${CMAKE_CURRENT_BINARY_DIR}/turn.png
            --speaker-wav ${CMAKE_CURRENT_BINARY_DIR}/turn.wav)
  set_tests_properties(sim_headless_turn PROPERTIES
    PASS_REGULAR_EXPRESSION "summary mode=idle .* turns=1 .*speaker_samples=(1[6-9]|2[0-9])[0-9][0-9][0-9] ")
  add_test(NAME sim_headless_rect
    COMMAND toy-sim --headless --storage "" --brain parrot --preset st7789 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/mechanics.txt)
  set_tests_properties(sim_headless_rect PROPERTIES
    PASS_REGULAR_EXPRESSION "summary mode=resting eyes=hot .* display=320x240")

  # The goggle eye face with its info and text panels.
  add_test(NAME sim_headless_eye
    COMMAND toy-sim --headless --storage "" --brain parrot --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/eye.txt
            --screenshot ${CMAKE_CURRENT_BINARY_DIR}/eye-end.png)
  set_tests_properties(sim_headless_eye PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PASS_REGULAR_EXPRESSION "summary mode=idle .* turns=1 face=eye panel=face"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")

  # Asking for real speech recognition without the downloaded files fails cleanly.
  add_test(NAME sim_stt_missing
    COMMAND toy-sim --headless --storage "" --stt sherpa --stt-dir ${CMAKE_CURRENT_BINARY_DIR}/no-stt --duration 10)
  set_tests_properties(sim_stt_missing PROPERTIES PASS_REGULAR_EXPRESSION "run toy/tools/get-stt")
  add_test(NAME sim_tinyasr_missing
    COMMAND toy-sim --headless --storage "" --stt tinyasr --stt-dir ${CMAKE_CURRENT_BINARY_DIR}/no-stt --duration 10)
  set_tests_properties(sim_tinyasr_missing PROPERTIES PASS_REGULAR_EXPRESSION "run toy/tools/get-stt with --tinyasr")
  # No voicebank: the toy says how to get one and sings with its speaking voice.
  add_test(NAME sim_sing_missing
    COMMAND toy-sim --headless --storage "" --voice babble --sing 2 --sing-dir ${CMAKE_CURRENT_BINARY_DIR}/no-sing)
  set_tests_properties(sim_sing_missing PROPERTIES
    PASS_REGULAR_EXPRESSION "run toy/tools/get-sing.*sing .*voice=babble")

  # An unknown voice id fails cleanly; babble is always there.
  add_test(NAME sim_voice_unknown
    COMMAND toy-sim --headless --storage "" --voice no-such-voice --tts-dir ${CMAKE_CURRENT_BINARY_DIR}/no-tts --duration 10)
  set_tests_properties(sim_voice_unknown PROPERTIES PASS_REGULAR_EXPRESSION "no voice \"no-such-voice\"")
  add_test(NAME sim_voice_say
    COMMAND toy-sim --headless --storage "" --voice babble --say "Привет" --tts-dir ${CMAKE_CURRENT_BINARY_DIR}/no-tts)
  set_tests_properties(sim_voice_say PROPERTIES PASS_REGULAR_EXPRESSION "say voice=babble lang=ru audio=0\\.[0-9]+ s")

  # Nothing stored yet: --show-memory says so and exits.
  add_test(NAME sim_show_memory COMMAND toy-sim --headless --storage "" --show-memory)
  set_tests_properties(sim_show_memory PROPERTIES PASS_REGULAR_EXPRESSION "does not know anyone yet")

  # One toy's state into another's folder (ADR 0019), and a file that is none.
  add_test(NAME sim_state_files
    COMMAND ${CMAKE_COMMAND} -DSIM=$<TARGET_FILE:toy-sim> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/state-files
            -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/intro_ru.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/state_files_run.cmake)

  # The introduction scenario, headless, in Russian and in English.
  add_test(NAME sim_intro_ru
    COMMAND toy-sim --headless --storage "" --lang ru --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/intro_ru.txt
            --screenshot ${CMAKE_CURRENT_BINARY_DIR}/intro-ru-end.png)
  set_tests_properties(sim_intro_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "summary mode=idle .* brain=intro step=done lang=ru .* age=5 colour=blue .*scene=celebrate"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # Varied wordings at a given time of day (ADR 0012), repeatable by seed.
  add_test(NAME sim_talk_ru
    COMMAND toy-sim --headless --storage "" --lang ru --seed 5 --now 2026-12-23T08:10
            --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/talk_ru.txt)
  set_tests_properties(sim_talk_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "утр.*child +пока, Киса.*Андрей.*child=\"Андрей\" toy=\"Киса\"")

  add_test(NAME sim_games_ru
    COMMAND toy-sim --headless --storage "" --lang ru --status --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/games_ru.txt)
  set_tests_properties(sim_games_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "toy +Слушай загадку.*toy +Это .*Сыграем ещё.*toy +[^\n]*Рассказать ещё.*toy +Я называю слово.*Это едят\\?"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # Singing games (docs/research/singing-games.md).
  add_test(NAME sim_songs_ru
    COMMAND toy-sim --headless --storage "" --lang ru --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/songs_ru.txt)
  set_tests_properties(sim_songs_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "toy +Споём «Зайка серенький».*toy +Да! И ушами.*toy +Спою тебе колыбельную.*Сладких снов.*toy +Слушай мелодию!.*toy +Споём песенку маме!"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # Talking without a squeeze (ADR 0011): answers in the open window, a word
  # over the toy, a sound with no words, an early answer and "подожди".
  add_test(NAME sim_duplex_ru
    COMMAND toy-sim --headless --storage "" --lang ru --duplex on --mic silence
            --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/duplex_ru.txt)
  set_tests_properties(sim_duplex_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "it stopped: go on.*Повтори, пожалуйста.*it stopped: turn.*Ура!.*it stopped: turn.*5 лет!.*it stopped: hush.*Хорошо, слушаю тебя.*Синий!.*Котики.*it stopped: hush"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # Singing together, step 1 (ADR 0009): gaps heard without a squeeze.
  add_test(NAME sim_songs_hands_free_silent_ru
    COMMAND toy-sim --headless --storage "" --lang ru --hands-free on --mic silence
            --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/songs_hands_free_ru.txt)
  set_tests_properties(sim_songs_hands_free_silent_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "toy +Споём «Зайка серенький»! Я пою, а ты допевай слово в конце строчки. Зайка серенький\n[^\n]*toy +сидит И ушами\n[^\n]*toy +шевелит Вот так"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:|Сожми лапку, когда поёшь")
  add_test(NAME sim_songs_hands_free_sung_ru
    COMMAND toy-sim --headless --storage "" --lang ru --hands-free on --mic tone
            --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/songs_hands_free_ru.txt)
  set_tests_properties(sim_songs_hands_free_sung_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "child +\\(sang, no words caught\\)\n[^\n]*toy +Да! И ушами"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  add_test(NAME sim_songs_together_ru
    COMMAND toy-sim --headless --storage "" --lang ru --hands-free on --mic tone
            --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/songs_together_ru.txt)
  set_tests_properties(sim_songs_together_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "toy +Давай споём вместе «Зайка серенький»![^\n]*Как здорово мы спели вместе![^\n]*\n[^\n]*child +\\(sang together: listening, echo [^,]+ dB, child [0-9.]+ s, down [1-9]"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # Written conversations from the command line (ADR 0014), with no model.
  add_test(NAME sim_scenarios COMMAND toy-sim --scenarios games-ru,private-en --storage "")
  set_tests_properties(sim_scenarios PROPERTIES FAIL_REGULAR_EXPRESSION "stopped")
  # Age bands and a grown-up's mark (ADR 0003).
  add_test(NAME sim_marks_ru
    COMMAND toy-sim --headless --storage "" --lang ru --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/marks_ru.txt)
  set_tests_properties(sim_marks_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "toy +У меня в голове число от одного до трёх.*mark +marked not funny for the family: [^\n]*\\[joke\\.ru\\.[0-9]+\\].*toy +У меня в голове число от одного до двадцати.*summary .*band=7-8 marks=1"
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # A mark on an earlier line (the window's conversation log, L).
  add_test(NAME sim_mark_earlier_ru
    COMMAND toy-sim --headless --storage "" --lang ru --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/mark_earlier_ru.txt)
  set_tests_properties(sim_mark_earlier_ru PROPERTIES
    PASS_REGULAR_EXPRESSION "that line is too old to mark.*mark +marked too hard for Маша: \"Тебя зовут Маша\\? Правильно\\?\" \\[script\\].*marks=1")
  add_test(NAME sim_intro_en
    COMMAND toy-sim --headless --storage "" --lang en --preset st7789 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/intro_en.txt
            --screenshot ${CMAKE_CURRENT_BINARY_DIR}/intro-en-end.png)
  set_tests_properties(sim_intro_en PROPERTIES
    PASS_REGULAR_EXPRESSION "summary mode=idle .* brain=intro step=done lang=en child=\"Sam\" toy=\"Mister Fluffy\" age=6 colour=green animal=\"dogs\""
    FAIL_REGULAR_EXPRESSION "toy-sim: [0-9]+ ms:")
  # The longest first, so that a parallel run does not end waiting for one of them.
  foreach(t fur core device_link sim_device_front sim_device_fake sim_device_laptop_speaker sim_intro_ru sim_intro_en sim_songs_ru)
    if(TEST ${t})
      set_tests_properties(${t} PROPERTIES COST 100)
    endif()
  endforeach()
endif()
