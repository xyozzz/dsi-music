#!/usr/bin/env python3
"""Shrinks music for DSi Music. Tested on CachyOS only. Needs ffmpeg.

  convert.py ~/Music/album -o /path/to/sdcard/music
  convert.py --background photo.jpg -o /path/to/sdcard/music

Folders are searched for songs, which all land together in the output folder.
Titles and artists are kept, and covers are shrunk so that they load quickly."""
import argparse
import subprocess
import sys
from pathlib import Path

TYPES = {".mp3", ".wav", ".flac", ".m4a", ".aac", ".ogg", ".opus", ".wma", ".aiff", ".aif"}


def ffmpeg(*args):
    r = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", *map(str, args)], capture_output=True, text=True)
    return None if r.returncode == 0 else r.stderr.strip().splitlines()[-1:] or ["ffmpeg failed"]


def fill(w, h):
    return f"scale={w}:{h}:force_original_aspect_ratio=increase,crop={w}:{h}"


def convert(src, dst, kbps):
    tmp = dst.with_name(dst.name + ".part")
    common = ["-map_metadata", "0", "-map_metadata:s:a", "0:s:a", "-c:a", "libmp3lame", "-b:a", f"{kbps}k",
              "-ar", "44100", "-ac", "2", "-id3v2_version", "3", "-f", "mp3", tmp]
    art = ["-map", "0:a:0", "-map", "0:v:0", "-c:v", "mjpeg", "-pix_fmt", "yuvj420p", "-q:v", "3",
           "-vf", fill(300, 300), "-disposition:v", "attached_pic", "-metadata:s:v", "comment=Cover (front)"]
    err = ffmpeg("-i", src, *art, *common)
    if err:   # no cover, or one that ffmpeg can't read
        err = ffmpeg("-i", src, "-map", "0:a:0", *common)
    if err:
        tmp.unlink(missing_ok=True)
        return err[0]
    tmp.replace(dst)
    return None


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("input", nargs="*", type=Path, help="songs or folders")
    p.add_argument("-o", "--output", type=Path, required=True, help="where the converted songs go")
    p.add_argument("-b", "--bitrate", type=int, default=160, choices=[96, 128, 160, 192, 256, 320], help="kbps (160)")
    p.add_argument("--background", type=Path, help="picture for the bottom screen")
    a = p.parse_args()
    if not a.input and not a.background:
        p.error("give some songs, a folder, or --background")
    a.output.mkdir(parents=True, exist_ok=True)
    out, failed = a.output.resolve(), 0

    if a.background:
        err = ffmpeg("-i", a.background, "-vf", fill(256, 192), "-frames:v", "1", "-pix_fmt", "rgb24", out / "background.png")
        print(f"Background: {err[0] if err else 'done'}")
        failed += bool(err)

    songs = []
    for i in a.input:
        if not i.exists():
            sys.exit(f"Not found: {i}")
        songs += sorted(f for f in i.rglob("*") if f.is_file()) if i.is_dir() else [i]
    songs = [s for s in songs if s.suffix.lower() in TYPES and not s.name.startswith(".")]
    used = set()
    for n, s in enumerate(songs, 1):
        if s.resolve().parent == out:
            print(f"Skipped, already in the output folder: {s.name}")
            continue
        name, k = s.stem, 2
        while name.lower() in used:
            name, k = f"{s.stem} ({k})", k + 1
        used.add(name.lower())
        dst = out / f"{name}.mp3"
        if dst.exists() and dst.stat().st_mtime >= s.stat().st_mtime:
            print(f"[{n}/{len(songs)}] {name}: already done")
            continue
        err = convert(s, dst, a.bitrate)
        failed += bool(err)
        print(f"[{n}/{len(songs)}] {name}: " + (err or f"{s.stat().st_size / 1e6:.1f} MB to {dst.stat().st_size / 1e6:.1f} MB"))
    sys.exit(failed > 0)


main()
