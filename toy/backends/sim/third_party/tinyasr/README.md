# TinyASR C API header

`tinyasr.h` is copied unchanged (apart from a two-line note at the top) from
[dkaraush/tinyasr](https://github.com/dkaraush/tinyasr) commit
`c2e03f26442ab2e4b9e14c3919a85eede2f86d84`, licensed under the Apache License 2.0
(`LICENSE`).

`LICENSE.silero-vad` belongs to the speech detector that comes with the model
([Silero VAD](https://github.com/snakers4/silero-vad), MIT). `get-stt` puts it
beside the downloaded files.

`toy-sim` only uses its declarations and loads the library at run time. The
commit must match the one in `toy/tools/get-stt.sh`, `toy/tools/get-stt.ps1` and
`web/listen-files.mjs`. Update all of them together.
