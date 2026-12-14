"""Piper (piper-tts 1.9, OHF-Voice/piper1-gpl) on the 8 loopback phrases: speed, first audio, and WAVs for the ASR.

usage: python3 piper_bench.py VOICE.onnx OUTDIR [threads]
Writes OUTDIR/L<i>.wav at the voice's rate and OUTDIR/refs.tsv; prints load time, RTF per phrase and first audio.
"""
import os, sys, time, wave
import onnxruntime
from piper import PiperVoice
from piper.config import SynthesisConfig

PHRASES = ["Hello, my name is Toy.", "What is the weather like today?", "Please tell me a story about a little dragon.",
           "The quick brown fox jumps over the lazy dog.", "Can you sing a song with me?",
           "I would like to play a game of colors.", "Seven green apples and three red balloons.",
           "Good night, see you tomorrow morning."]
model, out = sys.argv[1], sys.argv[2]
threads = int(sys.argv[3]) if len(sys.argv) > 3 else 4
os.makedirs(out, exist_ok=True)
t0 = time.monotonic()
voice = PiperVoice.load(model)
so = onnxruntime.SessionOptions(); so.intra_op_num_threads = threads; so.inter_op_num_threads = 1
voice.session = onnxruntime.InferenceSession(model, sess_options=so, providers=["CPUExecutionProvider"])
load = time.monotonic() - t0
cfg = SynthesisConfig()

def synth(text):
    t = time.monotonic(); first = None; pcm = b""; rate = 0
    for ch in voice.synthesize(text, syn_config=cfg):
        if first is None: first = time.monotonic() - t
        pcm += ch.audio_int16_bytes; rate = ch.sample_rate
    return time.monotonic() - t, first, pcm, rate

synth("Warm up.")
_, first, _, _ = synth("Hello! Meow! I heard: hello.")
tc = ta = 0.0
with open(os.path.join(out, "refs.tsv"), "w") as refs:
    for i, p in enumerate(PHRASES):
        dt, _, pcm, rate = synth(p)
        audio = len(pcm) / 2 / rate
        tc += dt; ta += audio
        with wave.open(os.path.join(out, f"L{i}.wav"), "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm)
        refs.write(f"L{i}\t{p}\n")
        print(f"  phrase {i+1} | {audio:.2f} s | RTF {dt/audio:.3f}")
print(f"PIPER | {os.path.basename(model)} | threads {threads} | load {load*1000:.0f} ms | RTF {tc/ta:.3f} | first audio (\"Hello!\") {first*1000:.0f} ms | rate {rate} Hz")
