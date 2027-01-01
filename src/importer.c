/* QuickTime movie importer for Opus, Vorbis and FLAC: one PCM sound track served by the data handler in reader.c. */
#include <stdlib.h>
#include <string.h>
#include "component.h"

#define FRAMES_PER_CHUNK 8192

/* --- tags --- */
static void add_text(Movie m, OSType key, const char *v)
{
    /* plain text user data: what QuickTime Player and older applications read */
    UserData ud = GetMovieUserData(m); CFStringRef s; CFIndex n; Handle h;
    if (!v || !*v || !ud || !(s = CFStringCreateWithCString(NULL, v, kCFStringEncodingUTF8))) return;
    n = strlen(v) * 2 + 4;
    if ((h = NewHandle(n))) {
        HLock(h);
        if (CFStringGetCString(s, *h, n, kCFStringEncodingMacRoman)) {
            HUnlock(h); SetHandleSize(h, strlen(*h)); AddUserDataText(ud, h, key, 1, langEnglish);
        }
        DisposeHandle(h);
    }
    CFRelease(s);
}

typedef struct { uint8_t *p; uint32_t n, cap; int bad; } blob;
static void put(blob *b, const void *p, uint32_t n)
{
    if (b->bad) return;
    if (b->n + n > b->cap) {
        uint32_t c = (b->n + n) * 2 + 256; uint8_t *q = (uint8_t *)realloc(b->p, c);
        if (!q) { b->bad = 1; return; }
        b->p = q; b->cap = c;
    }
    if (p) memcpy(b->p + b->n, p, n); else memset(b->p + b->n, 0, n);
    b->n += n;
}
static void put32(blob *b, uint32_t v) { uint8_t t[4]; t[0] = v >> 24; t[1] = v >> 16; t[2] = v >> 8; t[3] = v; put(b, t, 4); }
static void item(blob *b, OSType key, uint32_t type, const void *v, uint32_t n)
{
    if (!v || !n) return;
    put32(b, 24 + n); put32(b, key); put32(b, 16 + n); put32(b, 'data'); put32(b, type); put32(b, 0); put(b, v, n);
}
static void pair(blob *b, OSType key, const char *num, const char *total, uint32_t size)
{
    uint8_t t[8]; int n = num ? atoi(num) : 0, k = 0; const char *s;
    if (n <= 0 || n > 65535) return;
    if (total) k = atoi(total); else if ((s = strchr(num, '/'))) k = atoi(s + 1);
    if (k < 0 || k > 65535) k = 0;
    memset(t, 0, 8); t[2] = n >> 8; t[3] = n; t[4] = k >> 8; t[5] = k; item(b, key, 0, t, size);
}
static const char *either(const source *s, const char *a, const char *b) { const char *v = src_tag_get(s, a); return v ? v : src_tag_get(s, b); }

static void tags(Movie m, const source *s)
{
    static const struct { const char *tag; OSType key; } T[] = {
        {"TITLE", 0xA96E616D}, {"ARTIST", 0xA9415254}, {"ALBUM", 0xA9616C62}, {"GENRE", 0xA967656E},
        {"COMPOSER", 0xA9777274}, {"DATE", 0xA9646179}, {"COMMENT", 0xA9636D74}, {"LYRICS", 0xA96C7972}};
    static const uint8_t hdlr[33] = {0, 0, 0, 33, 'h', 'd', 'l', 'r', 0, 0, 0, 0, 0, 0, 0, 0, 'm', 'd', 'i', 'r', 'a', 'p', 'p', 'l'};
    unsigned i; const char *v; blob b; uint32_t n; Handle h; UserData ud = GetMovieUserData(m);
    for (i = 0; i < sizeof T / sizeof *T; i++) add_text(m, T[i].key, src_tag_get(s, T[i].tag));
    if (!ud) return;
    /* the 'meta' block of .m4a files: the only place where iTunes looks for year, artwork and Unicode text */
    memset(&b, 0, sizeof b);
    put32(&b, 0); put(&b, hdlr, 33); put32(&b, 0); put32(&b, 'ilst');
    for (i = 0; i < sizeof T / sizeof *T; i++) if ((v = src_tag_get(s, T[i].tag))) item(&b, T[i].key, 1, v, strlen(v));
    if ((v = either(s, "ALBUMARTIST", "ALBUM ARTIST"))) item(&b, 'aART', 1, v, strlen(v));
    if ((v = src_tag_get(s, "COMPILATION")) && atoi(v) == 1) { uint8_t one = 1; item(&b, 'cpil', 21, &one, 1); }
    pair(&b, 'trkn', src_tag_get(s, "TRACKNUMBER"), either(s, "TRACKTOTAL", "TOTALTRACKS"), 8);
    pair(&b, 'disk', src_tag_get(s, "DISCNUMBER"), either(s, "DISCTOTAL", "TOTALDISCS"), 6);
    if (s->picture_size > 8) item(&b, 'covr', s->picture[0] == 0x89 ? 14 : 13, s->picture, s->picture_size);
    if (!b.bad) {
        n = b.n - 37; b.p[37] = n >> 24; b.p[38] = n >> 16; b.p[39] = n >> 8; b.p[40] = n;
        if (!PtrToHand(b.p, &h, b.n)) { AddUserData(ud, h, 'meta'); DisposeHandle(h); }
    }
    free(b.p);
}

