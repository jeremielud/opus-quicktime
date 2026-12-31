/* QuickTime importer: .opus -> movie whose samples point straight into the file, no copy. 32-bit only. */
#if !__LP64__
#include <QuickTime/QuickTime.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"
#include "oggopus.h"

typedef struct { ComponentInstance moi; } Imp;

static int lire(void *ctx, int64_t pos, void *buf, uint32_t n)
{
    wide w; w.hi = (SInt32)(pos >> 32); w.lo = (UInt32)pos;
    return DataHScheduleData64((DataHandler)ctx, (Ptr)buf, &w, (long)n, 0, NULL, NULL) != noErr;
}

static OSErr ouvrir_donnees(Handle ref, OSType type, DataHandler *dh, int64_t *taille)
{
    Component c = GetDataHandler(ref, type, kDataHCanRead); wide w; OSErr e;
    *dh = NULL;
    if (!c) return couldNotResolveDataRef;
    if ((e = OpenAComponent(c, dh))) return e;
    if (!(e = DataHSetDataRef(*dh, ref)) && !(e = DataHOpenForRead(*dh))) {
        if (!(e = DataHGetFileSize64(*dh, &w))) { *taille = (int64_t)w.hi << 32 | w.lo; return noErr; }
        DataHCloseForRead(*dh);
    }
    CloseComponent(*dh); *dh = NULL;
    return e;
}

static void texte(QTMetaDataRef md, OSType commun, const char *v)
{
    if (v && *v) QTMetaDataAddItem(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatCommon,
                                   (const UInt8 *)&commun, sizeof commun, (const UInt8 *)v, strlen(v), kQTMetaDataTypeUTF8, NULL);
}

static void texte_udta(Movie m, OSType cle, const char *v)
{
    /* legacy format, the one older applications read */
    UserData ud = GetMovieUserData(m); CFStringRef s; CFIndex n; Handle h;
    if (!v || !*v || !ud || !(s = CFStringCreateWithCString(NULL, v, kCFStringEncodingUTF8))) return;
    n = strlen(v) * 2 + 4;
    if ((h = NewHandle(n))) {
        HLock(h);
        if (CFStringGetCString(s, *h, n, kCFStringEncodingMacRoman)) {
            HUnlock(h); SetHandleSize(h, strlen(*h));
            AddUserDataText(ud, h, cle, 1, langEnglish);
        }
        DisposeHandle(h);
    }
    CFRelease(s);
}

static void itunes(QTMetaDataRef md, OSType cle, const void *v, ByteCount n, UInt32 type)
{
    /* the udta/meta/ilst block of .m4a files: the only place iTunes looks for year and artwork */
    if (v && n) QTMetaDataAddItem(md, kQTMetaDataStorageFormatiTunes, kQTMetaDataKeyFormatiTunesShortForm,
                                  (const UInt8 *)&cle, sizeof cle, (const UInt8 *)v, n, type, NULL);
}

static void paire(QTMetaDataRef md, OSType cle, const char *num, const char *total)
{
    /* trkn / disk: 0, number, total as 16-bit big-endian */
    UInt8 b[8]; int n = num ? atoi(num) : 0, t = 0; const char *s;
    if (n <= 0 || n > 65535) return;
    if (total) t = atoi(total); else if ((s = strchr(num, '/'))) t = atoi(s + 1);
    if (t < 0 || t > 65535) t = 0;
    memset(b, 0, sizeof b); b[2] = n >> 8; b[3] = n; b[4] = t >> 8; b[5] = t;
    itunes(md, cle, b, cle == 'trkn' ? 8 : 6, kQTMetaDataTypeBinary);
}

