/* Opus decoder for AudioToolbox/QuickTime: 'adec' / 'Opus' component. */
#include <AudioUnit/AudioUnit.h>
#include <AudioUnit/AudioCodec.h>
#include <AudioToolbox/AudioFormat.h>
#include <CoreServices/CoreServices.h>
#include <opus.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"
#include "oggopus.h"

#define TAMPON   (256 * 1024)
#define MAXPAQ   1024
#define MAXPAQOCT 8192

typedef struct {
    ComponentInstance moi;
    AudioStreamBasicDescription in, out;
    OpusDecoder *dec;
    Boolean pret, fin;
    int gain;
    UInt8 *cookie; UInt32 cookie_taille;
    UInt8 *buf; UInt32 debut, rempli;
    UInt32 taille[MAXPAQ], ptete, pn;
    float *pcm;
} Dec;

static void format_entree(AudioStreamBasicDescription *f, UInt32 canaux, UInt32 trames)
{
    memset(f, 0, sizeof *f);
    f->mSampleRate = 48000; f->mFormatID = kOpusFormat;
    f->mFramesPerPacket = trames; f->mChannelsPerFrame = canaux;
}

static void format_sortie(AudioStreamBasicDescription *f, UInt32 canaux, Boolean flottant)
{
    UInt32 o = flottant ? 4 : 2;
    memset(f, 0, sizeof *f);
    f->mSampleRate = 48000; f->mFormatID = kAudioFormatLinearPCM;
    f->mFormatFlags = (flottant ? kAudioFormatFlagIsFloat : kAudioFormatFlagIsSignedInteger) | kAudioFormatFlagsNativeEndian | kAudioFormatFlagIsPacked;
    f->mBytesPerPacket = f->mBytesPerFrame = o * canaux; f->mFramesPerPacket = 1;
    f->mChannelsPerFrame = canaux; f->mBitsPerChannel = o * 8;
}

static Boolean entree_ok(const AudioStreamBasicDescription *f)
{
    return f->mFormatID == kOpusFormat && f->mChannelsPerFrame >= 1 && f->mChannelsPerFrame <= 2 &&
           (f->mSampleRate == 0 || f->mSampleRate == 48000) && f->mFramesPerPacket <= 5760;
}

static Boolean sortie_ok(const AudioStreamBasicDescription *f)
{
    UInt32 o = f->mBitsPerChannel / 8;
    if (f->mFormatID != kAudioFormatLinearPCM || (f->mSampleRate != 0 && f->mSampleRate != 48000)) return false;
    if (f->mChannelsPerFrame < 1 || f->mChannelsPerFrame > 2) return false;
    if (f->mFormatFlags & kAudioFormatFlagIsNonInterleaved) return false;
    if ((f->mFormatFlags & kAudioFormatFlagIsBigEndian) != kAudioFormatFlagsNativeEndian) return false;
    if (f->mBytesPerFrame != o * f->mChannelsPerFrame) return false;
    return f->mFormatFlags & kAudioFormatFlagIsFloat ? f->mBitsPerChannel == 32
         : (f->mFormatFlags & kAudioFormatFlagIsSignedInteger) && f->mBitsPerChannel == 16;
}

static void vider(Dec *d)
{
    d->debut = d->rempli = d->ptete = d->pn = 0; d->fin = false;
    if (d->dec) opus_decoder_ctl(d->dec, OPUS_RESET_STATE);
}

/* QuickTime may wrap the cookie in an atom, so look for OpusHead inside it. */
static void lire_cookie(Dec *d)
{
    UInt32 i;
    d->gain = 0;
    for (i = 0; d->cookie && i + 19 <= d->cookie_taille; i++)
        if (!memcmp(d->cookie + i, "OpusHead", 8)) {
            d->gain = (SInt16)(d->cookie[i + 16] | d->cookie[i + 17] << 8);
            break;
        }
    if (d->dec) opus_decoder_ctl(d->dec, OPUS_SET_GAIN(d->gain));
}

