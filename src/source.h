/* One interface over the Opus, Vorbis and FLAC decoders. C89-ish, no Mac headers, so it can be tested anywhere. */
#ifndef SOURCE_H
#define SOURCE_H
#include <stdint.h>

/* Reads up to n bytes at position pos; returns the byte count, -1 on error. */
typedef long (*src_read_fn)(void *ctx, int64_t pos, void *buf, long n);

enum { SRC_S16 = 2, SRC_S24 = 3, SRC_F32 = 4 };             /* value = bytes per sample */
enum { SRC_ERR_FORMAT = -1, SRC_ERR_READ = -2, SRC_ERR_MEM = -3 };

typedef struct { char *key; char *value; } src_tag;         /* UTF-8, zero-terminated */

typedef struct source {
    const char *codec;
    uint32_t rate;
    int      channels;                                      /* 1 or 2: anything above is downmixed */
    int      format;                                        /* SRC_xxx */
    int64_t  frames;
    int      clip;                                          /* set to limit float samples to -1..1 */
    src_tag *tags;    uint32_t ntags;
    uint8_t *picture; uint32_t picture_size;
    /* private */
    src_read_fn rd; void *ctx; int64_t size, fpos;
    int      kind, in_channels, shift, err, seeks;
    void    *dec;
    float   *buf; uint32_t buf_cap, buf_len;                /* decoded frames waiting, interleaved */
    int64_t  pos;                                           /* frame at the start of the buffer */
    int      div; float *fir; float *in; uint8_t *raw; int64_t in_pos; uint32_t in_len;   /* sample rate reduction */
    int32_t *ibuf;                                          /* same, for FLAC */
} source;

int  src_probe(const uint8_t *p, long n);                   /* non-zero if the first bytes look playable */
int  src_open(source *s, src_read_fn rd, void *ctx, int64_t size);
/* Decodes n frames from position pos as big-endian interleaved samples; missing audio is silence. 0 or an error. */
int  src_read(source *s, int64_t pos, uint8_t *out, uint32_t n);
/* Divides the sample rate by d (2, 4...), for systems that cannot take more than 65 kHz. Call right after src_open. */
int  src_reduce(source *s, int d);
void src_close(source *s);
const char *src_tag_get(const source *s, const char *key);  /* case-insensitive */
#endif
