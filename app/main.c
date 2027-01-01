/* Add to iTunes: gives Opus, Vorbis and FLAC files the 'OggS' file type, then hands them to iTunes.
   That type and the .ogg extension are all iTunes recognizes. File contents are not modified.
   Files and folders come from a drop on the icon, or from a folder dialog.
   iTunes 3 knows neither: it only takes real movie files. For it, small link movies that point to the music are
   written in ~/Music/iTunes 3 Links, and those are handed over instead.
   With paths on the command line: marks them, prints how many succeeded and failed, and stops there. */
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>
#include <fts.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static long good, failed;
static AEDescList *links;       /* when set, walk() makes link movies and lists them here */

/* Writes the movie QuickTime makes of this file, without its sound: a few KB that point to the original. */
static int link_movie(const char *p)
{
    FSRef r; AliasHandle a = NULL; Movie m = NULL; short id = 0; Handle h; FILE *f; OSErr e; unsigned long x = 5381; const char *c, *name = strrchr(p, '/'), *home = getenv("HOME");
    char out[4096]; size_t n, w; int q;
    if (!name++ || !home) return 1;
    if (FSPathMakeRef((const UInt8 *)p, &r, NULL) || FSNewAlias(NULL, &r, &a)) return 1;
    e = NewMovieFromDataRef(&m, newMovieActive, &id, (Handle)a, rAliasType);
    DisposeHandle((Handle)a);
    if (e || !m) return 1;
    h = NewHandle(0); e = PutMovieIntoHandle(m, h); DisposeMovie(m);
    if (e || (n = GetHandleSize(h)) < 8 || memcmp(*h + 4, "moov", 4)) { DisposeHandle(h); return 1; }
    /* One folder per source folder and extension, so that files with the same name do not collide. */
    for (c = p; c < name; c++) x = (x * 33 ^ (unsigned char)*c) & 0xFFFFFFFF;
    for (c = strrchr(name, '.'); c && *c; c++) x = (x * 33 ^ (unsigned char)*c) & 0xFFFFFFFF;
    snprintf(out, sizeof out, "%s/Music", home); mkdir(out, 0755);
    snprintf(out, sizeof out, "%s/Music/iTunes 3 Links", home); mkdir(out, 0755);
    snprintf(out, sizeof out, "%s/Music/iTunes 3 Links/%08lx", home, x); mkdir(out, 0755);
    q = snprintf(out, sizeof out, "%s/Music/iTunes 3 Links/%08lx/%.*s.mov", home, x, (int)(strrchr(name, '.') - name), name);
    if (q >= (int)sizeof out || !(f = fopen(out, "wb"))) { DisposeHandle(h); return 1; }
    HLock(h); w = fwrite(*h, 1, n, f); DisposeHandle(h);
    if (fclose(f) || w != n) { unlink(out); return 1; }
    return FSPathMakeRef((const UInt8 *)out, &r, NULL) || FSNewAlias(NULL, &r, &a) || (HLock((Handle)a), AEPutPtr(links, 0, typeAlias, *a, GetHandleSize((Handle)a))) || (DisposeHandle((Handle)a), 0);
}

static int is_audio(const char *p)
{
    unsigned char b[36]; FILE *f = fopen(p, "rb"); size_t n; long skip;
    if (!f) return -1;
    n = fread(b, 1, sizeof b, f);
    if (n == sizeof b && !memcmp(b, "ID3", 3)) {            /* some FLAC files start with an ID3 tag */
        skip = 10 + ((b[6] & 127L) << 21 | (b[7] & 127) << 14 | (b[8] & 127) << 7 | (b[9] & 127));
        n = fseek(f, skip, SEEK_SET) ? 0 : fread(b, 1, sizeof b, f);
    }
    fclose(f);
    if (n < sizeof b) return 0;
    if (!memcmp(b, "fLaC", 4)) return 1;
    return !memcmp(b, "OggS", 4) && (!memcmp(b + 28, "OpusHead", 8) || !memcmp(b + 28, "\001vorbis", 7) || !memcmp(b + 28, "\177FLAC", 5));
}

static int mark(const char *p)
{
    FSRef r; FSCatalogInfo i; FileInfo *fi = (FileInfo *)i.finderInfo;
    if (FSPathMakeRef((const UInt8 *)p, &r, NULL) || FSGetCatalogInfo(&r, kFSCatInfoFinderInfo, &i, NULL, NULL, NULL)) return 1;
    if (fi->fileType == 'OggS') return 0;
    fi->fileType = 'OggS';
    return FSSetCatalogInfo(&r, kFSCatInfoFinderInfo, &i) != noErr;
}

static void walk(const char *path)
{
    char *list[2]; FTS *t; FTSENT *e; const char *x; int o;
    list[0] = (char *)path; list[1] = NULL;
    if (!(t = fts_open(list, FTS_PHYSICAL | FTS_NOCHDIR, NULL))) { failed++; return; }
    while ((e = fts_read(t))) {
        if (e->fts_info != FTS_F || e->fts_name[0] == '.' || !(x = strrchr(e->fts_name, '.'))) continue;
        if (strcasecmp(x, ".opus") && strcasecmp(x, ".ogg") && strcasecmp(x, ".oga") && strcasecmp(x, ".flac") && strcasecmp(x, ".fla")) continue;
        if (!(o = is_audio(e->fts_accpath))) continue;
        if (o < 0 || (links ? link_movie(e->fts_path) : mark(e->fts_accpath))) failed++; else good++;
    }
    fts_close(t);
}