static OSStatus poser_cookie(Dec *d, const void *p, UInt32 n)
{
    UInt8 *c = NULL;
    if (n) { if (!p) return paramErr; if (!(c = (UInt8 *)malloc(n))) return memFullErr; memcpy(c, p, n); }
    free(d->cookie); d->cookie = c; d->cookie_taille = n;
    lire_cookie(d);
    return noErr;
}

static OSStatus initialiser(Dec *d, const AudioStreamBasicDescription *in, const AudioStreamBasicDescription *out, const void *ck, UInt32 cn)
{
    int e; OSStatus r;
    if (d->pret) return kAudioCodecStateError;
    if (in)  { if (!entree_ok(in))  return kAudioCodecUnsupportedFormatError; d->in = *in; }
    if (out) { if (!sortie_ok(out)) return kAudioCodecUnsupportedFormatError; d->out = *out; }
    if (!d->in.mFramesPerPacket) d->in.mFramesPerPacket = 960;
    d->in.mSampleRate = d->out.mSampleRate = 48000;
    if (ck && cn && (r = poser_cookie(d, ck, cn))) return r;
    if (!d->buf && !(d->buf = (UInt8 *)malloc(TAMPON))) return memFullErr;
    if (!d->pcm && !(d->pcm = (float *)malloc(5760 * 2 * sizeof(float)))) return memFullErr;
    /* libopus downmixes or duplicates to the requested channel count itself */
    d->dec = opus_decoder_create(48000, (int)d->out.mChannelsPerFrame, &e);
    if (!d->dec) return memFullErr;
    lire_cookie(d); vider(d); d->pret = true;
    return noErr;
}

static OSStatus arreter(Dec *d)
{
    if (d->dec) opus_decoder_destroy(d->dec);
    d->dec = NULL; d->pret = false; vider(d);
    return noErr;
}

static OSStatus ajouter(Dec *d, const void *src, UInt32 *io, UInt32 *np, const AudioStreamPacketDescription *pd)
{
    UInt32 i, n = np ? *np : 0, pris = 0;
    if (!d->pret) return kAudioCodecStateError;
    if (!io || !np) return paramErr;
    if (!*io || !n) { d->fin = true; *np = 0; return noErr; }
    if (!pd || !src) return paramErr;
    d->fin = false;
    if (d->debut) { memmove(d->buf, d->buf + d->debut, d->rempli - d->debut); d->rempli -= d->debut; d->debut = 0; }
    for (i = 0; i < n; i++) {
        UInt32 t = pd[i].mDataByteSize;
        if (pd[i].mStartOffset < 0 || pd[i].mStartOffset + t > *io) return paramErr;
        if (d->pn == MAXPAQ || t > TAMPON - d->rempli) break;
        memcpy(d->buf + d->rempli, (const UInt8 *)src + pd[i].mStartOffset, t);
        d->taille[(d->ptete + d->pn++) % MAXPAQ] = t;
        d->rempli += t; pris = (UInt32)(pd[i].mStartOffset + t);
    }
    *np = i; *io = pris;
    return i ? noErr : kAudioCodecNotEnoughBufferSpaceError;
}

