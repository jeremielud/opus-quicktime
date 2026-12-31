# Opus for QuickTime and iTunes

Play **Opus** files (`.opus`) in iTunes and QuickTime on **Mac OS X 10.6 Snow Leopard**, without converting them.

![iTunes 10.6.3 playing an Opus album](docs/itunes.png)

## Install

1. Download **Opus-QuickTime-0.1.dmg** from the [latest release](../../releases/latest).
2. Open it and run **Install Opus**.
3. If iTunes was running, **quit it and open it again**.

Safari on 10.6 may no longer be able to open GitHub. If so, download the file on a newer computer and copy it over.

## Add your music to iTunes

Drop your files or folders on **Add to iTunes**, in Applications. You can also open the app and choose a folder.

Why not drop them straight on iTunes? iTunes does not know the `.opus` extension. The app gives each file the Mac file type `OggS`, which iTunes does accept. File names and contents are not changed. Once a file has been marked, you can also drop it on iTunes directly.

## What works

- Playback, seeking, and moving on to the next track
- Title, artist, album, album artist, year, genre, composer, track and disc numbers, artwork
- The original file is played as is: the component does not convert it

| Version | Tested |
|---|---|
| iTunes 11.4 | yes |
| iTunes 10.6.3 | yes |
| iTunes 9.2.1 | yes |
| QuickTime 7 engine | yes |

All tests were run on Mac OS X 10.6.8 in a virtual machine. Reports from real Macs are welcome.

## Limitations

- Intel Macs running Mac OS X 10.6 only
- Mono and stereo files with a constant packet duration, which is what common encoders produce
- Tags edited in iTunes stay in the iTunes library; they are not written to the file
- Opus files cannot be synced to an iPod or iPhone through iTunes

## Uninstall

Open **Uninstall** in the disk image.

## Build

On Mac OS X 10.6 with Xcode, unpack [opus-1.3.1](https://downloads.xiph.org/releases/opus/opus-1.3.1.tar.gz) into `third_party/opus-1.3.1`, then run:

    bash build.sh

## How it works

- `src/importer.c`: QuickTime movie importer. It builds a movie whose samples point into the original file.
- `src/decoder.c`: AudioToolbox decoder component, based on libopus (32 and 64 bits).
- `src/oggopus.c`: Ogg/Opus parser.
- `app/`: the "Add to iTunes" application.

iTunes only enables Ogg support when it finds a QuickTime importer with the subtype `OggS`, so the importer is registered under that name too.

## License

BSD 2-Clause, see [LICENSE](LICENSE). Includes libopus (Xiph.Org, BSD). This is an independent project, not affiliated with Apple. iTunes and QuickTime are trademarks of Apple Inc.
