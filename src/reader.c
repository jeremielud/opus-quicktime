/* Data handler: presents a compressed file as a virtual file of big-endian PCM, decoded on the fly.
   QuickTime then plays plain PCM, which works the same from QuickTime 6 to 7 and with any packet duration. */
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "component.h"

OSErr datafile_open(datafile *d, Handle ref, OSType type)
{
    Component c = GetDataHandler(ref, type, kDataHCanRead); wide w; long n; OSErr e;
    d->dh = NULL; d->size = 0;
    if (!c) return couldNotResolveDataRef;
    if ((e = OpenAComponent(c, &d->dh))) { d->dh = NULL; return e; }
    if (!(e = DataHSetDataRef(d->dh, ref)) && !(e = DataHOpenForRead(d->dh))) {
        if (!DataHGetFileSize64(d->dh, &w)) d->size = (int64_t)w.hi << 32 | w.lo;
        else if (!(e = DataHGetFileSize(d->dh, &n))) d->size = n;
        if (!e) return noErr;
        DataHCloseForRead(d->dh);
    }
    CloseComponent(d->dh); d->dh = NULL;
    return e;
}

void datafile_close(datafile *d)
{
    if (d->dh) { DataHCloseForRead(d->dh); CloseComponent(d->dh); d->dh = NULL; }
}

long datafile_read(void *ctx, int64_t pos, void *buf, long n)
{
    datafile *d = (datafile *)ctx; wide w; ComponentResult e;
    if (n > d->size - pos) n = (long)(d->size - pos);
    if (n <= 0) return 0;
    w.hi = (SInt32)(pos >> 32); w.lo = (UInt32)pos;
    e = DataHScheduleData64(d->dh, (Ptr)buf, &w, n, 0, NULL, NULL);
    if (e == badComponentSelector && pos <= 0x7fffffff) e = DataHScheduleData(d->dh, (Ptr)buf, (long)pos, n, 0, NULL, NULL);
    return e ? -1 : n;
}

typedef struct {
    Handle ref; datafile file; source src; int open; int64_t size;
    uint8_t *tmp; pthread_mutex_t lock;
} reader;

static ComponentResult r_open(reader *r)
{
    Handle h; xiph_ref x; OSErr e; long n;
    if (r->open) { r->open++; return noErr; }
    if (!r->ref || (n = GetHandleSize(r->ref) - (long)sizeof x) < 0) return dataNotOpenForRead;
    memcpy(&x, *r->ref, sizeof x);
    if (!(h = NewHandle(n))) return memFullErr;
    memcpy(*h, *r->ref + sizeof x, n);
    e = datafile_open(&r->file, h, x.type);
    DisposeHandle(h);
    if (e) return e;
    if (src_open(&r->src, datafile_read, &r->file, r->file.size)) { datafile_close(&r->file); return invalidMovie; }
    if (x.div > 1 && src_reduce(&r->src, x.div)) { src_close(&r->src); datafile_close(&r->file); return memFullErr; }
    if (Gestalt(gestaltQuickTimeVersion, &n) || n < 0x07000000) r->src.clip = 1;
    r->size = r->src.frames * r->src.channels * r->src.format; r->open = 1;
    return noErr;
}

static void r_shut(reader *r)
{
    if (r->open) { src_close(&r->src); datafile_close(&r->file); free(r->tmp); r->tmp = NULL; r->open = 0; }
}

static ComponentResult r_read(reader *r, uint8_t *p, int64_t pos, long n)
{
    int64_t fb = r->src.channels * r->src.format, f; long k, off; int e = 0;
    if (!r->open) return dataNotOpenForRead;
    if (!p || pos < 0 || n < 0) return paramErr;
    if (pos + n > r->size) return eofErr;
    pthread_mutex_lock(&r->lock);
    while (n && !e) {
        f = pos / fb; off = (long)(pos % fb);
        if (!off && n >= fb) {
            k = (long)(n / fb); e = src_read(&r->src, f, p, (uint32_t)k); k *= (long)fb;
        } else {                                            /* partial frame */
            uint8_t one[8];
            k = (long)fb - off; if (k > n) k = n;
            e = src_read(&r->src, f, one, 1); memcpy(p, one + off, k);
        }
        p += k; pos += k; n -= k;
    }
    pthread_mutex_unlock(&r->lock);
    return e ? ioErr : noErr;
}

