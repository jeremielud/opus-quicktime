/* convert FILE OUTPUT.raw: decodes through AudioConverter, hence through the installed 'adec'/'Opus' component
   (32 or 64 bits). The output starts with the pre-skip, whose length is printed. */
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/oggopus.h"
typedef struct { oo_file f; FILE *e; uint32_t i; uint8_t b[1 << 18]; AudioStreamPacketDescription d; } Src;
static int lire(void *c, int64_t pos, void *b, uint32_t n) { return fseeko(c, pos, SEEK_SET) || fread(b, 1, n, c) != n; }
static OSStatus donner(AudioConverterRef c, UInt32 *n, AudioBufferList *l, AudioStreamPacketDescription **d, void *u)
{
    Src *s = u; oo_packet *p;
    if (s->i >= s->f.npackets) { *n = 0; l->mBuffers[0].mDataByteSize = 0; return noErr; }
    p = &s->f.packets[s->i++]; if (lire(s->e, p->offset, s->b, p->size)) return -1;
    s->d.mStartOffset = 0; s->d.mVariableFramesInPacket = 0; s->d.mDataByteSize = p->size;
    l->mBuffers[0].mData = s->b; l->mBuffers[0].mDataByteSize = p->size; *n = 1; if (d) *d = &s->d;
    return noErr;
}
int main(int ac, char **av)
{
    static Src s; static float b[9600]; AudioStreamBasicDescription in = {0}, out = {0}; AudioConverterRef c; OSStatus e; FILE *o; long tot = 0;
    if (ac < 3 || !(s.e = fopen(av[1], "rb"))) return 2;
    fseeko(s.e, 0, SEEK_END); if ((e = oo_open(&s.f, lire, s.e, ftello(s.e)))) { printf("read %d\n", (int)e); return 1; }
    in.mSampleRate = out.mSampleRate = 48000; in.mFormatID = 'Opus'; in.mFramesPerPacket = s.f.const_samples;
    in.mChannelsPerFrame = out.mChannelsPerFrame = s.f.channels;
    out.mFormatID = kAudioFormatLinearPCM; out.mFormatFlags = kAudioFormatFlagsNativeFloatPacked; out.mBitsPerChannel = 32;
    out.mBytesPerFrame = out.mBytesPerPacket = 4 * s.f.channels; out.mFramesPerPacket = 1;
    if ((e = AudioConverterNew(&in, &out, &c))) { printf("AudioConverterNew %d\n", (int)e); return 1; }
    if ((e = AudioConverterSetProperty(c, kAudioConverterDecompressionMagicCookie, s.f.head_size, s.f.head))) printf("cookie %d\n", (int)e);
    o = fopen(av[2], "wb");
    for (;;) {
        AudioBufferList l; UInt32 n = 4800; l.mNumberBuffers = 1; l.mBuffers[0].mNumberChannels = s.f.channels; l.mBuffers[0].mData = b; l.mBuffers[0].mDataByteSize = sizeof b;
        e = AudioConverterFillComplexBuffer(c, donner, &s, &n, &l, NULL);
        if (n) fwrite(b, out.mBytesPerFrame, n, o); tot += n;
        if (e) { printf("decoding %d\n", (int)e); return 1; }
        if (!n) break;
    }
    fclose(o); printf("%d bits, preskip %d, %ld frames (expected %lld)\n", (int)sizeof(void *) * 8, s.f.preskip, tot, (long long)s.f.total_samples);
    return 0;
}