static OSStatus produire(Dec *d, void *dst, UInt32 *io, UInt32 *np, UInt32 *etat)
{
    UInt32 trames = d->in.mFramesPerPacket, opf = d->out.mBytesPerFrame, oct = trames * opf, i, voulu;
    UInt8 *o = (UInt8 *)dst;
    if (!d->pret) return kAudioCodecStateError;
    if (!dst || !io || !np || !etat) return paramErr;
    voulu = *np;
    if (voulu > *io / oct) voulu = *io / oct;
    if (!voulu && *np) { *io = oct; *np = 0; *etat = kAudioCodecProduceOutputPacketFailure; return kAudioCodecNotEnoughBufferSpaceError; }
    for (i = 0; i < voulu && d->pn; i++, o += oct) {
        UInt32 t = d->taille[d->ptete]; UInt8 *p = d->buf + d->debut; int g;
        d->ptete = (d->ptete + 1) % MAXPAQ; d->pn--; d->debut += t;
        if (t > 255) t = oo_unsplit(p, t);
        if (d->out.mFormatFlags & kAudioFormatFlagIsFloat)
            g = t ? opus_decode_float(d->dec, p, (opus_int32)t, d->pcm, 5760, 0) : 0;
        else
            g = t ? opus_decode(d->dec, p, (opus_int32)t, (opus_int16 *)d->pcm, 5760, 0) : 0;
        if (g < 0) g = 0;
        if ((UInt32)g > trames) g = (int)trames;
        memcpy(o, d->pcm, g * opf);
        memset(o + g * opf, 0, oct - g * opf);  /* damaged or short packet: silence */
    }
    *np = i; *io = i * oct;
    *etat = d->pn ? kAudioCodecProduceOutputPacketSuccessHasMore
          : i == voulu && i ? kAudioCodecProduceOutputPacketSuccess
          : d->fin ? kAudioCodecProduceOutputPacketAtEOF : kAudioCodecProduceOutputPacketNeedsMoreInputData;
    return noErr;
}

/* --- properties --- */
static OSStatus rendre(void *dst, UInt32 *io, const void *src, UInt32 n)
{
    if (dst) { if (*io < n) return kAudioCodecBadPropertySizeError; memcpy(dst, src, n); }
    *io = n;
    return noErr;
}
static OSStatus rendre32(void *dst, UInt32 *io, UInt32 v) { return rendre(dst, io, &v, 4); }
static OSStatus rendre_nom(void *dst, UInt32 *io, CFStringRef s)
{
    if (dst) CFRetain(s);
    return rendre(dst, io, &s, sizeof s);
}

