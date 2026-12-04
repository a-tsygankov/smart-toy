"""Patch sanoTTS snt_tts.c: separate arena for SIMD-resident weight staging.

Upstream bump-allocates activations (aa) and resident weight copies (aa_try) from one arena that must sit in
internal SRAM for the PIE SIMD kernels. Activations grow ~47 KB per second of audio, so a 7 s chunk needs ~330 KB
of contiguous internal SRAM, which this board (466x466 display + Oído + LVGL) does not have.

After the patch, snt_set_resident_arena(buf, size) gives aa_try its own (internal SRAM) arena; activations stay in
cfg->arena, which may then be PSRAM. The SIMD kernels only ever read staged weights (aa_try) and the static
quantised scratch (g_scr, internal .bss), so PIE never touches PSRAM. Without the call, behaviour is unchanged.
Also counts staged vs. fallback weight blocks so the firmware can report how much ran on SIMD.
"""
import io, sys

p = sys.argv[1]
s = io.open(p, encoding="utf-8").read()
already = "snt_set_resident_arena" in s

def sub(old, new, count=1):
    if already: return
    global s
    assert s.count(old) == count, (old, s.count(old))
    s = s.replace(old, new)

sub("static size_t g_arena_cap, g_arena_top;\n",
    "static size_t g_arena_cap, g_arena_top;\n"
    "static unsigned char *g_res, *g_res_ext;\n"
    "static size_t g_res_cap, g_res_top, g_res_ext_cap;\n"
    "int snt_res_hits, snt_res_misses;\n"
    "void snt_set_resident_arena(void *buf, size_t size) {\n"
    "    g_res_ext = (unsigned char *)(((uintptr_t)buf + 15) & ~(uintptr_t)15);\n"
    "    g_res_ext_cap = buf ? size - (size_t)(g_res_ext - (unsigned char *)buf) : 0;\n"
    "}\n")
sub("""static void *aa_try(size_t n) {
    size_t top = (g_arena_top + 15) & ~(size_t)15;
    if (top + n > g_arena_cap) return NULL;
    g_arena_top = top + n;
    return g_arena + top;
}""", """static void *aa_try(size_t n) {
    if (g_res) {
        size_t top = (g_res_top + 15) & ~(size_t)15;
        if (top + n > g_res_cap) { snt_res_misses++; return NULL; }
        g_res_top = top + n;
        snt_res_hits++;
        return g_res + top;
    }
    size_t top = (g_arena_top + 15) & ~(size_t)15;
    if (top + n > g_arena_cap) { snt_res_misses++; return NULL; }
    g_arena_top = top + n;
    snt_res_hits++;
    return g_arena + top;
}""")
sub("    g_arena_top = 0;\n",
    "    g_arena_top = 0;\n    g_res = g_res_ext; g_res_cap = g_res_ext_cap; g_res_top = 0;\n"
    "    snt_res_hits = snt_res_misses = 0;\n")
sub("    size_t mark_dur = g_arena_top;\n", "    size_t mark_dur = g_arena_top, mark_dur_res = g_res_top;\n")
sub("    g_arena_top = mark_dur;\n", "    g_arena_top = mark_dur; g_res_top = mark_dur_res;\n")
sub("    size_t mark_front = g_arena_top;\n", "    size_t mark_front = g_arena_top, mark_front_res = g_res_top;\n")
sub("    g_arena_top = mark_front;", "    g_arena_top = mark_front; g_res_top = mark_front_res;")
already = False
# The sibilant flag buffer is per-frame activation data, not a weight: a resident-arena miss would silently turn
# sibilant shaping off. Take it from the activation arena instead.
if "aa_try((size_t)T)" in s:
    sub("(signed char *)aa_try((size_t)T) : NULL;", "(signed char *)aa((size_t)T) : NULL;")
# Report the largest weight block that did not fit the resident arena.
if "snt_res_miss_max" not in s:
    sub("int snt_res_hits, snt_res_misses;\n", "int snt_res_hits, snt_res_misses;\nsize_t snt_res_miss_max;\n")
    sub("        if (top + n > g_res_cap) { snt_res_misses++; return NULL; }",
        "        if (top + n > g_res_cap) { snt_res_misses++; if (n > snt_res_miss_max) snt_res_miss_max = n; return NULL; }")
    sub("    snt_res_hits = snt_res_misses = 0;\n", "    snt_res_hits = snt_res_misses = 0; snt_res_miss_max = 0;\n")
io.open(p, "w", encoding="utf-8").write(s)
print("patched snt_tts.c: split resident arena")

# Duration guard. The int8 duration student sometimes saturates: on "and then it runs into the forest to find its
# friends before the sun goes down." a run of 26 consecutive tokens all hit FRONT_DUR_MAX_DURATION (80 frames) while
# normal tokens get 1-5, turning 4.5 s of speech into 18.6 s (reproduced bit-exactly with upstream on the host, so it
# is the model, not this port). Tokens at >= half the ceiling are treated as pathological and set to the utterance's
# median duration; snt_dur_clamped reports how many were touched.
s = io.open(p, encoding="utf-8").read()
if "snt_dur_clamped" not in s:
    anchor = "    int T = 0;\n    for (int t = 0; t < n_tokens; t++) T += durs[t];\n"
    assert s.count(anchor) == 1
    guard = (
        "    snt_dur_clamped = 0;\n"
        "    if (!cfg->dur_override) {\n"
        "        int hist[FRONT_DUR_MAX_DURATION + 1] = {0}, ok = 0, med = 2;\n"
        "        for (int t = 0; t < n_tokens; t++) if (durs[t] < FRONT_DUR_MAX_DURATION / 2) { hist[durs[t]]++; ok++; }\n"
        "        for (int v = 0, c = 0; v <= FRONT_DUR_MAX_DURATION && ok; v++) { c += hist[v]; if (2 * c >= ok) { med = v; break; } }\n"
        "        for (int t = 0; t < n_tokens; t++) if (durs[t] >= FRONT_DUR_MAX_DURATION / 2) { durs[t] = med; snt_dur_clamped++; }\n"
        "    }\n")
    s = s.replace(anchor, guard + anchor)
    s = s.replace("int snt_res_hits, snt_res_misses;\n", "int snt_res_hits, snt_res_misses;\nint snt_dur_clamped;\n", 1)
    io.open(p, "w", encoding="utf-8").write(s)
    print("patched snt_tts.c: duration guard")
