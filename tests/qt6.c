/* qt6 FILE OUTPUT.aiff [seconds]: QuickTime 6 test (Mac OS X 10.2+). Opens, prints duration and user data, exports to AIFF,
   and with a third argument also plays at zero volume to check the clock. */
#include <QuickTime/QuickTime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static OSErr spec(const char *p, FSSpec *s)
{
    FSRef r; OSErr e = FSPathMakeRef((const UInt8 *)p, &r, NULL);
    return e ? e : FSGetCatalogInfo(&r, kFSCatInfoNone, NULL, NULL, s, NULL);
}
int main(int ac, char **av)
{
    FSSpec s, o; Handle a = NULL; Movie m = NULL; OSErr e; short id = 0; FILE *f; long v = 0, k; AbsoluteTime t0; Nanoseconds d; UserData ud; OSType t;
    if (ac < 3) return 2;
    Gestalt(gestaltQuickTimeVersion, &v);
    if ((e = EnterMovies())) { printf("EnterMovies %d\n", e); return 1; }
    if ((e = spec(av[1], &s)) || (e = NewAlias(NULL, &s, (AliasHandle *)&a))) { printf("ref %d\n", e); return 1; }
    t0 = UpTime(); e = NewMovieFromDataRef(&m, newMovieActive, &id, a, rAliasType); d = AbsoluteDeltaToNanoseconds(UpTime(), t0);
    if (e || !m) { printf("QuickTime %lx open %d\n", v, e); return 1; }
    printf("QuickTime %lx, opened in %.0f ms, tracks %ld, duration %.3f s, user data", v, (d.hi * 4294967296. + d.lo) / 1e6, GetMovieTrackCount(m), GetMovieDuration(m) / (double)GetMovieTimeScale(m));
    ud = GetMovieUserData(m);
    for (t = 0; (t = GetNextUserDataType(ud, t)); ) {
        Handle h = NewHandle(0); printf(" [%02x%.3s", (unsigned)(t >> 24), (char *)&t + 1);
        if (((t >> 24) & 255) == 0xA9 && !GetUserDataText(ud, h, t, 1, langEnglish)) printf("=%.*s", (int)GetHandleSize(h), *h);
        else if (!GetUserData(ud, h, t, 1)) printf(" %ld bytes", (long)GetHandleSize(h));
        printf("]"); DisposeHandle(h);
    }
    printf("\n"); fflush(stdout);
    if ((f = fopen(av[2], "wb"))) fclose(f);
    if ((e = spec(av[2], &o))) { printf("out %d\n", e); return 1; }
    FSpDelete(&o); t0 = UpTime();
    e = ConvertMovieToFile(m, NULL, &o, 'AIFF', 'TVOD', smSystemScript, NULL, 0, NULL); d = AbsoluteDeltaToNanoseconds(UpTime(), t0);
    printf("export %d in %.1f s\n", e, (d.hi * 4294967296. + d.lo) / 1e9);
    if (ac > 3) {
        SetMovieVolume(m, 0); GoToBeginningOfMovie(m); StartMovie(m); t0 = UpTime(); k = atoi(av[3]);
        do { MoviesTask(m, 0); d = AbsoluteDeltaToNanoseconds(UpTime(), t0); } while (d.hi * 4294967296. + d.lo < k * 1e9);
        printf("after %ld s of playback: position %.2f s, error %d\n", k, GetMovieTime(m, NULL) / (double)GetMovieTimeScale(m), GetMoviesError());
    }
    return e;
}
