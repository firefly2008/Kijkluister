"""Maakt twee testafleveringen met dezelfde intro, voor de rooktest "introskip" (4.25).

Gebruik: python testafleveringen.py <ffmpeg> <map>
Aflevering 1: intro van 20 tot 50 s. Aflevering 2: intro van 8 tot 38 s. De rest klinkt per aflevering anders.
"""
import array
import math
import os
import random
import subprocess
import sys
import wave

RATE = 11025


def melody(seed, seconds):
    """Steeds andere akkoorden, zoals muziek of spraak: geen stukken die op elkaar lijken."""
    rnd = random.Random(seed)
    out = array.array("h")
    left = int(seconds * RATE)
    while left > 0:
        n = min(left, int(rnd.uniform(0.2, 0.6) * RATE))
        steps = [2 * math.pi * 220 * 2 ** (rnd.randrange(36) / 12) / RATE for _ in range(3)]
        for i in range(n):
            out.append(int(5000 * sum(math.sin(s * i) for s in steps) * min(1, i / 200, (n - i) / 200)))
        left -= n
    return out


def episode(ffmpeg, folder, number, before):
    wav = os.path.join(folder, f"{number}.wav")
    with wave.open(wav, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        for part in (melody(100 + number, before), melody(1, 30), melody(200 + number, 60)):
            w.writeframes(part.tobytes())
    out = os.path.join(folder, f"Testserie.S01E{number:02d}.mkv")
    subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=10", "-i", wav,
                    "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", out], check=True)
    os.remove(wav)


if __name__ == "__main__":
    ffmpeg_exe, target = sys.argv[1], sys.argv[2]
    os.makedirs(target, exist_ok=True)
    episode(ffmpeg_exe, target, 1, 20)
    episode(ffmpeg_exe, target, 2, 8)
