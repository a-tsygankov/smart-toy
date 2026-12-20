# ESP32 front end: the round AMOLED board as the simulator's face, ears and voice

Firmware for the **Waveshare ESP32-S3-Touch-AMOLED-1.75** (the board from the [voice bench](../../../bench/voice-eval/README.md), 466×466 round AMOLED, two mics, speaker codec, touch). It joins the home Wi-Fi, finds `toy-sim --device` on the laptop and becomes its front end over [front link v1](../../../docs/protocols/front-link-v1.md) ([ADR 0005](../../../docs/adr/0005-device-front-end.md)): microphone up, speaker down, face drawn on the device, touches and the BOOT key reported. The toy core and the brain keep running on the laptop.

Version **0.1.0**. Builds with ESP-IDF 5.5 (checked with 5.5.7; CI builds every push). **Not yet run on the board**: see [What is not verified](#what-is-not-verified).

## What it does

| | |
|---|---|
| Wi-Fi | Joins the first reachable of up to 3 stored networks; modem sleep `MIN_MODEM` while linked, `MAX_MODEM` otherwise |
| Provisioning | [Improv Wi-Fi serial](https://www.improv-wifi.com/serial/) on the USB port (browser via ESP Web Tools, or `toy/tools/provision-front.py`), plus `front ...` text commands |
| Finding the laptop | A stored `host[:port]` first, otherwise the UDP beacon/probe on port 47800 |
| Link | WebSocket client to `ws://<laptop>:8765/v1/device`; reconnects with backoff 0.5, 1, 2, 4, 8 s (±20 %), 8 s after `busy` |
| Microphone | 16 kHz, first of the two mics, 20 ms frames only while the laptop has the mic on |
| Speaker | 2 s playout buffer, starts after 60 ms or the last frame, reports `speaker_status` every 100 ms; a stop flushes it at once |
| Face | Drawn on the device at 233×233 and doubled to 466×466, about 20 fps: the core's `plush` and `classic` renderers, blinks and glances between messages, the mouth from the audio actually playing, scene, caption, `sysinfo` and `text` pages, a red dot while sending microphone audio |
| Own screens | "Connect me", "Wi-Fi…", "Looking for the laptop…", "Connecting to …" with a sleepy face; info page on a 2 s BOOT hold |
| Inputs | Touch: press/release = `squeeze_down`/`squeeze_up`, plus `tap`, `long_press`, double tap = `stop`. BOOT: squeeze while held |
| Mechanics | One hobby servo for `motor ear` if `TOY_FRONT_SERVO_GPIO` is set (off by default); every motor stops on `stop` and on link loss |

The link logic is portable C++17 in [`toy/front`](../../front) and is the same code the laptop tests run: `toy_front_tests` (unit tests) and `sim_device_front`, which runs it as `toy-front-host` against a real `toy-sim --device` for two squeeze turns with audio both ways. The files here are only the hardware and ESP-IDF glue:

```
main/app_main.cpp        tasks and the app loop (Wi-Fi/laptop state, messages, inputs, drawing)
main/board.cpp           display (CO5300 QSPI), audio (ES8311 + ES7210, one I2S at 16 kHz), touch (CST9217),
                         BOOT key, temperature, servo; pins and panel init from the board's BSP 3.0.1
main/wifi.cpp            station mode, stored networks, scan
main/serial_console.cpp  Improv Wi-Fi serial and "front ..." commands on the USB port
main/discovery.cpp       UDP beacon and probe
main/ws_link.cpp         esp_websocket_client wrapper
main/settings.cpp        NVS namespace "front"
```

## Build and flash

Windows, with the [ESP-IDF 5.5 installer](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/get-started/windows-setup.html) ("ESP-IDF 5.5 PowerShell" from the Start menu):

```powershell
cd C:\Workspaces\smart-toy\toy\backends\esp32
idf.py set-target esp32s3
idf.py build
idf.py -p COM5 flash monitor        # the board's USB-C port; find COMx in Device Manager
```

The first build downloads the drivers from the ESP Component Registry (`main/idf_component.yml`). Each CI run also uploads the built binaries as the `toy-front-esp32s3` artifact.

## First start

1. **Wi-Fi.** With nothing stored the screen says "Connect me". Close `idf.py monitor` (it holds the port), then:
   ```powershell
   pip install pyserial
   python toy\tools\provision-front.py --port COM5 --ssid "Home" --password "secret"
   ```
   or open an [ESP Web Tools](https://esphome.github.io/esp-web-tools/) page that supports Improv in Chrome or Edge. The network is stored; up to three are kept.
2. **Laptop.** Start `toy-sim --device` (from the laptop thread's build) on the same network and allow it through the Windows firewall for private networks (TCP 8765, UDP 47800). The device finds it by its beacon. If the beacon cannot get through (guest networks, some mesh routers), give the address once:
   ```powershell
   python toy\tools\provision-front.py --port COM5 --host 192.168.1.20 --token <token from toy-sim>
   ```
   then press RESET.
3. **Talk.** Hold the screen (or BOOT) while speaking, let go to send. Double tap stops the toy talking.

Serial commands (115200 baud, any terminal, one per line): `front info`, `front host <ip[:port]>` (`-` clears), `front token <hex>`, `front name <name>`, `front volmax <1-100>`, `front wifi <ssid> [password]`, `front wipe`. Holding BOOT for 10 s while powering on also forgets everything.

## What is not verified

Everything below needs the board on the bench; each is a pending item in the [journal](../../../docs/journal.md).

- **Display colours and frame time.** Pixels are sent high byte first (`kSwapBytes` in `board.cpp`); if faces come out blue-tinted, flip it. Drawing at 233×233 plus a 466×466 transfer is expected at roughly 40–60 ms per frame; measure it and lower `kFrameMs` or move drawing to the second core if it is slower.
- **Audio levels.** Mic gain 30 dB and speaker volume 70 % are the bench's values; the bench never heard its speaker because none was attached.
- **Touch orientation.** Only press/release is used, so mirroring does not matter yet.
- **Wi-Fi latency.** Stop-to-silence, squeeze-to-first-frame and mic-to-laptop from the spec's latency table; `esp_websocket_client` does not expose `TCP_NODELAY`, so check the uplink delay.
- **Battery.** This board's battery gauge is not read; `status` reports temperature, RSSI and free memory only.
- **IMU and PWR key.** `shake`, `pickup` and the PWR short press for `stop` are not implemented.
