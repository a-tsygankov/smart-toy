# Runs toy-sim in device mode (headless, parrot brain) and toy-fake-device at
# the same time over loopback, and checks both ends. execute_process with two
# COMMANDs starts them together (as a pipe; neither reads its input).
# With -DLAPTOP_SPEAKER=1 toy-sim also plays the voice on the PC
# (--laptop-speaker): it still streams to the device, and the PC takes each
# sample as the device plays it.
if(LAPTOP_SPEAKER)
  set(PORT 18767)
  set(EXTRA --laptop-speaker)
else()
  set(PORT 18765)
  set(EXTRA "")
endif()
file(MAKE_DIRECTORY ${OUT})
execute_process(
  COMMAND ${FAKE} --host 127.0.0.1 --port ${PORT} --connect-wait 8000 --hold 1200 --turns 2 --quiet
          --out ${OUT}/device-reply.wav
  COMMAND ${SIM} --headless --storage "" --brain parrot --device --device-port ${PORT} --no-discovery
          --device-name ctest --duration 12000 --status ${EXTRA}
  RESULTS_VARIABLE results
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err
  TIMEOUT 60)
message("${out}")
message("${err}")
list(GET results 0 fake_rc)
list(GET results 1 sim_rc)
if(NOT fake_rc EQUAL 0)
  message(FATAL_ERROR "toy-fake-device failed (${fake_rc})")
endif()
if(NOT sim_rc EQUAL 0)
  message(FATAL_ERROR "toy-sim failed (${sim_rc})")
endif()
if(NOT out MATCHES "device: connected: fake-device")
  message(FATAL_ERROR "toy-sim never saw the device")
endif()
if(NOT out MATCHES "device_summary .* mic_samples=[1-9][0-9][0-9][0-9][0-9]+ speaker_samples_sent=[1-9][0-9][0-9][0-9][0-9]+ connections=1")
  message(FATAL_ERROR "no audio both ways")
endif()
if(NOT out MATCHES "summary mode=idle .* turns=2 ")
  message(FATAL_ERROR "the toy did not take two turns")
endif()
file(SIZE ${OUT}/device-reply.wav wav_size)
if(wav_size LESS 40000)
  message(FATAL_ERROR "reply WAV too small (${wav_size} bytes)")
endif()
if(LAPTOP_SPEAKER)
  # Played on the PC as the device played it: nearly all that was sent.
  if(NOT out MATCHES "speaker_samples_sent=([0-9]+) connections=1 laptop_samples=([0-9]+)")
    message(FATAL_ERROR "no laptop_samples in the device summary")
  endif()
  set(sent ${CMAKE_MATCH_1})
  set(laptop ${CMAKE_MATCH_2})
  math(EXPR floor "${sent} * 3 / 4")  # the last reply may still be in flight at the end
  if(laptop LESS floor OR laptop EQUAL 0)
    message(FATAL_ERROR "the PC played ${laptop} of ${sent} samples sent to the device")
  endif()
endif()