static void tags(Movie m, const oo_file *f)
{
    static const struct { const char *tag; OSType commun, udta; } T[] = {
        {"TITLE", kQTMetaDataCommonKeyDisplayName, 0xA96E616D}, {"ARTIST", kQTMetaDataCommonKeyArtist, 0xA9415254},
        {"ALBUM", kQTMetaDataCommonKeyAlbum, 0xA9616C62}, {"GENRE", kQTMetaDataCommonKeyGenre, 0xA967656E},
        {"COMPOSER", kQTMetaDataCommonKeyComposer, 0xA9777274}, {"DATE", 0, 0xA9646179},
        {"COMMENT", kQTMetaDataCommonKeyComment, 0xA9636D74}};
    QTMetaDataRef md = NULL; unsigned i; const char *s;
    for (i = 0; i < sizeof T / sizeof *T; i++) texte_udta(m, T[i].udta, oo_tag_get(f, T[i].tag));
    if (QTCopyMovieMetaData(m, &md) || !md) return;
    for (i = 0; i < sizeof T / sizeof *T; i++) {
        s = oo_tag_get(f, T[i].tag);
        if (T[i].commun) texte(md, T[i].commun, s);
        if (s) itunes(md, T[i].udta, s, strlen(s), kQTMetaDataTypeUTF8);
    }
    s = oo_tag_get(f, "ALBUMARTIST"); if (!s) s = oo_tag_get(f, "ALBUM ARTIST");
    if (s) itunes(md, 'aART', s, strlen(s), kQTMetaDataTypeUTF8);
    s = oo_tag_get(f, "COMPILATION");
    if (s && atoi(s) == 1) { UInt8 un = 1; itunes(md, 'cpil', &un, 1, kQTMetaDataTypeSignedIntegerBE); }
    s = oo_tag_get(f, "TRACKTOTAL"); if (!s) s = oo_tag_get(f, "TOTALTRACKS");
    paire(md, 'trkn', oo_tag_get(f, "TRACKNUMBER"), s);
    s = oo_tag_get(f, "DISCTOTAL"); if (!s) s = oo_tag_get(f, "TOTALDISCS");
    paire(md, 'disk', oo_tag_get(f, "DISCNUMBER"), s);
    if (f->picture_size > 8) {
        OSType k = kQTMetaDataCommonKeyArtwork; UInt32 ty = f->picture[0] == 0x89 ? kQTMetaDataTypePNGImage : kQTMetaDataTypeJPEGImage;
        QTMetaDataAddItem(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatCommon, (const UInt8 *)&k, sizeof k,
                          f->picture, f->picture_size, ty, NULL);
        itunes(md, 'covr', f->picture, f->picture_size, ty);
    }
    QTMetaDataRelease(md);
}

static ComponentResult importer(Handle ref, OSType type, Movie m, Track cible, Track *utilisee, TimeValue quand, TimeValue *duree, long fl, long *sortie)
{
    DataHandler dh; int64_t taille; oo_file f; OSErr e; Track t = NULL; Media md; Boolean creee = false;
    SoundDescriptionHandle sd = NULL; SampleReference64Record *r = NULL; AudioStreamBasicDescription a; AudioChannelLayout l;
    UInt32 i, k; TimeValue debut = 0, x, dm; TimeScale ts;

    if (sortie) *sortie = 0;
    if (duree) *duree = 0;
    if ((e = ouvrir_donnees(ref, type, &dh, &taille))) return e;
    k = (UInt32)oo_open(&f, lire, dh, taille);
    DataHCloseForRead(dh); CloseComponent(dh);
    if (k) return (int)k == OO_ERR_MEM ? memFullErr : (int)k == OO_ERR_READ ? ioErr : invalidMovie;
    /* mono/stereo with constant packet duration: what all common encoders produce */
    if (f.family != 0 || f.channels > 2 || !f.const_samples || f.total_samples > 0x7fffffff) { oo_close(&f); return noCodecErr; }

    if (GetMovieTrackCount(m) == 0) SetMovieTimeScale(m, 48000);
    ts = GetMovieTimeScale(m);
    if (cible && (fl & movieImportMustUseTrack)) t = cible;
    else { t = NewMovieTrack(m, 0, 0, kFullVolume); creee = true; }
    if (!t) { e = GetMoviesError(); goto fin; }
    md = creee ? NewTrackMedia(t, SoundMediaType, 48000, ref, type) : GetTrackMedia(t);
    if (!md) { e = GetMoviesError(); goto fin; }

    memset(&a, 0, sizeof a);
    a.mSampleRate = 48000; a.mFormatID = kOpusFormat; a.mFramesPerPacket = f.const_samples; a.mChannelsPerFrame = f.channels;
    memset(&l, 0, sizeof l); l.mChannelLayoutTag = f.channels == 1 ? kAudioChannelLayoutTag_Mono : kAudioChannelLayoutTag_Stereo;
    if ((e = QTSoundDescriptionCreate(&a, &l, offsetof(AudioChannelLayout, mChannelDescriptions), f.head, f.head_size,
                                      kQTSoundDescriptionKind_Movie_AnyVersion, &sd))) goto fin;
    if (!(r = (SampleReference64Record *)calloc(f.npackets, sizeof *r))) { e = memFullErr; goto fin; }
    for (i = k = 0; i < f.npackets; i++, k++) {
        r[k].dataOffset.hi = (SInt32)(f.packets[i].offset >> 32); r[k].dataOffset.lo = (UInt32)f.packets[i].offset;
        r[k].dataSize = f.packets[i].size; r[k].durationPerSample = f.packets[i].samples; r[k].numberOfSamples = 1;
    }
    if ((e = AddMediaSampleReferences64(md, (SampleDescriptionHandle)sd, (long)k, r, &debut))) goto fin;
    /* skip the pre-skip and the end padding */
    dm = (TimeValue)f.play_samples;
    if ((e = InsertMediaIntoTrack(t, quand, debut + f.preskip, dm, fixed1))) goto fin;
    x = ts == 48000 ? dm : (TimeValue)((SInt64)dm * ts / 48000);
    if (duree) *duree = x;
    if (utilisee) *utilisee = t;
    if (sortie) *sortie = movieImportCreateTrack & fl;
    tags(m, &f);
fin:
    if (e && creee && t) DisposeMovieTrack(t);
    if (sd) DisposeHandle((Handle)sd);
    free(r); oo_close(&f);
    return e;
}