/* dst NULL: only return the size. */
static OSStatus lire_prop(Dec *d, UInt32 id, UInt32 *io, void *dst)
{
    AudioStreamBasicDescription f[4]; AudioValueRange r; UInt32 c[2];
    switch (id) {
    case kAudioCodecPropertySupportedInputFormats:
    case kAudioCodecPropertyInputFormatsForOutputFormat:
        format_entree(f, 0, 0);
        return rendre(dst, io, f, sizeof f[0]);
    case kAudioCodecPropertySupportedOutputFormats:
        format_sortie(f, 1, true); format_sortie(f + 1, 1, false); format_sortie(f + 2, 2, true); format_sortie(f + 3, 2, false);
        return rendre(dst, io, f, sizeof f);
    case kAudioCodecPropertyOutputFormatsForInputFormat: {
        UInt32 n = 2;
        if (dst && *io >= sizeof f[0] && ((AudioStreamBasicDescription *)dst)->mChannelsPerFrame == 1) n = 1;
        format_sortie(f, n, true); format_sortie(f + 1, n, false);
        return rendre(dst, io, f, 2 * sizeof f[0]); }
    case kAudioCodecPropertyFormatList: {
        AudioFormatListItem it;
        it.mASBD = d->in; it.mChannelLayoutTag = d->in.mChannelsPerFrame == 1 ? kAudioChannelLayoutTag_Mono : kAudioChannelLayoutTag_Stereo;
        return rendre(dst, io, &it, sizeof it); }
    case kAudioCodecPropertyCurrentInputFormat:  return rendre(dst, io, &d->in, sizeof d->in);
    case kAudioCodecPropertyCurrentOutputFormat: return rendre(dst, io, &d->out, sizeof d->out);
    case kAudioCodecPropertyAvailableInputSampleRates:
    case kAudioCodecPropertyAvailableOutputSampleRates:
    case kAudioCodecPropertyApplicableInputSampleRates:
    case kAudioCodecPropertyApplicableOutputSampleRates:
        r.mMinimum = r.mMaximum = 48000; return rendre(dst, io, &r, sizeof r);
    case kAudioCodecPropertyCurrentInputSampleRate:
    case kAudioCodecPropertyCurrentOutputSampleRate: { Float64 s = 48000; return rendre(dst, io, &s, sizeof s); }
    case kAudioCodecPropertyAvailableNumberChannels: c[0] = 1; c[1] = 2; return rendre(dst, io, c, sizeof c);
    case kAudioCodecPropertyAvailableInputChannelLayoutTags:
    case kAudioCodecPropertyAvailableOutputChannelLayoutTags:
        c[0] = kAudioChannelLayoutTag_Mono; c[1] = kAudioChannelLayoutTag_Stereo; return rendre(dst, io, c, sizeof c);
    case kAudioCodecPropertyCurrentInputChannelLayout:
    case kAudioCodecPropertyCurrentOutputChannelLayout: {
        AudioChannelLayout l; UInt32 n = id == kAudioCodecPropertyCurrentInputChannelLayout ? d->in.mChannelsPerFrame : d->out.mChannelsPerFrame;
        memset(&l, 0, sizeof l); l.mChannelLayoutTag = n == 1 ? kAudioChannelLayoutTag_Mono : kAudioChannelLayoutTag_Stereo;
        return rendre(dst, io, &l, offsetof(AudioChannelLayout, mChannelDescriptions)); }
    case kAudioCodecPropertyPacketFrameSize:        return rendre32(dst, io, d->in.mFramesPerPacket ? d->in.mFramesPerPacket : 960);
    case kAudioCodecPropertyMaximumPacketByteSize:  return rendre32(dst, io, MAXPAQOCT);
    case kAudioCodecPropertyInputBufferSize:        return rendre32(dst, io, TAMPON);
    case kAudioCodecPropertyUsedInputBufferSize:    return rendre32(dst, io, d->rempli - d->debut);
    case kAudioCodecPropertyIsInitialized:          return rendre32(dst, io, d->pret);
    case kAudioCodecPropertyMinimumNumberInputPackets:
    case kAudioCodecPropertyMinimumNumberOutputPackets: return rendre32(dst, io, 1);
    case kAudioCodecPropertyHasVariablePacketByteSizes: return rendre32(dst, io, 1);
    case kAudioCodecPropertyRequiresPacketDescription: return rendre32(dst, io, 1);
    case kAudioCodecPropertyDoesSampleRateConversion:
    case kAudioCodecPropertyPaddedZeros:            return rendre32(dst, io, 0);
    case kAudioCodecPropertyPrimeMethod:            return rendre32(dst, io, kAudioCodecPrimeMethod_None);
    case kAudioCodecPropertyPrimeInfo: { AudioCodecPrimeInfo p; p.leadingFrames = p.trailingFrames = 0; return rendre(dst, io, &p, sizeof p); }
    case kAudioCodecPropertyMagicCookie:            return rendre(dst, io, d->cookie, d->cookie_taille);
    case kAudioCodecPropertyNameCFString:           return rendre_nom(dst, io, CFSTR("Opus"));
    case kAudioCodecPropertyManufacturerCFString:   return rendre_nom(dst, io, CFSTR("opus-quicktime"));
    case kAudioCodecPropertyFormatCFString:         return rendre_nom(dst, io, CFSTR("Opus"));
    }
    return kAudioCodecUnknownPropertyError;
}

