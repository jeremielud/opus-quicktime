#include "oggopus.h"
#include <stdlib.h>
#include <string.h>

#define WIN 65536u
#define MAX_TAGS_BYTES (64u << 20)

typedef struct { oo_read_fn rd; void *ctx; int64_t size, pos; uint32_t len; uint8_t *buf; } win_t;

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int64_t le64(const uint8_t *p) { return (int64_t)(le32(p) | (uint64_t)le32(p + 4) << 32); }

/* Pointer to n bytes (n <= WIN) at position pos, or NULL. */
static const uint8_t *at(win_t *w, int64_t pos, uint32_t n)
{
    if (pos < 0 || n > WIN || pos + n > w->size) return NULL;
    if (pos < w->pos || pos + n > w->pos + w->len) {
        uint32_t want = w->size - pos < WIN ? (uint32_t)(w->size - pos) : WIN;
        if (w->rd(w->ctx, pos, w->buf, want)) { w->len = 0; return NULL; }
        w->pos = pos; w->len = want;
    }
    return w->buf + (pos - w->pos);
}

int oo_packet_samples(const uint8_t *p, uint32_t n)
{
    static const short silk[4] = {480, 960, 1920, 2880};
    int c, fs, k;
    if (!n) return 0;
    c = p[0] >> 3;
    fs = c < 12 ? silk[c & 3] : c < 16 ? (c & 1 ? 960 : 480) : 120 << (c & 3);
    switch (p[0] & 3) {
        case 0: k = 1; break;
        case 3: if (n < 2) return 0; k = p[1] & 63; break;
        default: k = 2;
    }
    return k * fs > 5760 ? 0 : k * fs;
}

uint32_t oo_unsplit(uint8_t *p, uint32_t n)
{
    /* A packet can only be split after a multiple of 255 payload bytes. */
    uint32_t in = 0, out = 0;
    while (in < n) {
        if (in && out % 255 == 0 && n - in >= 27 && !memcmp(p + in, "OggS", 4) && p[in + 4] == 0 && (p[in + 5] & 1)) {
            uint32_t h = 27u + p[in + 26];
            if (h > n - in) return 0;
            in += h;
            continue;
        }
        {
            uint32_t k = n - in < 255 ? n - in : 255;
            memmove(p + out, p + in, k);
            in += k; out += k;
        }
    }
    return out;
}

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return *a == *b;
}

const char *oo_tag_get(const oo_file *f, const char *key)
{
    uint32_t i;
    for (i = 0; i < f->ntags; i++) if (ieq(f->tags[i].key, key)) return f->tags[i].value;
    return NULL;
}

/* Decodes a base64 value in place; returns the size. */
static uint32_t b64(char *s)
{
    uint8_t *o = (uint8_t *)s; uint32_t acc = 0, n = 0; int bits = 0;
    for (; *s; s++) {
        int c = *s, v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 71 :
                        c >= '0' && c <= '9' ? c + 4 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        acc = acc << 6 | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; o[n++] = (uint8_t)(acc >> bits); }
    }
    return n;
}

static int take_picture(oo_file *f, char *val)
{
    uint8_t *p = (uint8_t *)val; uint32_t n = b64(val), type, m, d, sz, o;
    if (n < 32) return 0;
    type = be32(p); m = be32(p + 4);
    if (m > n - 32) return 0;
    d = be32(p + 8 + m);
    if (d > n - 32 - m) return 0;
    o = 8 + m + 4 + d + 16;
    sz = be32(p + o); o += 4;
    if (sz > n - o || !sz) return 0;
    if (f->picture && type != 3) return 0;  /* the first one, unless a front cover follows */
    free(f->picture);
    f->picture_size = 0;
    if (!(f->picture = (uint8_t *)malloc(sz))) return OO_ERR_MEM;
    memcpy(f->picture, p + o, sz); f->picture_size = sz;
    if (m > sizeof f->picture_mime - 1) m = sizeof f->picture_mime - 1;
    memcpy(f->picture_mime, p + 8, m); f->picture_mime[m] = 0;
    return 0;
}

static int parse_tags(oo_file *f, const uint8_t *p, uint32_t n)
{
    uint32_t o, cnt, i;
    if (n < 16 || memcmp(p, "OpusTags", 8)) return OO_ERR_FORMAT;
    o = le32(p + 8);
    if (o > n - 16) return OO_ERR_FORMAT;
    o += 12; cnt = le32(p + o); o += 4;
    if (cnt > (n - o) / 4) cnt = (n - o) / 4;
    if (!(f->tags = (oo_tag *)calloc(cnt ? cnt : 1, sizeof *f->tags))) return OO_ERR_MEM;
    for (i = 0; i < cnt && n - o >= 4; i++) {
        uint32_t l = le32(p + o); char *s, *eq;
        o += 4;
        if (l > n - o) break;
        if (!(s = (char *)malloc(l + 1))) return OO_ERR_MEM;
        memcpy(s, p + o, l); s[l] = 0; o += l;
        eq = strchr(s, '=');
        if (!eq) { free(s); continue; }
        *eq = 0;
        if (ieq(s, "METADATA_BLOCK_PICTURE")) {
            int r = take_picture(f, eq + 1);
            free(s);
            if (r) return r;
            continue;
        }
        f->tags[f->ntags].key = s; f->tags[f->ntags].value = eq + 1; f->ntags++;
    }
    return 0;
}

