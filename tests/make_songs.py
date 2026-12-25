#!/usr/bin/env python3
"""Makes test songs and pictures in tests/nitrofs/music. Needs ffmpeg, Pillow and mutagen."""
import io
import subprocess
from pathlib import Path
from mutagen.id3 import APIC, ID3, TALB, TCON, TDRC, TIT2, TPE1, TRCK, TYER
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent / "nitrofs/music"


def cover(fmt, size=500, **kw):
    im = Image.linear_gradient("L").resize((size, size))
    im = Image.merge("RGB", (im, im.rotate(90), im.rotate(180)))
    ImageDraw.Draw(im).ellipse((size // 4, size // 4, size * 3 // 4, size * 3 // 4), fill=(240, 180, 40))
    b = io.BytesIO()
    im.save(b, fmt, **kw)
    return b.getvalue()


def song(name, *codec, rate=44100, ch=2, secs=20, hz=440):
    # The pitch slides upwards, so a wrong position is easy to detect
    src = f"aevalsrc='0.4*sin(2*PI*({hz}*t+10*t*t))|0.4*sin(2*PI*({hz * 1.5}*t+10*t*t))':s={rate}:d={secs}"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", src, "-ac", str(ch), *codec,
                    "-map_metadata", "-1", "-fflags", "+bitexact", str(OUT / name)], check=True)
    return OUT / name


def tag(path, *frames, v=3, enc=1, art=None, mime="image/jpeg"):
    t = ID3()
    for cls, text in frames:
        t.add(cls(encoding=enc, text=text))
    if art:
        t.add(APIC(encoding=enc, mime=mime, type=3, desc="Cover", data=art))
    t.save(path, v2_version=v, v1=0)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    mp3 = ["-c:a", "libmp3lame"]
    tag(song("01 First Light.mp3", *mp3, "-b:a", "192k"), (TIT2, "First Light"), (TPE1, "Test Artist"),
        (TALB, "Sine Waves"), (TYER, "2026"), (TCON, "Electronic"), (TRCK, "1/8"), art=cover("JPEG"))
    tag(song("02 Long VBR.mp3", *mp3, "-q:a", "4", secs=60, hz=300),
        (TIT2, "A Really Long Song Title That Has To Scroll Along"), (TPE1, "An Artist With A Rather Long Name Too"),
        (TALB, "Sine Waves"), (TDRC, "2025-03-01"), (TCON, "17"), v=4, enc=3,
        art=cover("JPEG", 900, progressive=True))
    tag(song("03 Кириллица.mp3", *mp3, "-b:a", "128k", hz=500), (TIT2, "Привет, мир"), (TPE1, "Исполнитель"),
        art=cover("PNG"), mime="image/png")
    song("04 No Tags 320.mp3", *mp3, "-b:a", "320k", "-write_xing", "0", rate=48000)
    song("05 Mono 22k.mp3", *mp3, "-b:a", "64k", rate=22050, ch=1)
    song("06 Plain.wav", "-c:a", "pcm_s16le", secs=8)
    (OUT / "07 Broken.mp3").write_bytes(bytes(range(256)) * 200)
    (OUT / "08 Empty.mp3").write_bytes(b"")
    # Some downloaders write the length in a first frame of just 156 bytes, at a lower bitrate
    d = song("09 Small header.mp3", *mp3, "-b:a", "192k", hz=600).read_bytes()
    at = d.index(b"Info") if b"Info" in d[:2000] else d.index(b"Xing")
    start, small = at - 36, b"\xff\xfb\x30\x40" + bytes(32) + b"Xing" + d[at + 4:at + 120]
    (OUT / "09 Small header.mp3").write_bytes(small.ljust(156, b"\0") + d[start + 626 + (d[start + 2] >> 1 & 1):])
    (OUT / "notes.txt").write_text("not a song")
    (OUT / "background.png").write_bytes(cover("PNG", 256))


main()
