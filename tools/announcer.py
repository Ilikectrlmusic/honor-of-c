"""Optional maintainer tool for the small speech fallback, not part of the build.

python tools/announcer.py                     # local Windows SAPI + pywin32
python tools/announcer.py --from-wav OLD_DIR    # migrate pre-v2 mastered takes
Either way the only output is the RVB1 mono ADPCM bank; no temporary WAVs.
"""
from array import array
from pathlib import Path
import argparse
import math
import re
import struct
import wave

ROOT = Path(__file__).resolve().parents[1]
RATE = 22050
STEPS = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41,
    45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209,
    230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
    963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749,
    3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767,
)
CHANGE = (-1, -1, -1, -1, 2, 4, 6, 8)


def script():
    table = (ROOT / "src/voice_lines.h").read_text(encoding="utf-8")
    takes = re.findall(r'^VOICE\((VO_\w+), "([\w-]+)", (ZH|EN), (-?\d+), (-?\d+), L"([^"]+)"\)$',
                       table, re.M)
    header = (ROOT / "src/game.h").read_text(encoding="utf-8")
    expected = re.findall(r'\bVO_\w+\b', header[header.index("    VO_COUNTDOWN,"):header.index("    SOUND_COUNT")])
    if [t[0] for t in takes] != expected:
        raise ValueError("The offline fallback must follow the VO_* event order.")
    return takes


def master(samples):
    live = [i for i, n in enumerate(samples) if abs(n) > 110]
    if len(live) < 401:
        raise ValueError("Local voice returned silence.")
    x = samples[max(0, live[0] - 275):live[-1] + 430]
    gain = 18500 / max(abs(v) for v in x)
    data = array("h")
    low = 0
    for i in range(len(x) + 4900):
        val = x[i] if i < len(x) else 0
        low += .15 * (val - low)
        y = (val + .12 * (val - low)) * gain
        for lag, amp in [(677, .095), (1468, .075), (2613, .043), (4081, .025)]:
            if 0 <= i - lag < len(x):
                y += amp * gain * x[i - lag]
        data.append(round(24400 * math.tanh(y / 21500)))
    return data


def half_rate(samples):
    # Blackman-windowed antialiasing filter before the 2:1 decimation.
    side = 20
    taps = []
    for i in range(-side, side + 1):
        lp = .432 if i == 0 else math.sin(.432 * math.pi * i) / (math.pi * i)
        window = .42 + .50 * math.cos(math.pi * i / side) + .08 * math.cos(2 * math.pi * i / side)
        taps.append(lp * window)
    gain = 1 / sum(taps)
    padded = [0] * side + list(samples) + [0] * side
    return [round(gain * sum(a * b for a, b in zip(taps, padded[j:j+len(taps)])))
            for j in range(0, len(samples), 2)]


def adpcm(samples):
    out = bytearray((len(samples) + 1) // 2)
    value = index = 0
    for j, sample in enumerate(samples):
        step = STEPS[index]
        delta = abs(sample - value)
        bits = 8 if sample < value else 0
        diff = step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if delta >= part:
                bits |= bit
                delta -= part
                diff += part
        value = max(-32768, min(32767, value + (-diff if bits & 8 else diff)))
        index = max(0, min(88, index + CHANGE[bits & 7]))
        out[j // 2] |= bits << (4 * (j % 2))
    return out


def old_wave(path):
    with wave.open(str(path), "rb") as audio:
        if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) != (1, 2, RATE):
            raise ValueError(f"Unexpected PCM format: {path.name}")
        return array("h", audio.readframes(audio.getnframes()))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--from-wav", type=Path, metavar="OLD_DIRECTORY")
    args = parser.parse_args()
    if not args.from_wav:
        from win32com.client import Dispatch
        voices = {lang: Dispatch("SAPI.SpVoice") for lang in ("EN", "ZH")}
        for lang, code in (("EN", "409"), ("ZH", "804")):
            v = voices[lang]
            tokens = v.GetVoices(f"Language={code};Vendor=Microsoft")
            if not tokens.Count:
                raise RuntimeError(f"No installed Microsoft desktop voice for {lang}.")
            v.Voice = tokens.Item(0)
    tracks, lengths = [], []
    for _, key, lang, rate, pitch, words in script():
        if args.from_wav:
            samples = old_wave(args.from_wav / (key + ".wav"))
        else:
            s = Dispatch("SAPI.SpMemoryStream")
            s.Format.Type = 22  # 22050 Hz 16-bit mono
            v = voices[lang]
            v.AudioOutputStream = s
            v.Rate = int(rate)
            v.Speak(f'<pitch absmiddle="{pitch}">{words}</pitch>', 8)
            samples = master(array("h", bytes(s.GetData())))
        pcm = half_rate(samples)
        if not RATE // 4 <= len(pcm) <= 3 * RATE:
            raise ValueError(f"Fallback length outside allowed bounds: {key}")
        lengths.append(len(pcm))
        tracks.append(adpcm(pcm))
    payload = b"RVB1" + struct.pack(f"<{1+len(lengths)}I", len(lengths), *lengths) + b"".join(tracks)
    (ROOT / "assets/voice-fallback.rvb").write_bytes(payload)
    print(f"{len(tracks)} fallback lines, {len(payload):,} bytes")


if __name__ == "__main__":
    main()