static ComponentResult valider(Handle ref, OSType type, UInt8 *ok)
{
    DataHandler dh; int64_t n; UInt8 b[64]; OSErr e;
    if (!ok) return paramErr;
    *ok = 0;
    if ((e = ouvrir_donnees(ref, type, &dh, &n))) return e;
    if (n >= 64 && !lire(dh, 0, b, 64) && !memcmp(b, "OggS", 4) && !memcmp(b + 28, "OpusHead", 8)) *ok = 128;
    DataHCloseForRead(dh); CloseComponent(dh);
    return noErr;
}

__attribute__((visibility("default")))
ComponentResult OpusImportateurEntree(ComponentParameters *params, Handle stockage)
{
    switch (params->what) {
    case kComponentOpenSelect: {
        ComponentInstance ci = PARAM(ComponentInstance, 1, 1); Imp *i = (Imp *)calloc(1, sizeof *i);
        if (!i) return memFullErr;
        i->moi = ci; SetComponentInstanceStorage(ci, (Handle)i); return noErr; }
    case kComponentCloseSelect:   free(stockage); return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect:
        switch ((SInt16)PARAM(long, 1, 1)) {
        case kComponentOpenSelect: case kComponentCloseSelect: case kComponentVersionSelect: case kComponentCanDoSelect:
        case kMovieImportFileSelect: case kMovieImportDataRefSelect: case kMovieImportValidateSelect:
        case kMovieImportValidateDataRefSelect: case kMovieImportGetMIMETypeListSelect: return 1;
        }
        return 0;
    case kMovieImportFileSelect: {
        Handle ref = NULL; OSType ty; ComponentResult r = QTNewDataReferenceFromFSSpec(PARAM(const FSSpec *, 1, 8), 0, &ref, &ty);
        if (r) return r;
        r = importer(ref, ty, PARAM(Movie, 2, 8), PARAM(Track, 3, 8), PARAM(Track *, 4, 8), PARAM(TimeValue, 5, 8),
                     PARAM(TimeValue *, 6, 8), PARAM(long, 7, 8), PARAM(long *, 8, 8));
        DisposeHandle(ref); return r; }
    case kMovieImportDataRefSelect:
        return importer(PARAM(Handle, 1, 9), PARAM(OSType, 2, 9), PARAM(Movie, 3, 9), PARAM(Track, 4, 9), PARAM(Track *, 5, 9),
                        PARAM(TimeValue, 6, 9), PARAM(TimeValue *, 7, 9), PARAM(long, 8, 9), PARAM(long *, 9, 9));
    case kMovieImportValidateSelect: {
        Handle ref = NULL; OSType ty; UInt8 v = 0; Boolean *b = PARAM(Boolean *, 3, 3);
        ComponentResult r = QTNewDataReferenceFromFSSpec(PARAM(const FSSpec *, 1, 3), 0, &ref, &ty);
        if (r) return r;
        r = valider(ref, ty, &v); DisposeHandle(ref); if (b) *b = v != 0; return r; }
    case kMovieImportValidateDataRefSelect: return valider(PARAM(Handle, 1, 3), PARAM(OSType, 2, 3), PARAM(UInt8 *, 3, 3));
    case kMovieImportGetMIMETypeListSelect: {
        QTAtomContainer *o = PARAM(QTAtomContainer *, 1, 1); OSErr e;
        static const char *mi[2] = {"audio/ogg", "audio/opus"}; int i;
        if (!o) return paramErr;
        if ((e = QTNewAtomContainer(o))) return e;
        for (i = 0; i < 2 && !e; i++) {
            if (!(e = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoMimeTypeTag, i + 1, 0, (long)strlen(mi[i]), (void *)mi[i], NULL)) &&
                !(e = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoFileExtensionTag, i + 1, 0, 4, "opus", NULL)))
                e = QTInsertChild(*o, kParentAtomIsContainer, kMimeInfoDescriptionTag, i + 1, 0, 10, "Opus Audio", NULL);
        }
        return e; }
    }
    return badComponentSelector;
}
#endif
