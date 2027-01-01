/* find: is the component registered, does it open, does its code load? (Mac OS X 10.2+) */
#include <QuickTime/QuickTime.h>
#include <mach-o/dyld.h>
#include <stdio.h>
static void look(OSType t, OSType s)
{
    ComponentDescription d = {t, s, 0, 0, 0}, r; Component c = 0; int n = 0; ComponentInstance i; OSErr e;
    while ((c = FindNextComponent(c, &d))) { n++; GetComponentInfo(c, &r, 0, 0, 0); i = 0; e = OpenAComponent(c, &i); printf("%.4s/%.4s maker %.4s flags %lx open %d version %lx\n", (char *)&t, (char *)&s, (char *)&r.componentManufacturer, r.componentFlags, e, i ? (long)GetComponentVersion(i) : 0); if (i) CloseComponent(i); }
    if (!n) printf("%.4s/%.4s: none\n", (char *)&t, (char *)&s);
}
int main(int ac, char **av)
{
    NSObjectFileImage im; NSModule m; NSLinkEditErrors k; int en; const char *f, *s;
    EnterMovies(); look('eat ', 'OggS'); look('eat ', 'FLAC'); look('eat ', 'OPUS'); look('dhlr', 'XiPc'); look('eat ', 'MPEG');
    en = NSCreateObjectFileImageFromFile("/Library/QuickTime/Xiph.component/Contents/MacOS/Xiph", &im); printf("image %d\n", en);
    if (en == NSObjectFileImageSuccess) { m = NSLinkModule(im, "x", NSLINKMODULE_OPTION_RETURN_ON_ERROR | NSLINKMODULE_OPTION_BINDNOW); if (!m) { NSLinkEditError(&k, &en, &f, &s); printf("link error: %s\n", s); } else printf("loaded\n"); }
    return 0;
}
