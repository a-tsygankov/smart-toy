# Merges prep/shard_k/{train,validation}.jsonl into prep/ with relative feature paths.
# usage: merge.py NSHARDS   (run in the work dir)
import json, sys, glob, os
n = int(sys.argv[1])
man = None; counts = {"train": 0, "validation": 0, "rejected": 0}
for split in ("train", "validation"):
    with open(f"prep/{split}.jsonl", "w", encoding="utf-8") as out:
        for k in range(n):
            d = f"prep/shard_{k}"
            m = json.load(open(f"{d}/manifest.json"))
            assert man is None or m["speakers"] == man["speakers"], (k, m["speakers"])
            man = m
            for line in open(f"{d}/{split}.jsonl", encoding="utf-8"):
                if not line.strip(): continue
                r = json.loads(line); r["path"] = f"shard_{k}/" + r["path"]
                out.write(json.dumps(r, ensure_ascii=False) + "\n"); counts[split] += 1
for k in range(n):
    counts["rejected"] += sum(1 for l in open(f"prep/shard_{k}/rejected.jsonl", encoding="utf-8") if l.strip())
man["counts"] = counts
json.dump(man, open("prep/manifest.json", "w"), ensure_ascii=False, indent=2)
print(counts, man["speakers"])
