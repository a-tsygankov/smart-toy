# Runs toy-sim in device mode (headless, parrot brain) and toy-fake-device at
# the same time over loopback, and checks both ends. execute_process with two
# COMMANDs starts them together (as a pipe; neither reads its input).
set(PORT 18765)
execute_process(
  COMMAND ${FAKE} --host 127.0.0.1 --port ${PORT} --connect-wait 8000 --hold 1200 --turns 2 --quiet
          --out ${OUT}/device-reply.wav
  COMMAND ${SIM} --headless --storage "" --brain parrot --device --device-port ${PORT} --no-discovery
          --device-name ctest --duration 12000 --status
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
