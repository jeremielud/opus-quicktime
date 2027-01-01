#define thng_RezTemplateVersion 1
#include <Carbon/Carbon.r>
#include <QuickTime/QuickTime.r>

#define COMMON (canMovieImportFiles | canMovieImportInPlace | canMovieImportValidateFile | canMovieImportDataReferences | canMovieImportValidateDataReferences | hasMovieImportMIMEList | cmpThreadSafe)
#define BY_EXTENSION (COMMON | movieImportSubTypeIsFileExtension)

/* iTunes only accepts Ogg if it finds an 'eat '/'OggS' importer: it then adds the .ogg extension
   and the 'OggS' file type to its table. */
resource 'thng' (128) { 'eat ', 'OggS', 'soun', COMMON, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { COMMON, 'dlle', 128, platformPowerPCNativeEntryPoint; COMMON, 'dlle', 128, platformIA32NativeEntryPoint } };
resource 'thng' (129) { 'eat ', 'OGG ', 'soun', BY_EXTENSION, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { BY_EXTENSION, 'dlle', 128, platformPowerPCNativeEntryPoint; BY_EXTENSION, 'dlle', 128, platformIA32NativeEntryPoint } };
resource 'thng' (130) { 'eat ', 'OGA ', 'soun', BY_EXTENSION, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { BY_EXTENSION, 'dlle', 128, platformPowerPCNativeEntryPoint; BY_EXTENSION, 'dlle', 128, platformIA32NativeEntryPoint } };
resource 'thng' (131) { 'eat ', 'OPUS', 'soun', BY_EXTENSION, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { BY_EXTENSION, 'dlle', 128, platformPowerPCNativeEntryPoint; BY_EXTENSION, 'dlle', 128, platformIA32NativeEntryPoint } };
resource 'thng' (132) { 'eat ', 'FLAC', 'soun', BY_EXTENSION, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { BY_EXTENSION, 'dlle', 128, platformPowerPCNativeEntryPoint; BY_EXTENSION, 'dlle', 128, platformIA32NativeEntryPoint } };
resource 'dlle' (128) { "XiphImporterEntry" };
resource 'STR ' (128) { "Opus, Vorbis, FLAC" };
resource 'STR ' (129) { "Opens Opus, Vorbis and FLAC files" };

resource 'thng' (140) { 'dhlr', 'XiPc', 'OpQT', cmpThreadSafe, 0, 0, 0, 'STR ', 140, 'STR ', 141, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { cmpThreadSafe, 'dlle', 140, platformPowerPCNativeEntryPoint; cmpThreadSafe, 'dlle', 140, platformIA32NativeEntryPoint } };
resource 'dlle' (140) { "XiphReaderEntry" };
resource 'STR ' (140) { "Xiph audio reader" };
resource 'STR ' (141) { "Decodes Opus, Vorbis and FLAC audio" };
