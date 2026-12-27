# Would search by meaning find more?

The toy looks its memories up by words (`relevantMemories`, [ADR 0017](../../docs/adr/0017-memory-that-finds-old-facts.md)). This compares it with an embedding model, [multilingual-e5-small](https://huggingface.co/intfloat/multilingual-e5-small) (MIT), on the 40 questions and 300 made-up facts of `toy_memory_bench`.

```sh
<build>/toy_memory_bench --dump > memories.tsv
pip install numpy onnxruntime "tokenizers<0.23"   # 1.0.0 has another interface
curl -LO https://huggingface.co/intfloat/multilingual-e5-small/resolve/main/tokenizer.json
curl -LO https://huggingface.co/intfloat/multilingual-e5-small/resolve/main/onnx/model.onnx
python search_by_meaning.py memories.tsv model.onnx tokenizer.json
```

Results of December 24, 2026, on one processor thread of the cloud container:

| Right fact among the 20 a model reads, of 40 | Words | Meaning | Both |
|---|---:|---:|---:|
| Full model (470 MB, 14 ms a question) | 36 | 28 | 36 |
| 8-bit model (118 MB, 3 ms a question) | 36 | 26 | 36 |

- Here 15 of the 20 places go to what fits and 5 to the newest. The toy gives places left over to more of the newest facts and gets 37.
- Meaning found "купи мне пломбир" (ice cream), which words miss. It was weak across the two languages: 2 to 4 of 10.
- **The comparison favours words.** The questions and the word list have the same author, and two word endings were corrected after a first look at the results. A larger model, such as BGE-M3, was not tried.
