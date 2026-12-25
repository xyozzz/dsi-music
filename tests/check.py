#!/usr/bin/env python3
"""Checks one of: basics, decode, seek, fuzz N. Run through tests/run.sh."""
import array
import random
import subprocess
import sys
import tempfile
from pathlib import Path

EXE, PART, SONGS = sys.argv[1], sys.argv[2], Path(__file__).resolve().parent / "nitrofs/music"
tmp = Path(tempfile.mkdtemp())
fails = 0


def run(*a):
    r = subprocess.run([EXE, *map(str, a)], capture_output=True, timeout=60)
    if r.returncode:
        raise RuntimeError(f"{a}: exit {r.returncode}\n{r.stderr.decode()[-1500:]}")
    return r.stdout.decode()


def check(name, ok, note=""):
    global fails
    fails += not ok
    print("ok  " if ok else "FAIL", name, note)


def left(path):
    a = array.array("h", path.read_bytes())
    return a[::2]


def pitch(x, rate):
    n = sum(1 for a, b in zip(x, x[1:]) if a < 0 <= b)
    return n * rate / len(x)


songs = {p.name[:2]: p for p in sorted(SONGS.iterdir()) if p.suffix in (".mp3", ".wav")}

if PART == "basics":
    run("queue")
    check("queue", True)
    want = {
        "01": "1|MP3|44100|2|192|20|First Light|Test Artist|Sine Waves|2026|Electronic|1/8|1",
        "02": "1|MP3|44100|2|*|60|A Really Long Song Title That Has To Scroll Along|An Artist With A Rather Long Name Too|Sine Waves|2025|Rock||1",
        "03": "1|MP3|44100|2|128|20|Привет, мир|Исполнитель|||||1",
        "04": "1|MP3|48000|2|320|20|04 No Tags 320||||||0",
        "05": "1|MP3|22050|1|64|20|05 Mono 22k||||||0",
        "06": "1|WAV|44100|2|1411|8|06 Plain||||||0",
        "07": "0||0|0|0|0|07 Broken||||||0",
        "08": "0||0|0|0|0|08 Empty||||||0",
        "09": "1|MP3|44100|2|192|20|09 Small header||||||0",
    }
    for k, w in want.items():
        g, w = run("info", songs[k]).strip().split("|"), w.split("|")
        near = abs(int(g[5]) / 1000 - int(w[5])) < 0.2
        kb = w[4] == "*" or abs(int(g[4]) - int(w[4])) <= 2
        check(f"info {k}", near and kb and g[:4] + g[6:] == w[:4] + w[6:], "|".join(g))

if PART == "decode":
    for k in ("01", "02", "03", "04", "05", "06"):
        out, ref = tmp / "a.pcm", tmp / "b.pcm"
        run("pcm", songs[k], out)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-flags2", "+skip_manual", "-i", songs[k],
                        "-f", "s16le", ref], check=True)
        rate, ch = map(int, run("info", songs[k]).split("|")[2:4])
        a, b = left(out), array.array("h", ref.read_bytes())[::ch]
        best = 1e9
        for lag in range(-2400, 2401):   # decoders may differ in how much they trim at the front
            i = rate * 3
            e = sum(abs(a[i + j] - b[i + j + lag]) for j in range(0, 60))
            if e < best:
                best, at = e, lag
        i = range(rate * 2, rate * 7)
        err = max(abs(a[j] - b[j + at]) for j in i)
        check(f"decode {k}", err < 40, f"largest error {err}, offset {at}, {len(a) / rate:.2f} s")

if PART == "seek":
    for k, hz, secs in (("01", 440, 20), ("02", 300, 60), ("06", 440, 8), ("09", 600, 20)):
        for part in (0.25, 0.5, 0.8):
            ms = int(secs * part * 1000)
            run("pcm", songs[k], tmp / "s.pcm", ms)
            x = left(tmp / "s.pcm")[22050:22050 + 8820]   # just after a seek there is a short silence
            t = (pitch(x, 44100) - hz) / 20 - 0.6      # the slide tells the time
            check(f"seek {k} to {ms / 1000} s", abs(t - ms / 1000) < 0.8, f"landed at {t:.2f}")

if PART == "fuzz":
    N = int(sys.argv[3])
    random.seed(5 + N)
    for n in range(50):
        src = songs[random.choice(["01", "02", "03", "05", "06"])].read_bytes()
        d = bytearray(src[:random.randrange(20, 400000)])
        for _ in range(random.choice([1, 10, 300])):
            d[random.randrange(min(len(d), random.choice([64, 4000, len(d)])))] = random.randrange(256)
        p = tmp / "f.mp3"
        p.write_bytes(d)
        try:
            run("fuzz", p)
        except Exception as e:
            (tmp / f"crash{n}.mp3").write_bytes(d)
            check(f"fuzz {n}", False, str(e))
            break
    else:
        check(f"50 damaged files, set {N}", True)

sys.exit(fails > 0)
