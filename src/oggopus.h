/* Ogg/Opus file reader: packet table, tags, artwork. C89 + stdint, no dependencies. */
#ifndef OGGOPUS_H
#define OGGOPUS_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Reads exactly n bytes at position pos; 0 on success. */
typedef int (*oo_read_fn)(void *ctx, int64_t pos, void *buf, uint32_t n);

typedef struct {
    int64_t  offset;  /* file position of the first byte */
    uint32_t size;  /* size, including interleaved page headers */
    uint16_t samples;  /* duration at 48 kHz */
    uint16_t split;  /* 1: the packet is split by one or more pages */
} oo_packet;

typedef struct { char *key; char *value; } oo_tag;  /* UTF-8, zero-terminated */

typedef struct {
    uint8_t   *head;   uint32_t head_size;  /* OpusHead packet */
    int        channels, preskip, gain_q8, family;
    oo_packet *packets; uint32_t npackets;
    int64_t    total_samples;  /* sum of all packets */
    int64_t    play_samples;  /* playable duration, without pre-skip and end padding */
    int        const_samples;  /* common packet duration, 0 if variable */
    oo_tag    *tags;    uint32_t ntags;
    uint8_t   *picture; uint32_t picture_size; char picture_mime[32];
} oo_file;

enum { OO_OK = 0, OO_ERR_READ = -1, OO_ERR_FORMAT = -2, OO_ERR_MEM = -3 };

int  oo_open(oo_file *f, oo_read_fn rd, void *ctx, int64_t size);
void oo_close(oo_file *f);
const char *oo_tag_get(const oo_file *f, const char *key);  /* case-insensitive */
int  oo_packet_samples(const uint8_t *p, uint32_t n);  /* duration at 48 kHz, 0 if invalid */
/* Removes page headers from a split packet, in place. Returns the payload size, 0 if invalid. */
uint32_t oo_unsplit(uint8_t *p, uint32_t n);
#ifdef __cplusplus
}
#endif
#endif