int oo_open(oo_file *f, oo_read_fn rd, void *ctx, int64_t size)
{
    win_t w; int64_t pos = 0, last_gp = -1, first_gp = -1, before_first = 0;
    uint32_t serial = 0, cap = 0, tcap = 0, tlen = 0, i;
    uint8_t *tags = NULL; int stage = 0, err = OO_OK, open = 0; oo_packet cur;
    uint8_t toc[2]; uint32_t got = 0;  /* first payload bytes of the current packet */

    memset(f, 0, sizeof *f); memset(&cur, 0, sizeof cur);
    w.rd = rd; w.ctx = ctx; w.size = size; w.pos = 0; w.len = 0;
    if (!(w.buf = (uint8_t *)malloc(WIN))) return OO_ERR_MEM;

    while (pos + 27 <= size) {
        uint8_t h[27 + 255]; const uint8_t *q = at(&w, pos, 27);
        uint32_t nseg, body = 0, s; int64_t dpos;
        if (!q) { err = OO_ERR_READ; break; }
        if (memcmp(q, "OggS", 4) || q[4]) { if (stage < 2) err = OO_ERR_FORMAT; break; }
        nseg = q[26];
        if (!(q = at(&w, pos, 27 + nseg))) { if (stage < 2) err = OO_ERR_READ; break; }
        memcpy(h, q, 27 + nseg);
        for (s = 0; s < nseg; s++) body += h[27 + s];
        dpos = pos + 27 + nseg;
        if (dpos + body > size) { if (stage < 2) err = OO_ERR_FORMAT; break; }  /* truncated file */
        if (stage == 0) {
            if (!(q = at(&w, dpos, body)) || body < 19 || memcmp(q, "OpusHead", 8) || (q[8] & 0xf0)) { err = OO_ERR_FORMAT; break; }
            if (!(f->head = (uint8_t *)malloc(body))) { err = OO_ERR_MEM; break; }
            memcpy(f->head, q, body); f->head_size = body;
            f->channels = q[9]; f->preskip = q[10] | q[11] << 8;
            f->gain_q8 = (int16_t)(q[16] | q[17] << 8); f->family = q[18];
            serial = le32(h + 14); stage = 1; pos = dpos + body; continue;
        }
        if (le32(h + 14) != serial) {
            if (h[5] & 2 && stage == 2) break;  /* chained stream: stop after the first */
            pos = dpos + body; continue;
        }
        if (stage == 1) {
            int done = 0; uint32_t k = 0;
            for (s = 0; s < nseg; s++) { k += h[27 + s]; if (h[27 + s] < 255) { done = 1; break; } }
            if (tlen + k > MAX_TAGS_BYTES) { err = OO_ERR_FORMAT; break; }
            if (tlen + k > tcap) {
                uint8_t *t; tcap = (tlen + k) * 2;
                if (!(t = (uint8_t *)realloc(tags, tcap))) { err = OO_ERR_MEM; break; }
                tags = t;
            }
            if (k && !(q = at(&w, dpos, k))) { err = OO_ERR_READ; break; }
            memcpy(tags + tlen, q, k); tlen += k;
            if (done) { if ((err = parse_tags(f, tags, tlen))) break; stage = 2; }
            pos = dpos + body; continue;
        }
        /* audio data */
        if (open) {
            if (h[5] & 1) { cur.split = 1; cur.size += 27 + nseg; }
            else open = 0;  /* continuation lost */
        }
        {
            int skip = !open && (h[5] & 1);  /* end of a packet whose start is missing */
            int64_t o = dpos;
            for (s = 0; s < nseg; s++) {
                uint32_t l = h[27 + s], k;
                if (!skip) {
                    if (!open) { memset(&cur, 0, sizeof cur); cur.offset = o; got = 0; open = 1; }
                    for (k = 0; got < 2 && k < l; k++) {
                        if (!(q = at(&w, o + k, 1))) { err = OO_ERR_READ; goto out; }
                        toc[got++] = *q;
                    }
                    cur.size += l;
                }
                o += l;
                if (l < 255) {
                    if (open) {
                        cur.samples = (uint16_t)oo_packet_samples(toc, got);
                        open = 0;
                        if (cur.samples) {
                            if (f->npackets == cap) {
                                oo_packet *t; cap = cap ? cap * 2 : 16384;
                                if (!(t = (oo_packet *)realloc(f->packets, cap * sizeof *t))) { err = OO_ERR_MEM; goto out; }
                                f->packets = t;
                            }
                            f->packets[f->npackets++] = cur;
                            f->total_samples += cur.samples;
                        }
                    }
                    skip = 0;
                }
            }
        }
        {
            int64_t gp = le64(h + 6);
            if (gp >= 0) {
                if (first_gp < 0) { first_gp = gp; before_first = f->total_samples; }
                last_gp = gp;
            }
        }
        pos = dpos + body;
        if (h[5] & 4) break;
    }
out:
    free(tags); free(w.buf);
    if (!err && (stage < 2 || !f->npackets)) err = OO_ERR_FORMAT;
    if (err) { oo_close(f); return err; }
    f->play_samples = f->total_samples - f->preskip;
    if (last_gp >= 0) {
        /* stream start: non-zero if the file was cut from a longer stream */
        int64_t start = first_gp > before_first ? first_gp - before_first : 0;
        int64_t d = last_gp - start - f->preskip;
        if (d > 0 && d < f->play_samples) f->play_samples = d;
    }
    if (f->play_samples < 0) f->play_samples = 0;
    f->const_samples = f->packets[0].samples;
    for (i = 1; i < f->npackets; i++) if (f->packets[i].samples != f->const_samples) { f->const_samples = 0; break; }
    return OO_OK;
}

void oo_close(oo_file *f)
{
    uint32_t i;
    for (i = 0; i < f->ntags; i++) free(f->tags[i].key);
    free(f->tags); free(f->picture); free(f->packets); free(f->head);
    memset(f, 0, sizeof *f);
}
