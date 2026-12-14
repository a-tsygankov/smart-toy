# sherpa-onnx C API header

`c-api.h` is copied unchanged (apart from a three-line note at the top) from
[k2-fsa/sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) tag `v2.0.4`,
licensed under the Apache License 2.0. Copyright (c) 2023 Xiaomi Corporation.

`toy-sim` only uses its declarations and loads `sherpa-onnx-c-api` at run time,
so the struct layout must match the library version that `toy/tools/get-stt.ps1`
and `toy/tools/get-stt.sh` download. Update both together.
