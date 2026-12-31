/* analyze FILE...: summarizes each file and, if OPUS is defined, decodes everything. */
#include "../src/oggopus.h"
#include <stdio.h>
#include <stdlib.h>
#include <opus_multistream.h>
#include <opus.h>
static int rd(void *c, int64_t p, void *b, uint32_t n) { return fseeko((FILE *)c, p, SEEK_SET) || fread(b, 1, n, (FILE *)c) != n; }
int main(int ac, char **av)
{
    int i, bad = 0;
    for (i = 1; i < ac; i++) {
        FILE *fp = fopen(av[i], "rb"); oo_file f; int r; uint32_t k, sp = 0, mx = 0, errs = 0; int64_t dec = 0;
        if (!fp) { bad++; continue; }
        fseeko(fp, 0, SEEK_END); r = oo_open(&f, rd, fp, ftello(fp));
        if (r) { printf("ERR %d\t%s\n", r, av[i]); bad++; fclose(fp); continue; }
        if (f.family == 0) {
            OpusDecoder *d = opus_decoder_create(48000, f.channels, &r); static float pcm[5760 * 2];
            for (k = 0; k < f.npackets; k++) {
                oo_packet *p = f.packets + k; uint8_t *b = malloc(p->size); uint32_t n = p->size; int g;
                if (rd(fp, p->offset, b, n)) errs++;
                if (p->split) { sp++; n = oo_unsplit(b, n); }
                g = opus_decode_float(d, b, (int)n, pcm, 5760, 0);
                if (g != p->samples) errs++; else dec += g;
                if (p->size > mx) mx = p->size;
                free(b);
            }
            opus_decoder_destroy(d);
        }
        printf("%s\tch=%d fam=%d gain=%d const=%d packets=%u split=%u max=%u errors=%u duration=%.3f tags=%u picture=%u %s\t%s\n",
            errs || dec != f.total_samples ? "ERR" : "OK", f.channels, f.family, f.gain_q8, f.const_samples, f.npackets, sp, mx, errs,
            f.play_samples / 48000.0, f.ntags, f.picture_size, f.picture_mime, av[i]);
        if (errs) bad++;
        oo_close(&f); fclose(fp);
    }
    return bad != 0;
}
