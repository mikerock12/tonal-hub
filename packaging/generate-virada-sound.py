"""Fogos distantes originais. WAV mono PCM16, determinístico e sem amostras externas."""
import array
import math
import random
import sys
import wave
from pathlib import Path

rate = 24000
rng = random.Random(2027)
track = [0.] * (rate * 15)


def burst(start, level, decay, cutoff):
    low = 0.
    offset = round(start * rate)
    for i in range(min(round(7 * decay * rate), len(track) - offset)):
        t = i / rate
        low += cutoff * (rng.uniform(-1, 1) - low)
        track[offset+i] += level * low * min(1, t * 700) * math.exp(-t / decay)


for shot in (0, 1, 3, 6, 8, 9, 13, 16, 19, 21, 22, 25, 27):
    time = shot * .48 + .12
    strength = rng.uniform(.65, 1)
    burst(time, strength, .38, .042)
    burst(time, .25 * strength, .09, .46)
    for _ in range(45):
        burst(time + rng.uniform(.14, 1.18), rng.uniform(.016, .078), .022, .82)
    for delay in (.27, .56, .88):
        burst(time + delay, .085 / delay, .32, .038)

scale = .145 * 32767 / max(map(abs, track))
pcm = array.array('h', (round(x * scale * min(1, (len(track)-i)/rate)) for i, x in enumerate(track)))
if sys.byteorder != 'little':
    pcm.byteswap()
dest = Path(__file__).resolve().parents[1] / 'android/app/src/main/res/raw/virada.wav'
dest.parent.mkdir(exist_ok=True)
with wave.open(str(dest), 'wb') as f:
    f.setparams((1, 2, rate, 0, 'NONE', ''))
    f.writeframes(pcm.tobytes())
