# Runs toy-sim in device mode (headless, parrot brain) and toy-front-host, the
# ESP32 firmware's portable logic, over loopback; checks a full squeeze turn
# both ways: mic frames up, the reply's audio down and played, face messages.
set(PORT 18766)
execute_process(
  COMMAND ${FRONT} --host 127.0.0.1 --port ${PORT} --connect-wait 8000 --hold 1200 --gap 2500 --turns 2
  COMMAND ${SIM} --headless --storage "" --brain parrot --device --device-port ${PORT} --no-discovery
          --device-name ctest --duration 14000 --status
  RESULTS_VARIABLE results
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err
  TIMEOUT 60)
message("${out}")
message("${err}")
list(GET results 0 front_rc)
list(GET results 1 sim_rc)
if(NOT front_rc EQUAL 0)
  message(FATAL_ERROR "toy-front-host failed (${front_rc})")
endif()
if(NOT sim_rc EQUAL 0)
  message(FATAL_ERROR "toy-sim failed (${sim_rc})")
endif()
if(NOT out MATCHES "device: connected: front-host")
  message(FATAL_ERROR "toy-sim never saw the front end")
endif()
if(NOT err MATCHES "front_summary welcomed=1 turns=2 mic_samples=[1-9][0-9][0-9][0-9][0-9]+ heard_samples=[1-9][0-9][0-9][0-9][0-9]+ eye_messages=[1-9]")
  message(FATAL_ERROR "the front end did not send and play audio both ways")
endif()
if(NOT err MATCHES "bad_messages=0")
  message(FATAL_ERROR "the front end could not parse a laptop message")
endif()
if(NOT out MATCHES "summary mode=idle .* turns=2 ")
  message(FATAL_ERROR "the toy did not take two turns")
endif()