static ComponentResult r_done(ComponentResult e, DataHCompletionUPP done, Ptr p, long refcon)
{
    if (done) InvokeDataHCompletionUPP(p, refcon, (OSErr)e, done);
    return e;
}

static void put_wide(wide *w, int64_t v) { w->hi = (SInt32)(v >> 32); w->lo = (UInt32)v; }
static long clip(int64_t v) { return v > 0x7fffffff ? 0x7fffffff : (long)v; }

__attribute__((visibility("default")))
ComponentResult XiphReaderEntry(ComponentParameters *params, Handle storage)
{
    reader *r = (reader *)storage; ComponentResult e;
    switch (params->what) {
    case kComponentOpenSelect:
        if (!(r = (reader *)calloc(1, sizeof *r))) return memFullErr;
        pthread_mutex_init(&r->lock, NULL);
        SetComponentInstanceStorage(PARAM(ComponentInstance, 1, 1), (Handle)r); return noErr;
    case kComponentCloseSelect:
        if (r) { r_shut(r); if (r->ref) DisposeHandle(r->ref); pthread_mutex_destroy(&r->lock); free(r); }
        return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect:
        switch (PARAM_SHORT(1, 1)) {
        case kComponentOpenSelect: case kComponentCloseSelect: case kComponentVersionSelect: case kComponentCanDoSelect:
        case kDataHGetDataSelect: case kDataHOpenForReadSelect: case kDataHCloseForReadSelect: case kDataHSetDataRefSelect:
        case kDataHGetDataRefSelect: case kDataHCompareDataRefSelect: case kDataHTaskSelect: case kDataHScheduleDataSelect:
        case kDataHFinishDataSelect: case kDataHFlushCacheSelect: case kDataHFlushDataSelect: case kDataHGetFileSizeSelect: case kDataHCanUseDataRefSelect:
        case kDataHGetPreferredBlockSizeSelect: case kDataHIsStreamingDataHandlerSelect: case kDataHGetDataInBufferSelect:
        case kDataHGetScheduleAheadTimeSelect: case kDataHGetAvailableFileSizeSelect: case kDataHGetInfoFlagsSelect:
        case kDataHScheduleData64Select: case kDataHGetFileSize64Select: case kDataHReadAsyncSelect: case kDataHGetFileSizeAsyncSelect:
        case kDataHGetAvailableFileSize64Select: case kDataHPlaybackHintsSelect: case kDataHPlaybackHints64Select: return 1;
        }
        return 0;
    }
    if (!r) return paramErr;
    switch (params->what) {
    case kDataHCanUseDataRefSelect: {
        Handle h = PARAM(Handle, 1, 2); long *f = PARAM(long *, 2, 2);
        if (!f) return paramErr;
        *f = h && GetHandleSize(h) > (long)sizeof(xiph_ref) ? kDataHCanRead | kDataHSpecialRead : 0; return noErr; }
    case kDataHSetDataRefSelect: {
        Handle h = PARAM(Handle, 1, 1); OSErr x;
        if (!h) return paramErr;
        if ((x = HandToHand(&h))) return x;
        if (r->ref) DisposeHandle(r->ref);
        r->ref = h; return noErr; }
    case kDataHGetDataRefSelect: {
        Handle h = r->ref; OSErr x;
        if (!h) return dataNotOpenForRead;
        if (!(x = HandToHand(&h))) *PARAM(Handle *, 1, 1) = h;
        return x; }
    case kDataHCompareDataRefSelect: {
        Handle h = PARAM(Handle, 1, 2); Boolean *b = PARAM(Boolean *, 2, 2);
        if (!h || !b) return paramErr;
        *b = r->ref && GetHandleSize(h) == GetHandleSize(r->ref) && !memcmp(*h, *r->ref, GetHandleSize(h)); return noErr; }
    case kDataHOpenForReadSelect:
        pthread_mutex_lock(&r->lock); e = r_open(r); pthread_mutex_unlock(&r->lock); return e;
    case kDataHCloseForReadSelect:
        pthread_mutex_lock(&r->lock); if (r->open > 1) r->open--; else r_shut(r); pthread_mutex_unlock(&r->lock); return noErr;
    case kDataHGetFileSizeSelect: case kDataHGetAvailableFileSizeSelect:
        if (!r->open) return dataNotOpenForRead;
        *PARAM(long *, 1, 1) = clip(r->size); return noErr;
    case kDataHGetFileSize64Select: case kDataHGetAvailableFileSize64Select:
        if (!r->open) return dataNotOpenForRead;
        put_wide(PARAM(wide *, 1, 1), r->size); return noErr;
    case kDataHGetFileSizeAsyncSelect:
        if (!r->open) return dataNotOpenForRead;
        put_wide(PARAM(wide *, 1, 3), r->size);
        return r_done(noErr, PARAM(DataHCompletionUPP, 2, 3), (Ptr)PARAM(wide *, 1, 3), PARAM(long, 3, 3));
    case kDataHGetDataSelect: {
        Handle h = PARAM(Handle, 1, 4); SInt8 st = HGetState(h);
        HLock(h); e = r_read(r, (uint8_t *)*h + PARAM(long, 2, 4), PARAM(long, 3, 4), PARAM(long, 4, 4)); HSetState(h, st); return e; }
    case kDataHScheduleDataSelect:
        e = r_read(r, PARAM(uint8_t *, 1, 6), (UInt32)PARAM(long, 2, 6), PARAM(long, 3, 6));
        return r_done(e, PARAM(DataHCompletionUPP, 6, 6), PARAM(Ptr, 1, 6), PARAM(long, 4, 6));
    case kDataHScheduleData64Select: {
        const wide *w = PARAM(const wide *, 2, 6);
        e = r_read(r, PARAM(uint8_t *, 1, 6), (int64_t)w->hi << 32 | w->lo, PARAM(long, 3, 6));
        return r_done(e, PARAM(DataHCompletionUPP, 6, 6), PARAM(Ptr, 1, 6), PARAM(long, 4, 6)); }
    case kDataHReadAsyncSelect: {
        const wide *w = PARAM(const wide *, 3, 5);
        e = r_read(r, PARAM(uint8_t *, 1, 5), (int64_t)w->hi << 32 | w->lo, PARAM(long, 2, 5));
        return r_done(e, PARAM(DataHCompletionUPP, 4, 5), PARAM(Ptr, 1, 5), PARAM(long, 5, 5)); }
    case kDataHGetPreferredBlockSizeSelect:   *PARAM(long *, 1, 1) = 65536; return noErr;
    case kDataHGetScheduleAheadTimeSelect:    *PARAM(long *, 1, 1) = 2000; return noErr;
    case kDataHIsStreamingDataHandlerSelect:  *PARAM(Boolean *, 1, 1) = false; return noErr;
    case kDataHGetInfoFlagsSelect:            *PARAM(UInt32 *, 1, 1) = kDataHInfoFlagNeverStreams; return noErr;
    case kDataHGetDataInBufferSelect:         *PARAM(long *, 2, 2) = clip(r->size - PARAM(long, 1, 2)); return noErr;
    case kDataHTaskSelect: case kDataHFinishDataSelect: case kDataHFlushCacheSelect: case kDataHFlushDataSelect:
    case kDataHPlaybackHintsSelect: case kDataHPlaybackHints64Select: return noErr;
    }
    return badComponentSelector;
}
