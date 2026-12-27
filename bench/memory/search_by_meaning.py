"""Does search by meaning find the memories that search by words misses?

Compares relevantMemories() with the multilingual-e5-small embedding model on
the questions of toy_memory_bench. All data is made up. See README.md.
"""
import sys
import time
from collections import Counter

import numpy as np
import onnxruntime as ort
from tokenizers import Tokenizer

KINDS = ["same words, Russian", "same words, English", "told in one language, asked in the other", "asked with another word"]
PLACES, NEWEST = 15, 5  # of the 20 facts a model reads: for what fits, and for the newest


def main(dump: str, model: str, tokenizer: str) -> None:
    facts, questions = [], []
    for line in open(dump, encoding="utf-8"):
        kind, *rest = line.rstrip("\n").split("\t")
        if kind == "fact":
            facts.append(rest[0])
        else:
            questions.append((int(rest[0]), rest[1], rest[2], [int(i) for i in rest[3:]]))

    tok = Tokenizer.from_file(tokenizer)
    options = ort.SessionOptions()
    options.intra_op_num_threads = 1
    session = ort.InferenceSession(model, options)
    inputs = [i.name for i in session.get_inputs()]

    def embed(text: str) -> np.ndarray:
        ids = np.array([tok.encode(text).ids], dtype=np.int64)
        feed = {"input_ids": ids, "attention_mask": np.ones_like(ids), "token_type_ids": np.zeros_like(ids)}
        v = session.run(None, {k: feed[k] for k in inputs})[0][0].mean(axis=0)
        return v / np.linalg.norm(v)

    known = np.stack([embed("passage: " + f) for f in facts])
    newest = list(range(len(facts) - NEWEST, len(facts)))
    total, by_kind, count, ms, missed = Counter(), Counter(), Counter(), [], []
    for kind, asked, fact, words in questions:
        start = time.perf_counter()
        meaning = [int(i) for i in np.argsort(-(known @ embed("query: " + asked)))]
        ms.append(1000 * (time.perf_counter() - start))
        score = Counter()  # reciprocal rank fusion
        for ranked in (words, meaning[:60]):
            for rank, i in enumerate(ranked):
                score[i] += 1 / (60 + rank)
        want, count[kind] = facts.index(fact), count[kind] + 1
        for name, ranked in (("words", words), ("meaning", meaning), ("both", [i for i, _ in score.most_common()])):
            total[name, "20"] += want in ranked[:PLACES] + newest
            total[name, "5"] += want in ranked[:5]
            by_kind[kind, name] += want in ranked[:PLACES] + newest
            if name != "meaning" and want not in ranked[:PLACES] + newest:
                missed.append(f"{name}: {asked} -> {fact}")

    n = len(questions)
    print(f"{n} questions, {len(facts)} facts, {sorted(ms)[n // 2]:.1f} ms typical, {max(ms):.1f} ms slowest\n")
    print("| | words | meaning | both |\n|---|---:|---:|---:|")
    print("| among the 20 a model reads | " + " | ".join(str(total[s, "20"]) for s in ("words", "meaning", "both")) + " |")
    print("| in the first 5 | " + " | ".join(str(total[s, "5"]) for s in ("words", "meaning", "both")) + " |")
    for k, name in enumerate(KINDS):
        print(f"| {name} (of {count[k]}) | " + " | ".join(str(by_kind[k, s]) for s in ("words", "meaning", "both")) + " |")
    print("\nNot found:\n" + "\n".join(missed))


if __name__ == "__main__":
    main(*sys.argv[1:4])
