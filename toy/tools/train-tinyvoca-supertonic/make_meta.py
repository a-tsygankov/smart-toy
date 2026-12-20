# Writes data/metadata_k.csv shards (audio,text,speaker,id,split) for parallel prepare.
# usage: make_meta.py NSHARDS NSENTENCES   (run in the work dir; first NSENTENCES lines)
import csv, os, sys, hashlib
n = int(sys.argv[1])
lines = [l.strip() for l in open("sentences.txt", encoding="utf-8") if l.strip()][:int(sys.argv[2])]
val = set(sorted(range(len(lines)), key=lambda i: hashlib.sha256(f"v{i}".encode()).hexdigest())[:40])
rows = []
for i, t in enumerate(lines):
    for s in range(1, 6):
        a = f"wavs/F{s}_{i:05d}.wav"
        if os.path.exists(os.path.join("data", a)):
            rows.append({"audio": a, "text": t, "speaker": f"F{s}", "id": f"F{s}_{i:05d}",
                         "split": "validation" if i in val else "train"})
with open("data/metadata.csv", "w", encoding="utf-8", newline="") as f:
    w = csv.DictWriter(f, ["audio", "text", "speaker"]); w.writeheader()
    for r in rows: w.writerow({k: r[k] for k in ("audio", "text", "speaker")})
for k in range(n):
    with open(f"data/metadata_{k}.csv", "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, ["audio", "text", "speaker", "id", "split"]); w.writeheader()
        for j, r in enumerate(rows):
            if j % n == k: w.writerow(r)
print(len(rows), "rows,", len(val), "validation sentences")