/* --- movie --- */
static OSErr describe(const source *s, SoundDescriptionHandle *out)
{
    SoundDescriptionV1Handle h; SoundDescriptionV1 *d;
    if (s->rate > 65535) {                                  /* needs QuickTime 7 */
        SoundDescriptionV2 **v = (SoundDescriptionV2 **)NewHandleClear(sizeof(SoundDescriptionV2)), *p;
        if (!v) return memFullErr;
        p = *v; p->descSize = p->sizeOfStructOnly = sizeof *p; p->dataFormat = 'lpcm'; p->version = 2;
        p->always3 = 3; p->always16 = 16; p->alwaysMinus2 = -2; p->always65536 = 65536; p->always7F000000 = 0x7F000000;
        p->audioSampleRate = s->rate; p->numAudioChannels = s->channels; p->constBitsPerChannel = 8 * s->format;
        p->formatSpecificFlags = kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsPacked | (s->format == SRC_F32 ? kAudioFormatFlagIsFloat : kAudioFormatFlagIsSignedInteger);
        p->constBytesPerAudioPacket = s->format * s->channels; p->constLPCMFramesPerAudioPacket = 1;
        *out = (SoundDescriptionHandle)v; return noErr;
    }
    h = (SoundDescriptionV1Handle)NewHandleClear(sizeof(SoundDescriptionV1));
    if (!h) return memFullErr;
    d = *h;
    d->desc.descSize = sizeof *d;
    d->desc.dataFormat = s->format == SRC_F32 ? kFloat32Format : s->format == SRC_S24 ? k24BitFormat : k16BitBigEndianFormat;
    d->desc.version = 1; d->desc.numChannels = s->channels; d->desc.sampleSize = 16;
    d->desc.sampleRate = (UnsignedFixed)(s->rate << 16);
    d->samplesPerPacket = 1; d->bytesPerPacket = s->format; d->bytesPerFrame = s->format * s->channels; d->bytesPerSample = s->format;
    *out = (SoundDescriptionHandle)h;
    return noErr;
}

static ComponentResult import(Handle ref, OSType type, Movie m, Track target, Track *used, TimeValue at, TimeValue *dur, long in, long *outFlags)
{
    datafile f; source s; OSErr e; Track t = NULL; Media md; Handle r = NULL; SoundDescriptionHandle sd = NULL; Boolean made = false;
    SampleReference64Record *sr = NULL; TimeValue start = 0, len; TimeScale ts; long i, n; int x; uint32_t fb; xiph_ref xr; long qt = 0;

    if (outFlags) *outFlags = 0;
    if (dur) *dur = 0;
    if ((e = datafile_open(&f, ref, type))) return e;
    if ((x = src_open(&s, datafile_read, &f, f.size))) { datafile_close(&f); return x == SRC_ERR_MEM ? memFullErr : x == SRC_ERR_READ ? ioErr : invalidMovie; }
    xr.type = type; xr.div = 1;
    if (s.rate > 65535 && (Gestalt(gestaltQuickTimeVersion, &qt) || qt < 0x07000000)) {
        while (s.rate / xr.div > 65535) xr.div *= 2;
        if (src_reduce(&s, xr.div)) { e = memFullErr; goto end; }
    }
    if (s.frames > 0x7fffffff) { e = invalidMovie; goto end; }
    if ((e = PtrToHand(&xr, &r, sizeof xr))) goto end;
    if ((e = HandAndHand(ref, r))) goto end;

    if (GetMovieTrackCount(m) == 0) SetMovieTimeScale(m, s.rate);
    ts = GetMovieTimeScale(m);
    if (target && (in & movieImportMustUseTrack)) t = target;
    else { t = NewMovieTrack(m, 0, 0, kFullVolume); made = true; }
    if (!t) { e = GetMoviesError(); goto end; }
    md = made ? NewTrackMedia(t, SoundMediaType, s.rate, r, kXiphDataRef) : GetTrackMedia(t);
    if (!md) { e = GetMoviesError(); goto end; }
    if ((e = describe(&s, &sd))) goto end;

    fb = s.channels * s.format; n = (long)((s.frames + FRAMES_PER_CHUNK - 1) / FRAMES_PER_CHUNK);
    if (!(sr = (SampleReference64Record *)calloc(n, sizeof *sr))) { e = memFullErr; goto end; }
    for (i = 0; i < n; i++) {
        int64_t p = (int64_t)i * FRAMES_PER_CHUNK, o = p * fb, k = s.frames - p < FRAMES_PER_CHUNK ? s.frames - p : FRAMES_PER_CHUNK;
        sr[i].dataOffset.hi = (SInt32)(o >> 32); sr[i].dataOffset.lo = (UInt32)o;
        sr[i].dataSize = (UInt32)(k * fb); sr[i].durationPerSample = 1; sr[i].numberOfSamples = (UInt32)k;
    }
    if ((e = AddMediaSampleReferences64(md, (SampleDescriptionHandle)sd, n, sr, &start))) goto end;
    if ((e = InsertMediaIntoTrack(t, at, start, (TimeValue)s.frames, fixed1))) goto end;
    len = ts == (TimeScale)s.rate ? (TimeValue)s.frames : (TimeValue)(s.frames * ts / s.rate);
    if (dur) *dur = len;
    if (used) *used = t;
    if (outFlags) *outFlags = movieImportCreateTrack & in;
    tags(m, &s);
end:
    if (e && made && t) DisposeMovieTrack(t);
    if (sd) DisposeHandle((Handle)sd);
    if (r) DisposeHandle(r);
    free(sr); src_close(&s); datafile_close(&f);
    return e;
}

