// tiny-voca's phonemizer (dizione, C++) behind a C interface. Its data stays in the memory-mapped `phonemizer`
// partition: the lexicon is searched in place and the unknown-word model is read in place (patches/dizione_npz_in_place.py).
#include "phon.h"
#include "dizione.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
// dizione makes thousands of small allocations (JSON tables, strings). With SPIRAM_MALLOC_ALWAYSINTERNAL they would
// all land in internal SRAM, which the display, the codecs and the TTS kernels need: send every C++ allocation to PSRAM.
void *operator new(size_t n)
{
    void *p = heap_caps_malloc(n ? n : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(n ? n : 1, MALLOC_CAP_8BIT);
    if (!p) throw std::bad_alloc();
    return p;
}
void *operator new[](size_t n) { return operator new(n); }
void operator delete(void *p) noexcept { heap_caps_free(p); }
void operator delete[](void *p) noexcept { heap_caps_free(p); }
void operator delete(void *p, size_t) noexcept { heap_caps_free(p); }
void operator delete[](void *p, size_t) noexcept { heap_caps_free(p); }
#endif

namespace {
std::unique_ptr<dizione::Phonemizer> g_ph;
char g_err[160];

// TVQ1 container: "TVQ1", version, count, 0, then count x 96-byte entries {name[64], dtype, ndim, shape[4], offset, nbytes}.
std::string_view entry(const uint8_t *base, size_t size, const char *name)
{
    if (size < 16 || memcmp(base, "TVQ1", 4)) return {};
    uint32_t count;
    memcpy(&count, base + 8, 4);
    for (uint32_t i = 0; i < count && 16 + 96 * (i + 1) <= size; i++) {
        const uint8_t *e = base + 16 + 96 * i;
        if (strncmp(reinterpret_cast<const char *>(e), name, 64)) continue;
        uint32_t off, nb;
        memcpy(&off, e + 88, 4);
        memcpy(&nb, e + 92, 4);
        if ((size_t)off + nb > size) return {};
        return std::string_view(reinterpret_cast<const char *>(base + off), nb);
    }
    return {};
}
}  // namespace

extern "C" int phon_init(const void *container, size_t size)
{
    const uint8_t *b = static_cast<const uint8_t *>(container);
    try {
        dizione::Data d;
        d.lexicon_view = entry(b, size, "lexicon.tsv");
        d.align = std::string(entry(b, size, "align.json"));
        d.g2p = std::string(entry(b, size, "g2p.json"));
        d.homographs = std::string(entry(b, size, "homographs.json"));
        d.g2p_weights = dizione::parse_npz_view(entry(b, size, "g2p.npz"));
        if (d.lexicon_view.empty() || d.align.empty()) { snprintf(g_err, sizeof g_err, "phonemizer data incomplete"); return -1; }
        g_ph = std::make_unique<dizione::Phonemizer>(std::move(d));
    } catch (const std::exception &e) {
        snprintf(g_err, sizeof g_err, "%s", e.what());
        return -1;
    }
    return 0;
}

extern "C" int phon_text(const char *text, int32_t *ids, int32_t *stress, int max)
{
    if (!g_ph) { snprintf(g_err, sizeof g_err, "phonemizer not initialized"); return -1; }
    try {
        dizione::Phonemized p = g_ph->phonemize(text);
        const int n = (int)p.ids.size();
        if (n > max) { snprintf(g_err, sizeof g_err, "too many phonemes (%d > %d)", n, max); return -2; }
        for (int i = 0; i < n; i++) { ids[i] = p.ids[i]; stress[i] = p.stress[i]; }
        return n;
    } catch (const std::exception &e) {
        snprintf(g_err, sizeof g_err, "%s", e.what());
        return -1;
    }
}

extern "C" const char *phon_error(void) { return g_err; }
