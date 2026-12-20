# Picks 4,000 child-safe Russian training sentences from the Tatoeba export.
# usage: pick.py rus_sentences.tsv sentences.txt   (seed 20261220: same list every time)
import random, re, sys, collections
src, out = sys.argv[1], sys.argv[2]
ok = re.compile(r"^[А-Яа-яЁё0-9 ,.!?;:—–\-«»\"'()…]+$")
bad = re.compile(r"(убий|убит|смерт|мёртв|мертв|труп|кров|секс|пив|водк|вин[оа]|алкогол|пьян|наркот|оруж|пистолет|ружь|войн|бомб|террор|самоуб|дерьм|чёрт|черт|блин|жоп|сук|бляд|хуй|пизд|еба|ёба|тюрьм|полиц|насил|бить|ненавиж|развод|сигарет|кур[ия]т|казн|ад\b|бог)", re.I)
rows = []
for line in open(src, encoding="utf-8"):
    p = line.rstrip("\n").split("\t")
    if len(p) < 3: continue
    t = p[2].strip().replace("–", "—")
    if not (12 <= len(t) <= 140) or not ok.match(t) or bad.search(t): continue
    if not re.search(r"[.!?…]$", t): continue
    if re.search(r"[A-Za-z]", t): continue
    rows.append(t)
rows = list(dict.fromkeys(rows))
random.seed(20261220)
random.shuffle(rows)
q = [r for r in rows if r.endswith("?")]
e = [r for r in rows if r.endswith("!")]
n = [r for r in rows if re.search(r"\d", r)]
longp = [r for r in rows if r.count(",") >= 2 or "—" in r or ":" in r or ";" in r]
d = [r for r in rows if r.endswith(".") or r.endswith("…")]
pick = []
seen = set()
def take(lst, k):
    c = 0
    for r in lst:
        if c >= k: break
        if r in seen: continue
        seen.add(r); pick.append(r); c += 1
take(n, 300); take(q, 1000); take(e, 600); take(longp, 700); take(d, 1400)
random.shuffle(pick)
open(out, "w", encoding="utf-8").write("\n".join(pick) + "\n")
c = collections.Counter(r[-1] for r in pick)
print(len(rows), "candidates;", len(pick), "picked;", dict(c), "digits:", sum(bool(re.search(r'\d', r)) for r in pick), "chars:", sum(map(len, pick)))