static OSStatus ecrire_prop(Dec *d, UInt32 id, UInt32 n, const void *p)
{
    const AudioStreamBasicDescription *f = (const AudioStreamBasicDescription *)p;
    switch (id) {
    case kAudioCodecPropertyCurrentInputFormat:
        if (d->pret) return kAudioCodecIllegalOperationError;
        if (n != sizeof *f) return kAudioCodecBadPropertySizeError;
        if (!entree_ok(f)) return kAudioCodecUnsupportedFormatError;
        d->in = *f; if (!d->in.mFramesPerPacket) d->in.mFramesPerPacket = 960;
        d->in.mSampleRate = 48000;
        return noErr;
    case kAudioCodecPropertyCurrentOutputFormat:
        if (d->pret) return kAudioCodecIllegalOperationError;
        if (n != sizeof *f) return kAudioCodecBadPropertySizeError;
        if (!sortie_ok(f)) return kAudioCodecUnsupportedFormatError;
        d->out = *f; d->out.mSampleRate = 48000;
        return noErr;
    case kAudioCodecPropertyMagicCookie: return poser_cookie(d, p, n);
    case kAudioCodecPropertyPrimeMethod:
    case kAudioCodecPropertyCurrentInputChannelLayout:
    case kAudioCodecPropertyCurrentOutputChannelLayout: return noErr;
    }
    return kAudioCodecUnknownPropertyError;
}

static ComponentResult ouvrir(ComponentInstance ci)
{
    Dec *d = (Dec *)calloc(1, sizeof *d);
    if (!d) return memFullErr;
    d->moi = ci; format_entree(&d->in, 2, 960); format_sortie(&d->out, 2, true);
    SetComponentInstanceStorage(ci, (Handle)d);
    return noErr;
}

__attribute__((visibility("default")))
ComponentResult OpusDecodeurEntree(ComponentParameters *params, Handle stockage)
{
    Dec *d = (Dec *)stockage;
    switch (params->what) {
    case kComponentOpenSelect:    return ouvrir(PARAM(ComponentInstance, 1, 1));
    case kComponentCloseSelect:   if (d) { arreter(d); free(d->cookie); free(d->buf); free(d->pcm); free(d); } return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect: {
        SInt16 s = (SInt16)PARAM(long, 1, 1);
        return (s >= kAudioCodecGetPropertyInfoSelect && s <= kAudioCodecResetSelect) || (s >= kComponentCanDoSelect && s <= kComponentOpenSelect); }
    }
    if (!d) return paramErr;
    switch (params->what) {
    case kAudioCodecGetPropertyInfoSelect: {
        UInt32 id = PARAM(UInt32, 1, 3), t = 0, *pt = PARAM(UInt32 *, 2, 3); Boolean *w = PARAM(Boolean *, 3, 3);
        OSStatus r = lire_prop(d, id, &t, NULL);
        if (r) return r;
        if (pt) *pt = t;
        if (w) *w = id == kAudioCodecPropertyCurrentInputFormat || id == kAudioCodecPropertyCurrentOutputFormat || id == kAudioCodecPropertyMagicCookie;
        return noErr; }
    case kAudioCodecGetPropertySelect: {
        UInt32 *io = PARAM(UInt32 *, 2, 3); void *p = PARAM(void *, 3, 3);
        return io && p ? lire_prop(d, PARAM(UInt32, 1, 3), io, p) : paramErr; }
    case kAudioCodecSetPropertySelect:
        return ecrire_prop(d, PARAM(UInt32, 1, 3), PARAM(UInt32, 2, 3), PARAM(const void *, 3, 3));
    case kAudioCodecInitializeSelect:
        return initialiser(d, PARAM(const AudioStreamBasicDescription *, 1, 4), PARAM(const AudioStreamBasicDescription *, 2, 4),
                           PARAM(const void *, 3, 4), PARAM(UInt32, 4, 4));
    case kAudioCodecUninitializeSelect: return arreter(d);
    case kAudioCodecAppendInputDataSelect:
        return ajouter(d, PARAM(const void *, 1, 4), PARAM(UInt32 *, 2, 4), PARAM(UInt32 *, 3, 4), PARAM(const AudioStreamPacketDescription *, 4, 4));
    case kAudioCodecProduceOutputDataSelect:
        return produire(d, PARAM(void *, 1, 5), PARAM(UInt32 *, 2, 5), PARAM(UInt32 *, 3, 5), PARAM(UInt32 *, 5, 5));
    case kAudioCodecResetSelect: vider(d); return noErr;
    }
    return badComponentSelector;
}
