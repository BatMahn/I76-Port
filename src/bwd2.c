#include "bwd2.h"

#include <ctype.h>
#include <string.h>

int bwd2_chunks(const uint8_t *p, size_t len, bwd2_chunk *chunks, int max)
{
    size_t off = 0;
    int n = 0;
    while (off + 8 <= len) {
        uint32_t size = bwd2_u32(p + off + 4);
        if (size < 8 || size > len - off) return -1;
        if (chunks && n < max) {
            bwd2_chunk *c = &chunks[n];
            memcpy(c->tag, p + off, 4);
            c->tag[4] = 0;
            for (int i = 3; i > 0 && (c->tag[i] == ' ' || c->tag[i] == 0); i--) c->tag[i] = 0;
            c->data = p + off + 8;
            c->size = size - 8;
        }
        n++;
        off += size;
    }
    return off == len ? n : -1;
}

const bwd2_chunk *bwd2_find(const bwd2_chunk *chunks, int count, const char *tag, int n)
{
    for (int i = 0; i < count; i++)
        if (!strcmp(chunks[i].tag, tag) && n-- == 0) return &chunks[i];
    return NULL;
}

void bwd2_name(char *dst, const uint8_t *src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = (char)tolower(src[i]);
    dst[i] = 0;
}

unsigned bwd2_objname(char dst[9], const uint8_t *src)
{
    unsigned inst = 0;
    int i = 0;
    for (; i < 8 && (src[i] & 127); i++) {
        if (src[i] & 128) inst |= 1u << i;
        dst[i] = (char)tolower(src[i] & 127);
    }
    dst[i] = 0;
    return inst;
}
