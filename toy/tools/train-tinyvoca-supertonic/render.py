# usage: render.py MODEL_DIR SENTENCES OUT_DIR SHARD NSHARDS
import sys, os, numpy as np, soundfile as sf, sherpa_onnx
md, sent, out, shard, n = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
p = lambda f: os.path.join(md, f)
cfg = sherpa_onnx.OfflineTtsConfig(model=sherpa_onnx.OfflineTtsModelConfig(
    supertonic=sherpa_onnx.OfflineTtsSupertonicModelConfig(
        duration_predictor=p("duration_predictor.int8.onnx"), text_encoder=p("text_encoder.int8.onnx"),
        vector_estimator=p("vector_estimator.int8.onnx"), vocoder=p("vocoder.int8.onnx"),
        tts_json=p("tts.json"), unicode_indexer=p("unicode_indexer.bin"), voice_style=p("voice.bin")),
    num_threads=1, provider="cpu"), max_num_sentences=1)
tts = sherpa_onnx.OfflineTts(cfg)
lines = [l.strip() for l in open(sent, encoding="utf-8") if l.strip()]
os.makedirs(os.path.join(out, "wavs"), exist_ok=True)
for i, text in enumerate(lines):
    for sid in range(5):
        job = i * 5 + sid
        if job % n != shard: continue
        name = f"wavs/F{sid+1}_{i:05d}.wav"
        dst = os.path.join(out, name)
        if os.path.exists(dst): continue
        g = sherpa_onnx.GenerationConfig()
        g.sid = sid; g.speed = 1.15; g.silence_scale = 0.2; g.num_steps = 8
        g.extra = {"lang": "ru"}
        a = tts.generate(text, g)
        x = np.asarray(a.samples, dtype=np.float32)
        # trim leading/trailing silence like toy-sim, keep 60 ms
        thr = 10 ** (-50 / 20) * max(1e-6, np.abs(x).max())
        idx = np.where(np.abs(x) > thr)[0]
        if len(idx):
            k = int(0.10 * a.sample_rate)
            x = x[max(0, idx[0] - k): idx[-1] + k]
        sf.write(dst + ".tmp.wav", x, a.sample_rate, subtype="PCM_16")
        os.replace(dst + ".tmp.wav", dst)
