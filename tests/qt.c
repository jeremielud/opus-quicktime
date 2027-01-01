/* qt FILE OUTPUT.raw RATE CHANNELS: opens through QuickTime, prints duration and tags, extracts audio (float32, RATE and CHANNELS as given). 32-bit. */
#include <QuickTime/QuickTime.h>
#include <stdio.h>
int main(int ac, char **av)
{
    Movie m = NULL; CFStringRef p; Handle ref = NULL; OSType ty; OSErr e; Boolean vrai = true; short id = 0;
    QTMetaDataRef md; MovieAudioExtractionRef x; AudioStreamBasicDescription a; FILE *o; float *buf; UInt64 tot = 0; UInt32 fl = 0;
    CFAbsoluteTime t0;
    int rate, ch; if (ac < 5) return 2; rate = atoi(av[3]); ch = atoi(av[4]);
    EnterMovies();
    p = CFStringCreateWithCString(NULL, av[1], kCFStringEncodingUTF8);
    if ((e = QTNewDataReferenceFromFullPathCFString(p, kQTNativeDefaultPathStyle, 0, &ref, &ty))) { printf("ref %d\n", e); return 1; }
    t0 = CFAbsoluteTimeGetCurrent();
    e = NewMovieFromDataRef(&m, newMovieActive, &id, ref, ty);
    if (e || !m) { printf("open %d\n", e); return 1; }
    printf("opened in %.1f ms, tracks %ld, duration %.3f s\n", (CFAbsoluteTimeGetCurrent() - t0) * 1e3, GetMovieTrackCount(m), GetMovieDuration(m) / (double)GetMovieTimeScale(m));
    if (!QTCopyMovieMetaData(m, &md)) {
        QTMetaDataItem it = kQTMetaDataItemUninitialized;
        while (!QTMetaDataGetNextItem(md, kQTMetaDataStorageFormatWildcard, it, kQTMetaDataKeyFormatWildcard, NULL, 0, &it)) {
            OSType f = 0; UInt8 k[64], *v; ByteCount kn = 0, vn = 0; UInt32 dt = 0;
            QTMetaDataGetItemProperty(md, it, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_StorageFormat, sizeof f, &f, NULL);
            QTMetaDataGetItemProperty(md, it, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_Key, sizeof k - 1, k, &kn);
            QTMetaDataGetItemProperty(md, it, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_DataType, sizeof dt, &dt, NULL);
            QTMetaDataGetItemValue(md, it, NULL, 0, &vn); v = calloc(1, vn + 1); QTMetaDataGetItemValue(md, it, v, vn, NULL);
            f = CFSwapInt32HostToBig(f); if (kn == 4) *(UInt32 *)k = CFSwapInt32HostToBig(*(UInt32 *)k);
            k[kn] = 0; printf("  [%.4s] %s type %lu, %lu octets%s%.60s\n", (char *)&f, k, (unsigned long)dt, (unsigned long)vn, dt == 1 || dt == 3 ? " : " : "", dt == 1 || dt == 3 ? (char *)v : "");
            free(v);
        }
    }
    if ((e = MovieAudioExtractionBegin(m, 0, &x))) { printf("extraction %d\n", e); return 1; }
    MovieAudioExtractionSetProperty(x, kQTPropertyClass_MovieAudioExtraction_Movie, kQTMovieAudioExtractionMoviePropertyID_AllChannelsDiscrete, sizeof vrai, &vrai);
    memset(&a, 0, sizeof a); a.mSampleRate = rate; a.mFormatID = kAudioFormatLinearPCM; a.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    a.mBitsPerChannel = 32; a.mChannelsPerFrame = ch; a.mBytesPerFrame = a.mBytesPerPacket = 4 * ch; a.mFramesPerPacket = 1;
    e = MovieAudioExtractionSetProperty(x, kQTPropertyClass_MovieAudioExtraction_Audio, kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof a, &a);
    if (e) printf("format %d\n", e);
    o = fopen(av[2], "wb"); buf = malloc(48000 * 8); t0 = CFAbsoluteTimeGetCurrent();
    while (!(fl & kQTMovieAudioExtractionComplete)) {
        AudioBufferList l; UInt32 n = 48000; l.mNumberBuffers = 1; l.mBuffers[0].mNumberChannels = ch; l.mBuffers[0].mDataByteSize = 48000 * 4 * ch; l.mBuffers[0].mData = buf;
        if ((e = MovieAudioExtractionFillBuffer(x, &n, &l, &fl))) { printf("read %d\n", e); break; }
        fwrite(buf, 4 * ch, n, o); tot += n;
    }
    fclose(o); printf("%llu frames in %.2f s\n", tot, CFAbsoluteTimeGetCurrent() - t0);
    return 0;
}
