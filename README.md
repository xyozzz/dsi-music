# DSi Music

A simple music player for a modded Nintendo DSi. Put songs in a folder on the SD card, and it plays them one after another.

![DSi Music playing a song on a Nintendo DSi](docs/dsi-music.jpg)

**[Download the latest version](https://github.com/xyozzz/dsi-music/releases/latest)**

It needs a DSi that runs homebrew in DSi mode, for example with Unlaunch and TWiLight Menu++. It doesn't run on a DS or DS Lite.

## Setup

1. Copy `sdcard/dsi-music.nds` to your SD card.
2. Make a folder called `music` at the top of the SD card (not inside another folder), and put your songs in it.
3. Open `dsi-music.nds` from TWiLight Menu++.

## Files it can use

| | Use this | Notes |
|---|---|---|
| Songs | MP3, 128 to 192 kbps, 44.1 kHz | Up to 320 kbps and variable bitrates also work, but use more battery and space |
| | WAV, 16-bit, up to 48 kHz | About 10 MB per minute, and no covers |
| Covers | JPEG inside the MP3, 300x300 | PNG works too. Up to 1500x1500, but big ones take longer to appear |
| Background | `background.png` in the `music` folder, 256x192 | JPG and BMP work too. Other sizes are cropped to fit |

Title, artist, album, year, genre and track come from the song's tags. Without a title tag, the file name is shown. Latin, Greek and Cyrillic letters are supported; other scripts, such as Japanese, show as boxes.

FLAC, M4A, OGG and others don't play. Convert them first, as below.

## Controls

The buttons along the bottom of the touch screen are: song list, shuffle, previous, play or pause, next, and repeat (off, all, one). In the list, tap a song to play it, or drag to scroll.

| Button | Does |
|---|---|
| A | Play or pause; in the list, play the highlighted song |
| L / R | Previous / next song |
| D-pad left / right | Skip 5 seconds; in the list, move a page |
| D-pad up / down | Move through the list |
| X | Open or close the list |
| Y | Shuffle |
| SELECT | Repeat |
| START (hold) or the power button | Exit |

Close the lid and the music carries on, with L and R still working. If it's paused, the DSi sleeps instead.

## Converting music on a PC

`tools/convert.py` turns most kinds of music into small MP3s with small covers. It has only been tested on CachyOS, and needs `ffmpeg`.

```
python3 tools/convert.py ~/Music/album -o /path/to/sdcard/music
python3 tools/convert.py --background photo.jpg -o /path/to/sdcard/music
```

`--bitrate 128` makes smaller files; the default is 160.

## Songs from SoundCloud

`tools/soundcloud.py` downloads songs or playlists as MP3s, with the title, artist and cover inside. It has only been tested on CachyOS, and needs `yt-dlp` and `ffmpeg`. Only download music you're allowed to.

```
python3 tools/soundcloud.py https://soundcloud.com/artist/song -o /path/to/sdcard/music
```

Songs already in the folder are skipped; add `--replace` to download them again.

## Building

`./build.sh` builds the app; it needs Docker. `tests/run.sh` checks everything that doesn't need a DSi.

## Licence and credits

This project's own code is under the MIT licence (`LICENSE`). These parts keep their own:

- [BlocksDS](https://blocksds.skylyrac.net), the toolkit it's built with
- Helix MP3 decoder by RealNetworks, under the RPSL (`source/helix/RPSL.txt`). Files changed for this project say so at the top.
- [stb_image](https://github.com/nothings/stb) by Sean Barrett, public domain or MIT
- Noto Sans, under the SIL Open Font License (`licenses/NotoSans-OFL.txt`)