static ComponentResult validate(Handle ref, OSType type, UInt8 *ok)
{
    datafile f; source s; UInt8 b[320]; OSErr e; long n;
    if (!ok) return paramErr;
    *ok = 0;
    if ((e = datafile_open(&f, ref, type))) return e;
    n = datafile_read(&f, 0, b, f.size < 320 ? (long)f.size : 320);
    if (n >= 3 && !memcmp(b, "ID3", 3)) { if (!src_open(&s, datafile_read, &f, f.size)) { *ok = 128; src_close(&s); } }
    else if (n > 0 && src_probe(b, n)) *ok = 128;
    datafile_close(&f);
    return noErr;
}

static OSErr spec_ref(const FSSpec *f, Handle *h) { return NewAlias(NULL, f, (AliasHandle *)h); }

__attribute__((visibility("default")))
ComponentResult XiphImporterEntry(ComponentParameters *params, Handle storage)
{
    ComponentResult e; Handle ref = NULL; (void)storage;
    switch (params->what) {
    case kComponentOpenSelect: case kComponentCloseSelect: return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect:
        switch (PARAM_SHORT(1, 1)) {
        case kComponentOpenSelect: case kComponentCloseSelect: case kComponentVersionSelect: case kComponentCanDoSelect:
        case kMovieImportFileSelect: case kMovieImportDataRefSelect: case kMovieImportValidateSelect:
        case kMovieImportValidateDataRefSelect: case kMovieImportGetMIMETypeListSelect: return 1;
        }
        return 0;
    case kMovieImportFileSelect:
        if ((e = spec_ref(PARAM(const FSSpec *, 1, 8), &ref))) return e;
        e = import(ref, rAliasType, PARAM(Movie, 2, 8), PARAM(Track, 3, 8), PARAM(Track *, 4, 8), PARAM(TimeValue, 5, 8),
                   PARAM(TimeValue *, 6, 8), PARAM(long, 7, 8), PARAM(long *, 8, 8));
        DisposeHandle(ref); return e;
    case kMovieImportDataRefSelect:
        return import(PARAM(Handle, 1, 9), PARAM(OSType, 2, 9), PARAM(Movie, 3, 9), PARAM(Track, 4, 9), PARAM(Track *, 5, 9),
                      PARAM(TimeValue, 6, 9), PARAM(TimeValue *, 7, 9), PARAM(long, 8, 9), PARAM(long *, 9, 9));
    case kMovieImportValidateSelect: {
        UInt8 v = 0; Boolean *b = PARAM(Boolean *, 3, 3);
        if ((e = spec_ref(PARAM(const FSSpec *, 1, 3), &ref))) return e;
        e = validate(ref, rAliasType, &v); DisposeHandle(ref); if (b) *b = v != 0; return e; }
    case kMovieImportValidateDataRefSelect: return validate(PARAM(Handle, 1, 3), PARAM(OSType, 2, 3), PARAM(UInt8 *, 3, 3));
    case kMovieImportGetMIMETypeListSelect: {
        static const char *const M[][3] = {{"audio/ogg", "ogg", "Ogg Audio"}, {"audio/opus", "opus", "Opus Audio"}, {"audio/flac", "flac", "FLAC Audio"}, {"audio/x-flac", "flac", "FLAC Audio"}};
        QTAtomContainer *o = PARAM(QTAtomContainer *, 1, 1); OSErr x; int i;
        if (!o) return paramErr;
        if ((x = QTNewAtomContainer(o))) return x;
        for (i = 0; i < 4 && !x; i++) {
            if (!(x = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoMimeTypeTag, i + 1, 0, strlen(M[i][0]), (void *)M[i][0], NULL)) &&
                !(x = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoFileExtensionTag, i + 1, 0, strlen(M[i][1]), (void *)M[i][1], NULL)))
                x = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoDescriptionTag, i + 1, 0, strlen(M[i][2]), (void *)M[i][2], NULL);
        }
        return x; }
    }
    return badComponentSelector;
}
