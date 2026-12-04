// English text -> tiny-voca phoneme ids and stress (dizione phonemizer, data in a mapped partition).
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int phon_init(const void *container, size_t size);                  // 0 on success; container must stay mapped
int phon_text(const char *text, int32_t *ids, int32_t *stress, int max);   // count, -2 too long, -1 error
const char *phon_error(void);
#ifdef __cplusplus
}
#endif
