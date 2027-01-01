# Compiles the decoders from source: codecs.sh OUTPUT_DIR "COMPILER AND FLAGS" [extra defines]
# Direct compilation (no configure) so that the same list serves every architecture.
set -e
R="$(cd "$(dirname "$0")" && pwd)/third_party"; O="$1"; CC="$2"; X="$3"; mkdir -p "$O"
OP=$R/opus-1.3.1; OF=$R/opusfile-0.12; OG=$R/libogg-1.3.5; VB=$R/libvorbis-1.3.7; FL=$R/flac-1.3.4
INC="-DNDEBUG -I$OP/include -I$OF/include -I$OG/include -I$VB/include -I$FL/include"
# normally written by libogg's configure script
[ -f $OG/include/ogg/config_types.h ] || cat > $OG/include/ogg/config_types.h <<'E'
#include <stdint.h>
typedef int16_t ogg_int16_t;typedef uint16_t ogg_uint16_t;typedef int32_t ogg_int32_t;typedef uint32_t ogg_uint32_t;typedef int64_t ogg_int64_t;typedef uint64_t ogg_uint64_t;
E
list() { sed -e :a -e '/\\$/N; s/\\\n//; ta' "$OP/$1" | sed -n "s/^$2 *= *//p"; }
comp() { # name flags files...
    n=$1; f=$2; shift 2
    for s in "$@"; do echo "$CC $INC $X $f -c '$s' -o '$O/$n-$(basename "$s" .c).o'"; done
}
{
comp opus "-DOPUS_BUILD -DVAR_ARRAYS -DFLOAT_APPROX -DPACKAGE_VERSION='\"1.3.1\"' -I$OP/celt -I$OP/silk -I$OP/silk/float" \
    $(for f in $(list celt_sources.mk CELT_SOURCES) $(list silk_sources.mk SILK_SOURCES) $(list silk_sources.mk SILK_SOURCES_FLOAT) $(list opus_sources.mk OPUS_SOURCES) $(list opus_sources.mk OPUS_SOURCES_FLOAT); do echo "$OP/$f"; done)
comp opusfile "-I$OP/include" $OF/src/info.c $OF/src/internal.c $OF/src/opusfile.c $OF/src/stream.c
comp ogg "" $OG/src/framing.c $OG/src/bitwise.c
comp vorbis "-I$VB/lib" $(for f in analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0 sharedbook smallft synthesis vorbisfile window; do echo $VB/lib/$f.c; done)
comp flac "-DFLAC__NO_DLL -DFLAC__NO_ASM -DFLAC__HAS_OGG=1 -DHAVE_STDINT_H -DHAVE_FSEEKO -DHAVE_LROUND -DPACKAGE_VERSION='\"1.3.4\"' -I$FL/src/libFLAC/include" \
    $(for f in bitmath bitreader cpu crc fixed format lpc md5 memory ogg_decoder_aspect ogg_mapping stream_decoder; do echo $FL/src/libFLAC/$f.c; done)
comp source "-Wall" "$(dirname "$R")/src/source.c"
} > "$O/commands"
tr '\n' '\0' < "$O/commands" | xargs -0 -n 1 -P 6 sh -c
echo "$(ls "$O"/*.o | wc -l) objects"
