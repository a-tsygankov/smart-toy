# tiny-voca-ru Supertonic: how the voices were built

`toy/voices/tiny-voca-ru-supertonic/` holds tiny-voca-ru (4.5M parameters)
fine-tuned on Russian speech from Supertonic 3's five female voices, F1–F5,
as one multi-speaker model: `model.onnx` (fp32, 21 MB) and `int8/model.onnx`
(8 MB). The `.onnx` files are in Git LFS (`git lfs pull`); `toy/tools/get-tts.sh`
copies them to `.toy-sim/tts/`, where toy-sim finds them.

Rebuilding takes about 2 hours on an Apple M-series Mac, so the result is
committed. To retrain: `toy/tools/get-tts.sh` once (for Supertonic 3), then

    toy/tools/train-tinyvoca-supertonic/train.sh

It works in `.toy-sim/train/supertonic-f/` and resumes where it stopped.

| Stage | What | Time (M4 Max) |
|---|---|---|
| render | `render.py`: 4,000 sentences × 5 voices with Supertonic 3 (sherpa-onnx 2.0.4, 8 steps, speed 1.15, silence 0.2, trimmed at −50 dB) | 31 min, 14 jobs |
| prepare | `make_meta.py`, `tiny-voca-ru-prepare` (pitch, wav2vec2 alignment check), `merge.py`; 2,000 sentences, 19% of clips rejected | 13 min, 6 jobs |
| train | `train_mps.py` (`tiny-voca-ru-train` with the vocoder's float64 phase code on the CPU, since MPS has no float64): 5,000 steps from `egnch/tiny-voca-ru` @ 4065388, new voices initialised from F | 68 min on MPS |
| export | `tiny-voca-ru-export`, then int8 with onnxruntime `quantize_dynamic` (MatMul, Gemm, Conv) | 1 min |

`sentences.txt` came from the Tatoeba export by `pick.py` (seed 20261220);
`SOURCES.txt` says where from. Word error rate (Parakeet v3, 80 unseen
lines): 0.6–1.6% (int8 0.8–1.4%), against 2.2–5.1% for Supertonic F1–F5.

**Licences.** The weights are a Derivative of Supertonic 3 and are under its
OpenRAIL-M licence (`toy/voices/tiny-voca-ru-supertonic/LICENSE`, `NOTICE`):
pass on the licence and its Attachment A use restrictions. They start from
egnch/tiny-voca-ru, whose weights and code are Apache-2.0 (`LICENSE-tiny-voca-ru`,
`NOTICE-tiny-voca-ru`; trained on a CC BY 4.0 dataset), so those notices come
along too. The sentences are CC BY 2.0 FR (Tatoeba contributors).
