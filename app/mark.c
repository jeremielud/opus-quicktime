/* mark PATH...: gives Ogg Opus files (folders are walked) the 'OggS' file type, because iTunes only
   recognizes Ogg by that type or by the .ogg extension. File contents are not modified.
   Prints the number of Opus files found, then the number of failures. */
#include <CoreServices/CoreServices.h>
#include <fts.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static int est_opus(const char *p)
{
    unsigned char b[36]; FILE *f = fopen(p, "rb"); size_t n;
    if (!f) return -1;
    n = fread(b, 1, sizeof b, f); fclose(f);
    return n == sizeof b && !memcmp(b, "OggS", 4) && !memcmp(b + 28, "OpusHead", 8);
}

static int marquer(const char *p)
{
    FSRef r; FSCatalogInfo i; FileInfo *fi = (FileInfo *)i.finderInfo;
    if (FSPathMakeRef((const UInt8 *)p, &r, NULL) || FSGetCatalogInfo(&r, kFSCatInfoFinderInfo, &i, NULL, NULL, NULL)) return 1;
    if (fi->fileType == 'OggS') return 0;
    fi->fileType = 'OggS';
    return FSSetCatalogInfo(&r, kFSCatInfoFinderInfo, &i) != noErr;
}

int main(int argc, char **argv)
{
    long bons = 0, rates = 0; FTS *t; FTSENT *e; const char *x; int o;
    if (argc < 2 || !(t = fts_open(argv + 1, FTS_PHYSICAL | FTS_NOCHDIR, NULL))) return 1;
    while ((e = fts_read(t))) {
        if (e->fts_info != FTS_F || e->fts_name[0] == '.' || !(x = strrchr(e->fts_name, '.'))) continue;
        if (strcasecmp(x, ".opus") && strcasecmp(x, ".ogg") && strcasecmp(x, ".oga")) continue;
        if (!(o = est_opus(e->fts_accpath))) continue;
        if (o < 0 || marquer(e->fts_accpath)) rates++; else bons++;
    }
    fts_close(t);
    printf("%ld %ld\n", bons, rates);
    return 0;
}
