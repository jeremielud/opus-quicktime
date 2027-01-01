# Opus, Vorbis and FLAC for QuickTime and iTunes

Play **Opus**, **Ogg Vorbis** and **FLAC** files in iTunes and QuickTime on old Macs, without converting them. For **Mac OS X 10.2 to 10.6**, PowerPC and Intel.

![iTunes 10.6.3 playing an Opus album](docs/itunes.png)

## Install

1. Download **Xiph-QuickTime-0.2.dmg** from the [latest release](../../releases/latest).
2. Open it and run **Install Opus Vorbis FLAC**.
3. **Restart the Mac.** Until then, QuickTime may not see the new formats.

This replaces version 0.1 if you have it. Old versions of Safari may not be able to open GitHub: download the file on a newer computer and copy it over.

## Add your music to iTunes

Drop your files or folders on **Add to iTunes**, in Applications. You can also open the app and choose a folder. It accepts `.opus`, `.ogg`, `.oga`, `.flac` and `.fla` files.

Why not drop them straight on iTunes? iTunes only recognizes the `.ogg` extension. The app gives each file the Mac file type `OggS`, which iTunes also accepts. File names and contents are not changed.

**With iTunes 3**, which accepts neither, the app writes a small link movie for each file in `Music/iTunes 3 Links` and adds that instead. Keep the original files: the links only point to them.

## What works

- Playback and seeking
- Title, artist, album and genre. Newer versions of iTunes also show the year, track and disc numbers, and artwork
- FLAC up to 24 bits; Opus, Vorbis and FLAC in Ogg
- Files with more than two channels are mixed down to stereo

Tested versions:

| Mac OS X | QuickTime | iTunes |
|---|---|---|
| 10.2 | 6.0 | 3.0 |
| 10.3 | 6.4 | 4.1 |
| 10.4 | not tested yet | not tested yet |
| 10.5 | 7.2 | 7.4 |
| 10.6 | 7.6 | 11.4 |

Version 0.1, for Opus only, was also tested with iTunes 9.2.1 and 10.6.3. Mac OS X 10.2, 10.3 and 10.5 were tested in a PowerPC emulator, and 10.6 in a virtual machine. Reports from real Macs are welcome.

## Limitations

- iTunes 3 and 4 do not show the year or the track number
- With QuickTime 6, files above 65 kHz play at a reduced sample rate
- Tags edited in iTunes stay in the iTunes library; they are not written to the file
- These files cannot be synced to an iPod or iPhone through iTunes

## Uninstall

Open **Uninstall** in the disk image. Your music and your iTunes library are not touched.

## Build

On Mac OS X 10.6, with gcc 4.0 and the 10.4u SDK from the Xcode 3.2 packages (`PPC_TOOLS` gives their location, `~/ppc` by default). Unpack these into `third_party/`: [opus 1.3.1](https://downloads.xiph.org/releases/opus/opus-1.3.1.tar.gz), [opusfile 0.12](https://downloads.xiph.org/releases/opus/opusfile-0.12.tar.gz), [libogg 1.3.5](https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz), [libvorbis 1.3.7](https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz) and [flac 1.3.4](https://downloads.xiph.org/releases/flac/flac-1.3.4.tar.xz). Then run:

    bash build.sh

## How it works

- `src/importer.c`: QuickTime movie importer. It builds a movie with one uncompressed sound track, and adds the tags.
- `src/reader.c`: QuickTime data handler. When QuickTime reads that sound track, it decodes the original file on the fly.
- `src/source.c`: decoding, with the same interface for every format.
- `app/`: the "Add to iTunes" application.

QuickTime only ever sees uncompressed sound, so the same code works from QuickTime 6.0 to 7.6.

## License

BSD 2-Clause, see [LICENSE](LICENSE). Includes libopus, opusfile, libogg, libvorbis and libFLAC (Xiph.Org, BSD). This is an independent project, not affiliated with Apple. iTunes and QuickTime are trademarks of Apple Inc.
