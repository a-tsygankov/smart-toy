#!/usr/bin/env bash
# Rebuilds the tiny-voca-ru Supertonic voices (F1-F5) from scratch: renders
# Russian speech with Supertonic 3, prepares it, fine-tunes tiny-voca-ru on it
# and exports fp32 and int8 ONNX to toy/voices/tiny-voca-ru-supertonic/.
# The result is already committed (Git LFS); run this only to retrain.
# About 2 hours on an Apple M-series Mac (render 31 min, prepare 13 min,
# train 68 min on MPS). Each stage skips work already done, so it resumes.
#
# Usage, from the repository root (needs Python 3.12 and toy/tools/get-tts.sh
# run once for Supertonic 3):
#   toy/tools/train-tinyvoca-supertonic/train.sh [work-dir]
# Environment: STEPS (5000), SENTENCES (2000 of 4000 used to train),
#   RENDER_JOBS (CPU count - 2), PREP_JOBS (6), DEVICE (mps, cuda or cpu; auto).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
HERE="$ROOT/toy/tools/train-tinyvoca-supertonic"
WORK="$(mkdir -p "${1:-$ROOT/.toy-sim/train/supertonic-f}" && cd "${1:-$ROOT/.toy-sim/train/supertonic-f}" && pwd)"
OUT="$ROOT/toy/voices/tiny-voca-ru-supertonic"
SUPERTONIC="$ROOT/.toy-sim/tts/supertonic-3"
STEPS=${STEPS:-5000}
SENTENCES=${SENTENCES:-2000}
NCPU=$(sysctl -n hw.ncpu 2>/dev/null || nproc)
RENDER_JOBS=${RENDER_JOBS:-$(( NCPU > 3 ? NCPU - 2 : 1 ))}
PREP_JOBS=${PREP_JOBS:-6}
PY=${PYTHON:-$(command -v python3.12 || true)}
TINY_REV=406538817cc365e55b6571c12b81ca74e4cb878c  # egnch/tiny-voca-ru
[ -n "$PY" ] || { echo "Python 3.12 not found (set PYTHON=...)" >&2; exit 1; }
[ -f "$SUPERTONIC/voice.bin" ] || { echo "Supertonic 3 missing: run toy/tools/get-tts.sh first" >&2; exit 1; }
cd "$WORK"
mkdir -p logs
step() { echo "== $(date +%H:%M:%S) $*"; }

step "1/7 Python environment"
if ! venv/bin/python -c "import tiny_voca_ru, sherpa_onnx, onnx, onnxscript" 2>/dev/null; then
  rm -rf venv && "$PY" -m venv venv
  venv/bin/pip install -q --disable-pip-version-check "tiny-voca-ru[train]==0.2.3" "sherpa-onnx==2.0.4" \
    "onnx>=1.15,<2" onnxscript
fi
DEVICE=${DEVICE:-$(venv/bin/python -c "import torch; print('mps' if torch.backends.mps.is_available() else 'cuda' if torch.cuda.is_available() else 'cpu')")}

step "2/7 pretrained tiny-voca-ru and the aligner"
venv/bin/python -I -c "
from huggingface_hub import hf_hub_download, snapshot_download
for f in ['model.safetensors', 'config.json']:
    hf_hub_download('egnch/tiny-voca-ru', f, revision='$TINY_REV', local_dir='pretrained')
snapshot_download('facebook/wav2vec2-lv-60-espeak-cv-ft')" 2>&1 | grep -v -i warn || true

step "3/7 render ${RENDER_JOBS} jobs (4,000 sentences x 5 voices; existing clips kept)"
cp "$HERE/sentences.txt" sentences.txt
pids=()
for i in $(seq 0 $(( RENDER_JOBS - 1 ))); do
  nice -n 10 venv/bin/python -I "$HERE/render.py" "$SUPERTONIC" sentences.txt data "$i" "$RENDER_JOBS" > "logs/render_$i.log" 2>&1 &
  pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done
echo "$(ls data/wavs | wc -l | tr -d ' ') clips"

step "4/7 prepare ${SENTENCES} sentences in ${PREP_JOBS} jobs (pitch and alignment)"
if [ ! -f prep/manifest.json ]; then
  rm -rf prep
  venv/bin/python -I "$HERE/make_meta.py" "$PREP_JOBS" "$SENTENCES"
  pids=()
  for k in $(seq 0 $(( PREP_JOBS - 1 ))); do
    OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 nice -n 10 venv/bin/tiny-voca-ru-prepare --metadata "data/metadata_$k.csv" \
      --audio-root data --output "prep/shard_$k" --device cpu > "logs/prep_$k.log" 2>&1 &
    pids+=($!)
  done
  for p in "${pids[@]}"; do wait "$p"; done
  venv/bin/python -I "$HERE/merge.py" "$PREP_JOBS"
fi

step "5/7 train ${STEPS} steps on ${DEVICE}"
if [ ! -d run/inference ] || [ "$(cat run/steps 2>/dev/null)" != "$STEPS" ]; then
  RESUME=(); [ -f run/last.pt ] && RESUME=(--resume run/last.pt)
  rm -rf run/inference run/steps  # a model left by an earlier run must not pass for this one
  set +e
  PYTORCH_ENABLE_MPS_FALLBACK=1 venv/bin/python "$HERE/train_mps.py" --data-dir prep --output run \
    --init-from pretrained --init-voice F --device "$DEVICE" --steps "$STEPS" \
    --log-every 50 --save-every 500 "${RESUME[@]}" 2>&1 | tee -a logs/train.log | grep --line-buffered '"step"'
  rc=${PIPESTATUS[0]}
  set -e
  if [ "$rc" != 0 ] || [ ! -d run/inference ]; then
    echo "training did not finish (exit $rc; see $WORK/logs/train.log)" >&2; exit 1
  fi
  echo "$STEPS" > run/steps
fi

step "6/7 export fp32 and int8 to $OUT"
rm -rf export && venv/bin/tiny-voca-ru-export --checkpoint run/inference --output export
mkdir -p export/int8
venv/bin/python -I -c '
from onnxruntime.quantization import quantize_dynamic, QuantType
quantize_dynamic("export/model.onnx", "export/int8/model.onnx", weight_type=QuantType.QInt8,
                 op_types_to_quantize=["MatMul", "Gemm", "Conv"])'
mkdir -p "$OUT/int8"
cp export/model.onnx export/model.json "$OUT/"
cp export/int8/model.onnx "$OUT/int8/"; cp export/model.json "$OUT/int8/"

step "7/7 install for toy-sim"
(cd "$ROOT" && toy/tools/get-tts.sh >/dev/null)  # its default folders are relative to the root
echo "Done: $OUT (commit it; *.onnx go through Git LFS). Try: ./build/toy/toy-sim --list-voices"