static void say(CFStringRef key, CFStringRef keyText)
{
    CFStringRef a = CFCopyLocalizedString(key, ""), b = CFCopyLocalizedString(keyText, ""); DialogRef d; DialogItemIndex i;
    if (!CreateStandardAlert(kAlertCautionAlert, a, b, NULL, &d)) RunStandardAlert(d, NULL, &i);
    CFRelease(a); CFRelease(b);
}

static Boolean itunes_running(void)
{
    ProcessSerialNumber p = {0, kNoProcess}; ProcessInfoRec r;
    while (!GetNextProcess(&p)) {
        memset(&r, 0, sizeof r); r.processInfoLength = sizeof r;
        if (!GetProcessInformation(&p, &r) && r.processSignature == 'hook') return true;
    }
    return false;
}

static OSErr send_to_itunes(const AEDescList *files)
{
    OSType sig = 'hook'; AEDesc to; AppleEvent ev, reply; OSErr e; FSRef app; int i;
    if (!itunes_running()) {
        if ((e = LSFindApplicationForInfo(sig, NULL, NULL, &app, NULL)) || (e = LSOpenFSRef(&app, NULL))) return e;
        for (i = 0; i < 60 && !itunes_running(); i++) sleep(1);
    }
    if ((e = AECreateDesc(typeApplSignature, &sig, sizeof sig, &to))) return e;
    e = AECreateAppleEvent('hook', 'Add ', &to, kAutoGenerateReturnID, kAnyTransactionID, &ev);
    AEDisposeDesc(&to);
    if (e) return e;
    if (!(e = AEPutParamDesc(&ev, keyDirectObject, files))) e = AESend(&ev, &reply, kAENoReply | kAECanInteract, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
    AEDisposeDesc(&ev);
    return e;
}

static Boolean is_itunes3(void)
{
    FSRef app; CFURLRef u; CFBundleRef b = NULL; CFStringRef v = NULL; SInt32 n = 0;
    if (LSFindApplicationForInfo('hook', NULL, NULL, &app, NULL) || !(u = CFURLCreateFromFSRef(NULL, &app))) return false;
    b = CFBundleCreate(NULL, u); CFRelease(u);
    if (b && (v = CFBundleGetValueForInfoDictionaryKey(b, CFSTR("CFBundleShortVersionString"))) && CFGetTypeID(v) == CFStringGetTypeID()) n = CFStringGetIntValue(v);
    if (b) CFRelease(b);
    return n > 0 && n < 4;
}

static void process(const AEDescList *files)
{
    AEDescList made; Boolean old = is_itunes3() && !EnterMovies() && !AECreateList(NULL, 0, false, &made);
    long n = 0, i; FSRef r; UInt8 path[4096]; AEKeyword k; DescType t; Size z; OSErr e = noErr;
    good = failed = 0; links = old ? &made : NULL; AECountItems(files, &n);
    for (i = 1; i <= n; i++) {
        if (AEGetNthPtr(files, i, typeFSRef, &k, &t, &r, sizeof r, &z) || FSRefMakePath(&r, path, sizeof path)) { failed++; continue; }
        walk((char *)path);
    }
    if (good) e = send_to_itunes(old ? &made : files);
    if (old) { AEDisposeDesc(&made); links = NULL; }
    if (e) say(CFSTR("iTunes could not be opened."), CFSTR("Check that it is installed in Applications."));
    else if (failed) say(CFSTR("Some files could not be prepared."), CFSTR("Their disk may be read-only. Copy them to this Mac first."));
    else if (!good) say(CFSTR("No Opus, Vorbis or FLAC files found."), CFSTR("Drop music files or folders on this application."));
}

static pascal OSErr on_documents(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
    AEDescList l; OSErr e = AEGetParamDesc(ev, keyDirectObject, typeAEList, &l);
    if (!e) { process(&l); AEDisposeDesc(&l); }
    QuitApplicationEventLoop();
    return e;
}

static pascal OSErr on_open(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
    NavDialogCreationOptions o; NavDialogRef d; NavReplyRecord r;
    if (!NavGetDefaultDialogCreationOptions(&o)) {
        o.message = CFCopyLocalizedString(CFSTR("Folder of Opus, Vorbis or FLAC music to add to iTunes:"), "");
        if (!NavCreateChooseFolderDialog(&o, NULL, NULL, NULL, &d)) {
            if (!NavDialogRun(d) && NavDialogGetUserAction(d) == kNavUserActionChoose && !NavDialogGetReply(d, &r)) { process(&r.selection); NavDisposeReply(&r); }
            NavDialogDispose(d);
        }
        CFRelease(o.message);
    }
    QuitApplicationEventLoop();
    return noErr;
}

static pascal OSErr on_quit(const AppleEvent *ev, AppleEvent *reply, long refcon) { QuitApplicationEventLoop(); return noErr; }

int main(int argc, char **argv)
{
    int i;
    if (argc > 1 && strncmp(argv[1], "-psn", 4)) {
        for (i = 1; i < argc; i++) walk(argv[i]);
        printf("%ld %ld\n", good, failed); return failed != 0;
    }
    AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(on_open), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(on_documents), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(on_quit), 0, false);
    RunApplicationEventLoop();
    return 0;
}
