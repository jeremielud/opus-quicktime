#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <opusfile.h>
#include <vorbis/vorbisfile.h>
#include <FLAC/stream_decoder.h>
#include "source.h"

enum { K_OPUS = 1, K_VORBIS, K_FLAC };
#define CHUNK 5760

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int ieqn(const char *a, const char *b, size_t n) { while (n--) if (low((unsigned char)*a++) != low((unsigned char)*b++)) return 0; return 1; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

const char *src_tag_get(const source *s, const char *key)
{
    uint32_t i; size_t n = strlen(key);
    for (i = 0; i < s->ntags; i++) if (strlen(s->tags[i].key) == n && ieqn(s->tags[i].key, key, n)) return s->tags[i].value;
    return NULL;
}

/* --- tags and artwork --- */
static void set_picture(source *s, const uint8_t *p, uint32_t n, int front)
{
    uint8_t *q;
    if (!n || (s->picture && !front) || !(q = (uint8_t *)malloc(n))) return;
    memcpy(q, p, n); free(s->picture); s->picture = q; s->picture_size = n;
}

static uint32_t unbase64(uint8_t *out, const char *in)
{
    uint32_t v = 0, n = 0; int b = 0, c;
    for (; (c = (unsigned char)*in); in++) {
        if (c >= 'A' && c <= 'Z') c -= 'A'; else if (c >= 'a' && c <= 'z') c -= 71; else if (c >= '0' && c <= '9') c += 4;
        else if (c == '+') c = 62; else if (c == '/') c = 63; else if (c == '=') break; else continue;
        v = v << 6 | (uint32_t)c; b += 6;
        if (b >= 8) { b -= 8; out[n++] = (uint8_t)(v >> b); }
    }
    return n;
}

static void picture_block(source *s, const char *b64)
{
    uint8_t *p = (uint8_t *)malloc(strlen(b64) * 3 / 4 + 4); uint32_t n, m, d, z;
    if (!p) return;
    n = unbase64(p, b64);
    if (n >= 32 && (m = be32(p + 4)) <= n - 32 && (d = be32(p + 8 + m)) <= n - 32 - m && (z = be32(p + 28 + m + d)) <= n - 32 - m - d)
        set_picture(s, p + 32 + m + d, z, be32(p) == 3);
    free(p);
}

static int add_tag(source *s, const char *c, uint32_t len)
{
    const char *eq = (const char *)memchr(c, '=', len); char *k; src_tag *t;
    if (!eq || eq == c) return 0;
    if (!(k = (char *)malloc(len + 1))) return SRC_ERR_MEM;
    memcpy(k, c, len); k[len] = 0; k[eq - c] = 0;
    if (eq - c == 22 && ieqn(k, "METADATA_BLOCK_PICTURE", 22)) { picture_block(s, k + 23); free(k); return 0; }
    if (!(s->ntags & 31)) {
        if (!(t = (src_tag *)realloc(s->tags, (s->ntags + 32) * sizeof *t))) { free(k); return SRC_ERR_MEM; }
        s->tags = t;
    }
    s->tags[s->ntags].key = k; s->tags[s->ntags].value = k + (eq - c) + 1; s->ntags++;
    return 0;
}

/* --- file access shared by the three libraries --- */
static long rd(source *s, void *p, long n)
{
    long r;
    if (n > s->size - s->fpos) n = (long)(s->size - s->fpos);
    if (n <= 0) return 0;
    r = s->rd(s->ctx, s->fpos, p, n);
    if (r > 0) s->fpos += r;
    return r;
}
static int sk(source *s, int64_t o, int whence)
{
    if (whence == SEEK_CUR) o += s->fpos; else if (whence == SEEK_END) o += s->size;
    if (o < 0) return -1;
    s->fpos = o; return 0;
}
static int    o_read(void *c, unsigned char *p, int n) { return (int)rd((source *)c, p, n); }
static int    o_seek(void *c, opus_int64 o, int w) { return sk((source *)c, o, w); }
static opus_int64 o_tell(void *c) { return ((source *)c)->fpos; }
static size_t v_read(void *p, size_t z, size_t n, void *c) { long r = rd((source *)c, p, (long)(z * n)); return r > 0 ? (size_t)r / z : 0; }
static int    v_seek(void *c, ogg_int64_t o, int w) { return sk((source *)c, o, w); }
static long   v_tell(void *c) { return (long)((source *)c)->fpos; }

static FLAC__StreamDecoderReadStatus f_read(const FLAC__StreamDecoder *d, FLAC__byte b[], size_t *n, void *c)
{
    long r = rd((source *)c, b, (long)*n); (void)d;
    if (r < 0) { *n = 0; return FLAC__STREAM_DECODER_READ_STATUS_ABORT; }
    *n = (size_t)r;
    return r ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}
/* libFLAC can seek forever in a damaged Ogg file: give up after 100 moves for one request */
static FLAC__StreamDecoderSeekStatus f_seek(const FLAC__StreamDecoder *d, FLAC__uint64 o, void *c) { (void)d; return ++((source *)c)->seeks > 100 || sk((source *)c, (int64_t)o, SEEK_SET) ? FLAC__STREAM_DECODER_SEEK_STATUS_ERROR : FLAC__STREAM_DECODER_SEEK_STATUS_OK; }
static FLAC__StreamDecoderTellStatus f_tell(const FLAC__StreamDecoder *d, FLAC__uint64 *o, void *c) { (void)d; *o = (FLAC__uint64)((source *)c)->fpos; return FLAC__STREAM_DECODER_TELL_STATUS_OK; }
static FLAC__StreamDecoderLengthStatus f_len(const FLAC__StreamDecoder *d, FLAC__uint64 *o, void *c) { (void)d; *o = (FLAC__uint64)((source *)c)->size; return FLAC__STREAM_DECODER_LENGTH_STATUS_OK; }
static FLAC__bool f_eof(const FLAC__StreamDecoder *d, void *c) { (void)d; return ((source *)c)->fpos >= ((source *)c)->size; }
static void f_err(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus e, void *c) { (void)d; (void)e; (void)c; }

/* FL FR C LFE BL BR / FL FR C BL BR / FL FR BL BR ... : centre and rears at -3 dB, no LFE, scaled to avoid clipping */
static void weights(int ch, int vorbis, float l[8], float r[8])
{
    static const char *const F[9] = {"", "c", "lr", "lrc", "lrLR", "lrcLR", "lrcxLR", "lrcxmLR", "lrcxLRLR"};
    static const char *const V[9] = {"", "c", "lr", "lcr", "lrLR", "lcrLR", "lcrLRx", "lcrLRmx", "lcrLRLRx"};
    const char *m = (vorbis ? V : F)[ch]; float a = 0, b = 0; int i;
    for (i = 0; i < ch; i++) {
        char c = m[i];
        l[i] = c == 'l' ? 1.f : c == 'L' || c == 'c' ? .7071f : c == 'm' ? .5f : 0;
        r[i] = c == 'r' ? 1.f : c == 'R' || c == 'c' ? .7071f : c == 'm' ? .5f : 0;
        a += l[i]; b += r[i];
    }
    for (i = 0; i < ch; i++) { l[i] /= a; r[i] /= b; }
}

static int grow(source *s, uint32_t frames)
{
    if (frames > s->buf_cap) {
        void *p = realloc(s->kind == K_FLAC ? (void *)s->ibuf : (void *)s->buf, (size_t)frames * 2 * 4);
        if (!p) { s->err = SRC_ERR_MEM; return -1; }
        if (s->kind == K_FLAC) s->ibuf = (int32_t *)p; else s->buf = (float *)p;
        s->buf_cap = frames;
    }
    return 0;
}

static FLAC__StreamDecoderWriteStatus f_write(const FLAC__StreamDecoder *d, const FLAC__Frame *f, const FLAC__int32 *const b[], void *c)
{
    source *s = (source *)c; uint32_t i, n = f->header.blocksize; int ch = (int)f->header.channels, k; (void)d;
    if (ch != s->in_channels || grow(s, n)) return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
    if (ch == 1) for (i = 0; i < n; i++) s->ibuf[i] = b[0][i];
    else if (ch == 2) for (i = 0; i < n; i++) { s->ibuf[2 * i] = b[0][i]; s->ibuf[2 * i + 1] = b[1][i]; }
    else {
        float l[8], r[8]; weights(ch, 0, l, r);
        for (i = 0; i < n; i++) {
            float x = 0, y = 0;
            for (k = 0; k < ch; k++) { x += l[k] * (float)b[k][i]; y += r[k] * (float)b[k][i]; }
            s->ibuf[2 * i] = (int32_t)x; s->ibuf[2 * i + 1] = (int32_t)y;
        }
    }
    s->buf_len = n;
    s->pos = (int64_t)f->header.number.sample_number;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void f_meta(const FLAC__StreamDecoder *d, const FLAC__StreamMetadata *m, void *c)
{
    source *s = (source *)c; uint32_t i; (void)d;
    if (m->type == FLAC__METADATA_TYPE_STREAMINFO) {
        s->rate = m->data.stream_info.sample_rate; s->in_channels = (int)m->data.stream_info.channels;
        s->frames = (int64_t)m->data.stream_info.total_samples;
        s->format = m->data.stream_info.bits_per_sample > 16 ? SRC_S24 : SRC_S16;
        s->shift = (int)m->data.stream_info.bits_per_sample;
    } else if (m->type == FLAC__METADATA_TYPE_VORBIS_COMMENT)
        for (i = 0; i < m->data.vorbis_comment.num_comments; i++) {
            if (add_tag(s, (const char *)m->data.vorbis_comment.comments[i].entry, m->data.vorbis_comment.comments[i].length)) s->err = SRC_ERR_MEM;
        }
    else if (m->type == FLAC__METADATA_TYPE_PICTURE)
        set_picture(s, m->data.picture.data, m->data.picture.data_length, m->data.picture.type == FLAC__STREAM_METADATA_PICTURE_TYPE_FRONT_COVER);
}

/* --- opening --- */
int src_probe(const uint8_t *p, long n)
{
    if (n >= 4 && !memcmp(p, "fLaC", 4)) return K_FLAC;
    if (n >= 10 && !memcmp(p, "ID3", 3)) return K_FLAC;     /* confirmed when opening */
    if (n < 36 || memcmp(p, "OggS", 4)) return 0;
    p += 27 + p[26];
    return !memcmp(p, "OpusHead", 8) ? K_OPUS : !memcmp(p, "\001vorbis", 7) ? K_VORBIS : !memcmp(p, "\177FLAC", 5) ? K_FLAC + 1 : 0;
}

static int open_opus(source *s)
{
    OpusFileCallbacks cb; int e = 0, i; const OpusTags *t; OggOpusFile *f;
    cb.read = o_read; cb.seek = o_seek; cb.tell = o_tell; cb.close = NULL;
    if (!(f = op_open_callbacks(s, &cb, NULL, 0, &e))) return e == OP_EFAULT ? SRC_ERR_MEM : e == OP_EREAD ? SRC_ERR_READ : SRC_ERR_FORMAT;
    s->dec = f; s->rate = 48000; s->in_channels = op_channel_count(f, -1); s->frames = op_pcm_total(f, -1); s->format = SRC_F32;
    for (i = 1; i < op_link_count(f); i++) if (op_channel_count(f, i) != s->in_channels) s->in_channels = 2;
    if ((t = op_tags(f, 0))) for (i = 0; i < t->comments; i++) if (add_tag(s, t->user_comments[i], (uint32_t)t->comment_lengths[i])) return SRC_ERR_MEM;
    return 0;
}

static int open_vorbis(source *s)
{
    static const ov_callbacks cb = {v_read, v_seek, NULL, v_tell}; OggVorbis_File *f = (OggVorbis_File *)calloc(1, sizeof *f); vorbis_comment *t; int i;
    if (!f) return SRC_ERR_MEM;
    if (ov_open_callbacks(s, f, NULL, 0, cb)) { free(f); return SRC_ERR_FORMAT; }
    s->dec = f; s->rate = (uint32_t)ov_info(f, 0)->rate; s->in_channels = ov_info(f, 0)->channels; s->frames = ov_pcm_total(f, -1); s->format = SRC_F32;
    /* chained streams whose format changes are not supported */
    for (i = 1; i < ov_streams(f); i++) if (ov_info(f, i)->rate != (long)s->rate || ov_info(f, i)->channels != s->in_channels) return SRC_ERR_FORMAT;
    if ((t = ov_comment(f, 0))) for (i = 0; i < t->comments; i++) if (add_tag(s, t->user_comments[i], (uint32_t)t->comment_lengths[i])) return SRC_ERR_MEM;
    return 0;
}

/* Ogg FLAC files often leave the total length out: take it from the last page. */
static int64_t last_granule(source *s)
{
    uint8_t *b = (uint8_t *)malloc(65536); int64_t keep = s->fpos, g = 0; long n, i; int k;
    if (!b) return 0;
    s->fpos = s->size > 65536 ? s->size - 65536 : 0;
    n = rd(s, b, 65536); s->fpos = keep;
    for (i = n - 27; i >= 0; i--) if (!memcmp(b + i, "OggS", 4) && b[i + 13] < 128) { for (k = 7; k >= 0; k--) g = g << 8 | b[i + 6 + k]; break; }
    free(b); return g;
}

static int open_flac(source *s, int ogg)
{
    FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
    if (!d) return SRC_ERR_MEM;
    s->dec = d;
    FLAC__stream_decoder_set_metadata_respond(d, FLAC__METADATA_TYPE_VORBIS_COMMENT);
    FLAC__stream_decoder_set_metadata_respond(d, FLAC__METADATA_TYPE_PICTURE);
    if ((ogg ? FLAC__stream_decoder_init_ogg_stream : FLAC__stream_decoder_init_stream)(d, f_read, f_seek, f_tell, f_len, f_eof, f_write, f_meta, f_err, s)
        != FLAC__STREAM_DECODER_INIT_STATUS_OK) return SRC_ERR_MEM;
    if (!FLAC__stream_decoder_process_until_end_of_metadata(d) || !s->rate) return SRC_ERR_FORMAT;
    if (!s->frames && ogg) s->frames = last_granule(s);
    return s->err;
}

int src_open(source *s, src_read_fn f, void *ctx, int64_t size)
{
    uint8_t b[320]; long n; int e, k;
    memset(s, 0, sizeof *s); s->rd = f; s->ctx = ctx; s->size = size;
    n = rd(s, b, sizeof b); s->fpos = 0;
    if (n < 0) return SRC_ERR_READ;
    k = src_probe(b, n);
    s->kind = k > K_FLAC ? K_FLAC : k;
    e = k == K_OPUS ? open_opus(s) : k == K_VORBIS ? open_vorbis(s) : k ? open_flac(s, k > K_FLAC) : SRC_ERR_FORMAT;
    s->codec = s->kind == K_OPUS ? "Opus" : s->kind == K_VORBIS ? "Vorbis" : "FLAC";
    if (!e && (s->frames <= 0 || s->in_channels < 1 || s->in_channels > 8 || !s->rate)) e = SRC_ERR_FORMAT;
    if (e) { src_close(s); return e; }
    s->channels = s->in_channels == 1 ? 1 : 2; s->pos = 0;
    return 0;
}

void src_close(source *s)
{
    uint32_t i;
    if (s->dec) {
        if (s->kind == K_OPUS) op_free((OggOpusFile *)s->dec);
        else if (s->kind == K_VORBIS) { ov_clear((OggVorbis_File *)s->dec); free(s->dec); }
        else FLAC__stream_decoder_delete((FLAC__StreamDecoder *)s->dec);
    }
    for (i = 0; i < s->ntags; i++) free(s->tags[i].key);
    free(s->tags); free(s->picture); free(s->buf); free(s->ibuf); free(s->fir); free(s->in); free(s->raw);
    memset(s, 0, sizeof *s);
}

/* --- decoding --- */
/* Fills the buffer with the next frames; returns 0 at the end of the stream. */
static int fill(source *s)
{
    int64_t next = s->pos + s->buf_len; int r, k; long i;
    s->pos = next; s->buf_len = 0;
    if (s->kind == K_FLAC) {
        FLAC__StreamDecoder *d = (FLAC__StreamDecoder *)s->dec;
        while (!s->buf_len) {
            FLAC__StreamDecoderState st = FLAC__stream_decoder_get_state(d);
            if (st >= FLAC__STREAM_DECODER_END_OF_STREAM || !FLAC__stream_decoder_process_single(d)) return 0;
        }
        return 1;
    }
    if (grow(s, CHUNK)) return 0;
    if (s->kind == K_OPUS) {
        do r = s->channels == 1 ? op_read_float((OggOpusFile *)s->dec, s->buf, CHUNK, NULL) : op_read_float_stereo((OggOpusFile *)s->dec, s->buf, CHUNK * 2); while (r == OP_HOLE);
        if (r <= 0) return 0;
        s->buf_len = (uint32_t)r; return 1;
    } else {
        float **p; long n; int b;
        do n = ov_read_float((OggVorbis_File *)s->dec, &p, 4096, &b); while (n == OV_HOLE);
        if (n <= 0) return 0;
        if (s->in_channels == 1) memcpy(s->buf, p[0], (size_t)n * sizeof(float));
        else if (s->in_channels == 2) for (i = 0; i < n; i++) { s->buf[2 * i] = p[0][i]; s->buf[2 * i + 1] = p[1][i]; }
        else {
            float l[8], q[8]; weights(s->in_channels, 1, l, q);
            for (i = 0; i < n; i++) {
                float x = 0, y = 0;
                for (k = 0; k < s->in_channels; k++) { x += l[k] * p[k][i]; y += q[k] * p[k][i]; }
                s->buf[2 * i] = x; s->buf[2 * i + 1] = y;
            }
        }
        s->buf_len = (uint32_t)n; return 1;
    }
}

static void seek_to(source *s, int64_t pos)
{
    int ok;
    s->buf_len = 0; s->pos = pos;
    if (s->kind == K_OPUS) {                                /* 250 ms of extra preroll: the decoder converges slowly */
        s->pos = pos > 12000 ? pos - 12000 : 0;
        ok = !op_pcm_seek((OggOpusFile *)s->dec, s->pos);
    }
    else if (s->kind == K_VORBIS) ok = !ov_pcm_seek((OggVorbis_File *)s->dec, pos);
    else {
        FLAC__StreamDecoder *d = (FLAC__StreamDecoder *)s->dec;
        s->seeks = 0;
        /* the write callback delivers the frame that starts at the target */
        if (!(ok = FLAC__stream_decoder_seek_absolute(d, (FLAC__uint64)pos)) && FLAC__stream_decoder_get_state(d) == FLAC__STREAM_DECODER_SEEK_ERROR)
            FLAC__stream_decoder_flush(d);
    }
    if (!ok) { s->err = SRC_ERR_READ; s->buf_len = 0; }
}

/* QuickTime 6 wraps around beyond full scale when it converts float samples to 16 bits */
static float limit(const source *s, float f) { return !s->clip ? f : f > .99996f ? .99996f : f < -1.f ? -1.f : f; }

static void put(source *s, uint8_t *o, uint32_t from, uint32_t n)
{
    uint32_t i, c = (uint32_t)s->channels; n *= c;
    if (s->format == SRC_F32) {
        const float *p = s->buf + from * c;
        for (i = 0; i < n; i++, o += 4) { union { float f; uint32_t u; } v; v.f = limit(s, p[i]); o[0] = (uint8_t)(v.u >> 24); o[1] = (uint8_t)(v.u >> 16); o[2] = (uint8_t)(v.u >> 8); o[3] = (uint8_t)v.u; }
    } else {
        const int32_t *p = s->ibuf + from * c; int sh = (s->format == SRC_S16 ? 16 : 24) - s->shift;
        for (i = 0; i < n; i++) {
            int32_t v = sh >= 0 ? (int32_t)((uint32_t)p[i] << sh) : p[i] >> -sh;
            if (s->format == SRC_S24) *o++ = (uint8_t)(v >> 16);
            *o++ = (uint8_t)(v >> 8); *o++ = (uint8_t)v;
        }
    }
}

static int read_full(source *s, int64_t pos, uint8_t *out, uint32_t n)
{
    uint32_t fb = (uint32_t)(s->channels * s->format); int64_t d;
    s->err = 0;
    if (pos < s->pos || pos > s->pos + s->buf_len + s->rate / 2) seek_to(s, pos);
    while (n && !s->err) {
        uint32_t k;
        d = pos - s->pos;
        if (d < 0) {                                        /* hole in the stream: silence up to the buffer */
            k = -d < (int64_t)n ? (uint32_t)-d : n; memset(out, 0, k * fb);
        } else if (d >= s->buf_len) { if (!fill(s)) break; continue; }
        else { k = s->buf_len - (uint32_t)d; if (k > n) k = n; put(s, out, (uint32_t)d, k); }
        out += k * fb; pos += k; n -= k;
    }
    memset(out, 0, n * fb);
    return s->err;
}

/* --- sample rate reduction: windowed sinc, stop band from the new Nyquist frequency --- */
#define TAPS(d) (64 * (d) + 1)
#define BLOCK 1024

int src_reduce(source *s, int d)
{
    int n = TAPS(d), i; double c = n / 2, sum = 0;
    if (d < 2) return 0;
    s->fir = (float *)malloc(n * sizeof(float));
    s->in = (float *)malloc((BLOCK * d + n) * s->channels * sizeof(float));
    s->raw = (uint8_t *)malloc((BLOCK * d + n) * s->channels * 4);
    if (!s->fir || !s->in || !s->raw) return SRC_ERR_MEM;
    for (i = 0; i < n; i++) {
        double x = i - c, w = .35875 + .48829 * cos(M_PI * x / c) + .14128 * cos(2 * M_PI * x / c) + .01168 * cos(3 * M_PI * x / c), f = .46 / d;
        s->fir[i] = (float)(w * (x == 0 ? 2 * f : sin(2 * M_PI * f * x) / (M_PI * x))); sum += s->fir[i];
    }
    for (i = 0; i < n; i++) s->fir[i] = (float)(s->fir[i] / sum);
    s->div = d; s->rate /= d; s->frames = (s->frames + d - 1) / d; s->in_len = 0;
    return 0;
}

static int load(source *s, int64_t from, uint32_t n)        /* makes s->in hold n frames starting at from */
{
    uint32_t c = s->channels, have = 0, skip = 0, i; int e = 0;
    if (from >= s->in_pos && from < s->in_pos + s->in_len) { have = (uint32_t)(s->in_pos + s->in_len - from); if (have > n) have = n; memmove(s->in, s->in + (from - s->in_pos) * c, have * c * sizeof(float)); }
    s->in_pos = from; s->in_len = n; from += have; n -= have;
    if (from < 0) { skip = -from < (int64_t)n ? (uint32_t)-from : n; memset(s->in + have * c, 0, skip * c * sizeof(float)); from += skip; n -= skip; }
    if (n && !(e = read_full(s, from, s->raw, n))) {
        float *o = s->in + (have + skip) * c; const uint8_t *p = s->raw;
        for (i = 0; i < n * c; i++, p += s->format)
            if (s->format == SRC_F32) { union { uint32_t u; float f; } v; v.u = be32(p); o[i] = v.f; }
            else if (s->format == SRC_S24) o[i] = (float)((int32_t)((uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8) >> 8);
            else o[i] = (float)(int16_t)(p[0] << 8 | p[1]);
    }
    if (e) s->in_len = 0;
    return e;
}

int src_read(source *s, int64_t pos, uint8_t *out, uint32_t n)
{
    int d = s->div, t = TAPS(d), e, k; uint32_t i, j, c = s->channels;
    if (d < 2) return read_full(s, pos, out, n);
    for (; n; ) {
        uint32_t b = n < BLOCK ? n : BLOCK;
        if ((e = load(s, pos * d - t / 2, (b - 1) * d + t))) return e;
        for (i = 0; i < b; i++) for (j = 0; j < c; j++, out += s->format) {
            /* the filter is symmetric: one multiplication for two samples */
            const float *p = s->in + (size_t)i * d * c + j, *q = p + (size_t)(t - 1) * c, *h = s->fir; float y = 0;
            for (k = t / 2; k >= 4; k -= 4, h += 4, p += 4 * c, q -= 4 * c)
                y += h[0] * (p[0] + q[0]) + h[1] * (p[c] + *(q - c)) + h[2] * (p[2 * c] + *(q - 2 * c)) + h[3] * (p[3 * c] + *(q - 3 * c));
            y += *h * *p;
            if (s->format == SRC_F32) { union { uint32_t u; float f; } v; v.f = limit(s, y); out[0] = v.u >> 24; out[1] = v.u >> 16; out[2] = v.u >> 8; out[3] = v.u; }
            else {
                float m = s->format == SRC_S24 ? 8388607.f : 32767.f; int32_t v = (int32_t)floor((y > m ? m : y < -m ? -m : y) + .5); uint8_t *o = out;
                if (s->format == SRC_S24) *o++ = v >> 16;
                o[0] = v >> 8; o[1] = v;
            }
        }
        pos += b; n -= b;
    }
    return 0;
}
