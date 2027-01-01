/* decode FILE [OUTPUT.raw]: prints what was read, writes the decoded audio, then checks random seeks against it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/source.h"
static long rd(void *c, int64_t p, void *b, long n) { return fseeko((FILE *)c, p, SEEK_SET) ? -1 : (long)fread(b, 1, (size_t)n, (FILE *)c); }
int main(int ac, char **av)
{
    source s; FILE *f = fopen(av[1], "rb"), *o; int e, i, bad = 0; int64_t p; uint8_t *all, *t; uint32_t fb;
    if (ac < 2 || !f) return 2;
    fseeko(f, 0, SEEK_END);
    if ((e = src_open(&s, rd, f, ftello(f)))) { printf("open error %d\n", e); return 1; }
    if (ac > 3) src_reduce(&s, atoi(av[3]));
    fb = (uint32_t)(s.channels * s.format); all = malloc((size_t)s.frames * fb); t = malloc(70000 * fb);
    for (p = 0; p < s.frames; p += 65536) if ((e = src_read(&s, p, all + p * fb, s.frames - p < 65536 ? (uint32_t)(s.frames - p) : 65536))) { printf("read error %d at %lld\n", e, (long long)p); return 1; }
    srand(1);
    for (i = 0; i < 300; i++) {
        uint32_t n = 1 + (uint32_t)rand() % 60000, k; double m = 0; p = ((int64_t)rand() << 16 ^ rand()) % s.frames; if (p + n > s.frames) n = (uint32_t)(s.frames - p);
        if (src_read(&s, p, t, n)) { bad++; continue; }
        if (s.format != SRC_F32) bad += memcmp(t, all + p * fb, n * fb) != 0;
        else {
            for (k = 0; k < n * (uint32_t)s.channels; k++) {
                union { uint32_t u; float f; } a, b; const uint8_t *x = t + 4 * k, *y = all + p * fb + 4 * k; double d;
                a.u = (uint32_t)x[0] << 24 | x[1] << 16 | x[2] << 8 | x[3]; b.u = (uint32_t)y[0] << 24 | y[1] << 16 | y[2] << 8 | y[3];
                d = a.f - b.f; if (d < 0) d = -d; if (d > m) m = d;
            }
            if (m > 0.02) { bad++; }
        }
    }
    printf("%s %u Hz %d->%d ch fmt %d frames %lld tags %u picture %u title '%s' bad seeks %d/300\n", s.codec, s.rate, s.in_channels, s.channels, s.format, (long long)s.frames, s.ntags, s.picture_size, src_tag_get(&s, "title") ? src_tag_get(&s, "title") : "", bad);
    if (ac > 2 && (o = fopen(av[2], "wb"))) { fwrite(all, fb, (size_t)s.frames, o); fclose(o); }
    src_close(&s); return bad != 0;
}
