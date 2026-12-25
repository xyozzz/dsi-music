#!/usr/bin/env python3
"""Downloads SoundCloud songs as MP3s ready for DSi Music, with the title, artist and cover inside.

  soundcloud.py LINK [LINK...] -o /path/to/sdcard/music

Links can be songs or playlists. Songs already in the folder are skipped unless you add --replace.
Only download music you're allowed to. Tested on CachyOS only. Needs yt-dlp and ffmpeg."""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from urllib.parse import urlparse


def shrink_cover(song, tmp):
    """SoundCloud covers can be 2000x2000 or more, which is too big for the player."""
    r = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-i", song, "-map", "0:a", "-map", "0:v",
                        "-c:a", "copy", "-c:v", "mjpeg", "-pix_fmt", "yuvj420p", "-q:v", "3",
                        "-vf", "scale=300:300:force_original_aspect_ratio=increase,crop=300:300",
                        "-disposition:v", "attached_pic", "-metadata:s:v", "comment=Cover (front)",
                        "-id3v2_version", "3", tmp], capture_output=True)
    if r.returncode == 0:
        shutil.copyfile(tmp, song)
    else:
        print(f"No cover: {song.name}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("links", nargs="+", metavar="LINK")
    p.add_argument("-o", "--output", type=Path, required=True, help="the music folder")
    p.add_argument("-b", "--bitrate", type=int, default=160, choices=[96, 128, 160, 192, 256, 320], help="kbps (160)")
    p.add_argument("--replace", action="store_true", help="download again over songs with the same name")
    a = p.parse_args()
    for tool in ("yt-dlp", "ffmpeg"):
        if not shutil.which(tool):
            sys.exit(f"{tool} isn't installed.")
    for link in a.links:
        host = urlparse(link).hostname or ""
        if host != "soundcloud.com" and not host.endswith(".soundcloud.com"):
            sys.exit(f"Not a SoundCloud link: {link}")
    a.output.mkdir(parents=True, exist_ok=True)
    before = {f: f.stat().st_mtime_ns for f in a.output.glob("*.mp3")}
    with tempfile.TemporaryDirectory() as tmp:
        code = subprocess.run([
            "yt-dlp", "--ignore-config", "--no-warnings", "--ignore-errors", "--quiet", "--progress",
            "-f", "ba[format_id!*=preview]",           # never the 30-second previews
            "-x", "--audio-format", "mp3", "--audio-quality", f"{a.bitrate}K",
            "--ppa", "ExtractAudio:-ar 44100 -ac 2",
            "--embed-metadata", "--embed-thumbnail", "--convert-thumbnails", "jpg",
            "--windows-filenames", "--trim-filenames", "120", "--no-mtime",
            "--force-overwrites" if a.replace else "--no-overwrites",
            "-P", f"home:{a.output.resolve()}", "-P", f"temp:{tmp}", "-o", "%(title)s.%(ext)s",
            "--", *a.links]).returncode
        new = sorted(f for f in a.output.glob("*.mp3") if before.get(f) != f.stat().st_mtime_ns)
        for f in new:
            shrink_cover(f, Path(tmp) / "small.mp3")
    for f in new:
        print(f"Added: {f.name} ({f.stat().st_size / 1e6:.1f} MB)")
    print(f"{len(new)} new songs." if len(new) != 1 else "1 new song.")
    if code:
        print("Some songs couldn't be downloaded; see the errors above.")
    sys.exit(code)


main()
