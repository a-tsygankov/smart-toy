# Runs toy-sim in device mode (headless, parrot brain) and toy-fake-device at
# the same time over loopback, and checks both ends. execute_process with two
# COMMANDs starts them together (as a pipe; neither reads its input).
# With -DLAPTOP_SPEAKER=1 toy-sim keeps the voice on the PC (--laptop-speaker):
# the device still listens, but no speaker audio goes to it.
if(LAPTOP_SPEAKER)
  set(PORT 18767)
  set(EXTRA --laptop-speaker)
  set(TURNS 1)  # the fake device waits for each reply's audio, which stays on the PC
else()
  set(TURNS 2)
  set(PORT 18765)
  set(EXTRA "")
endif()
file(MAKE_DIRECTORY ${OUT})
execute_process(
  COMMAND ${FAKE} --host 127.0.0.1 --port ${PORT} --connect-wait 8000 --hold 1200 --turns ${TURNS} --quiet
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
if(NOT fake_rc EQUAL 0 AND NOT LAPTOP_SPEAKER)
  message(FATAL_ERROR "toy-fake-device failed (${fake_rc})")
endif()
if(NOT sim_rc EQUAL 0)
  message(FATAL_ERROR "toy-sim failed (${sim_rc})")
endif()
if(NOT out MATCHES "device: connected: fake-device")
  message(FATAL_ERROR "toy-sim never saw the device")
endif()
if(LAPTOP_SPEAKER)
  if(NOT out MATCHES "device_summary .* mic_samples=[1-9][0-9][0-9][0-9][0-9]+ speaker_samples_sent=0 connections=1")
    message(FATAL_ERROR "with --laptop-speaker: mic audio up, no speaker audio down expected")
  endif()
  if(NOT out MATCHES "summary mode=idle .* turns=1 ")
    message(FATAL_ERROR "the toy did not answer the device")
  endif()
  if(NOT out MATCHES "speaker_samples=[1-9][0-9][0-9][0-9][0-9]+")
    message(FATAL_ERROR "the PC did not play the voice")
  endif()
  # The voice crossed the simulated link and device speaker buffer.
  if(NOT out MATCHES "sim link: reply [0-9.]+ s, first sound after [0-9]+ ms, underruns [0-9]+")
    message(FATAL_ERROR "with --laptop-speaker: no simulated link report")
  endif()
  return()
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
