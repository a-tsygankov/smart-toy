# ONNX Runtime C API headers

`onnxruntime_c_api.h`, `onnxruntime_error_code.h` and `onnxruntime_ep_c_api.h` are
copied unchanged from [microsoft/onnxruntime](https://github.com/microsoft/onnxruntime)
tag `v1.28.2`, licensed under the MIT License (see `LICENSE`).
Copyright (c) Microsoft Corporation.

`toy-sim` only uses the declarations. The DiffSinger singer (`src/sim_sing.cpp`)
loads the ONNX Runtime library that ships with sherpa-onnx (`.toy-sim/stt/lib`,
downloaded by `toy/tools/get-stt.*`) at run time and asks for API version 16,
so the headers must be the same release as that library or newer. Update them
together with sherpa-onnx.
