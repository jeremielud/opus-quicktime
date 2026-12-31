#define thng_RezTemplateVersion 1
#include <Carbon/Carbon.r>
#include <QuickTime/QuickTime.r>

#define DRAPEAUX_COMMUNS (canMovieImportFiles | canMovieImportInPlace | canMovieImportValidateFile | canMovieImportDataReferences | canMovieImportValidateDataReferences | hasMovieImportMIMEList | cmpThreadSafe)
#define DRAPEAUX_IMPORT (DRAPEAUX_COMMUNS | movieImportSubTypeIsFileExtension)

resource 'thng' (128, "Opus importer") {
    'eat ', 'OPUS', 'soun', DRAPEAUX_IMPORT, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { DRAPEAUX_IMPORT, 'dlle', 128, platformIA32NativeEntryPoint };
};

/* iTunes only accepts Ogg if it finds an 'eat '/'OggS' importer: it then adds the .ogg extension
   and the 'OggS' file type to its table. Same code, declared under both names. */
resource 'thng' (132, "Opus importer OggS") {
    'eat ', 'OggS', 'soun', DRAPEAUX_COMMUNS, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { DRAPEAUX_COMMUNS, 'dlle', 128, platformIA32NativeEntryPoint };
};
resource 'thng' (133, "Opus importer ogg") {
    'eat ', 'OGG ', 'soun', DRAPEAUX_IMPORT, 0, 0, 0, 'STR ', 128, 'STR ', 129, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { DRAPEAUX_IMPORT, 'dlle', 128, platformIA32NativeEntryPoint };
};
resource 'dlle' (128) { "OpusImportateurEntree" };
resource 'STR ' (128) { "Opus" };
resource 'STR ' (129) { "Plays Ogg Opus files" };

resource 'thng' (130, "Opus decoder") {
    'adec', 'Opus', 'OpQT', cmpThreadSafe, 0, 0, 0, 'STR ', 130, 'STR ', 131, 0, 0, 0x00010000, componentHasMultiplePlatforms, 0,
    { cmpThreadSafe, 'dlle', 130, platformIA32NativeEntryPoint; cmpThreadSafe, 'dlle', 130, platformX86_64NativeEntryPoint };
};
resource 'dlle' (130) { "OpusDecodeurEntree" };
resource 'STR ' (130) { "Opus" };
resource 'STR ' (131) { "Opus decoder (libopus)" };
