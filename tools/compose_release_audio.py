"""Render the original Reimagined soundtrack and interaction sounds."""

import argparse
import json
import subprocess
import wave
from pathlib import Path

import numpy as np


RATE = 32000
TAU = 2 * np.pi
ROOT = Path(__file__).resolve().parent.parent

# Tonics, tempos, scales, and lead instruments for the authored world arrangements.
THEMES = {
    "frontyard": (60, 110, "major", "keys"),
    "egypt": (62, 102, "dune", "reed"),
    "pirate": (57, 117, "dorian", "plucked"),
    "cowboy": (64, 112, "penta", "plucked"),
    "future": (60, 124, "lydian", "glass"),
    "dark": (55, 89, "minor", "reed"),
    "beach": (65, 105, "major", "mallet"),
    "lostcity": (59, 102, "dorian", "mallet"),
    "iceage": (67, 85, "lydian", "glass"),
    "kongfu": (62, 123, "penta", "mallet"),
    "dino": (53, 106, "dorian", "reed"),
    "eighties": (63, 126, "minor", "keys"),
    "modern": (57, 108, "lydian", "glass"),
    "sky": (65, 98, "lydian", "plucked"),
    "chinesegarden": (60, 90, "penta", "reed"),
    "heian": (61, 94, "penta", "plucked"),
    "fairy": (68, 114, "major", "glass"),
    "mausoleum": (52, 86, "minor", "reed"),
    "steam": (54, 115, "dorian", "keys"),
    "memorytour": (65, 87, "major", "glass"),
    "losantosvice": (58, 121, "dorian", "keys"),
    "lunarrainbowmarket": (63, 113, "penta", "mallet"),
    "renai": (64, 98, "major", "plucked"),
    "muji": (61, 96, "penta", "glass"),
    "carnival": (58, 125, "major", "reed"),
    "plantagenet": (57, 107, "dorian", "plucked"),
    "menu": (60, 105, "major", "mallet"),
    "chinesegarden_map": (65, 94, "lydian", "glass"),
}
SCALES = {
    "major": (0, 2, 4, 5, 7, 9, 11),
    "dorian": (0, 2, 3, 5, 7, 9, 10),
    "minor": (0, 2, 3, 5, 7, 8, 10),
    "lydian": (0, 2, 4, 6, 7, 9, 11),
    "dune": (0, 1, 4, 5, 7, 8, 10),
    "penta": (0, 2, 4, 7, 9),
}
MOTIFS = (
    ((0.0, 0, 0.66), (0.78, 2, 0.32), (1.33, 4, 0.8), (2.52, 3, 0.52), (3.23, 1, 0.55)),
    ((0.38, 4, 0.49), (1.01, 3, 0.7), (2.10, 1, 0.46), (2.71, 2, 0.32), (3.21, 0, 0.65)),
    ((0.0, 2, 0.31), (0.59, 1, 0.22), (1.09, 3, 0.68), (2.35, 0, 0.85), (3.43, 2, 0.39)),
    ((0.0, 3, 1.2), (1.76, 4, 0.55), (2.65, 2, 0.39), (3.27, 1, 0.55)),
)


def time_axis(seconds):
    return np.arange(round(seconds * RATE), dtype=np.float64) / RATE


def envelope(t, attack, release):
    return np.minimum(t / attack, 1.0) * np.minimum((t[-1] - t) / release, 1.0)


def note(midi, seconds, voice):
    t = time_axis(seconds)
    f = 440 * 2 ** ((midi - 69) / 12)
    p = TAU * f * t
    if voice == "bass":
        shape = np.sin(p) + 0.23 * np.sin(2 * p) + 0.08 * np.sin(3 * p)
        return shape * envelope(t, .016, .115) * (.65 + .35 * np.exp(-5 * t))
    if voice == "pad":
        shape = np.sin(p) + .34 * np.sin(p * 1.004) + .14 * np.sin(2 * p)
        return shape * envelope(t, .21, .29)
    if voice == "reed":
        p += .19 * np.sin(TAU * 4.4 * t) * np.minimum(t * 4, 1)
        return (np.sin(p) + .23 * np.sin(2 * p) + .12 * np.sin(3 * p)) * envelope(t, .033, .08)
    if voice == "glass":
        shape = np.sin(p) + .26 * np.sin(p * 2.003) * np.exp(-4 * t) + .09 * np.sin(p * 3.996) * np.exp(-7 * t)
        return shape * envelope(t, .012, .13) * np.exp(-1.8 * t)
    if voice == "mallet":
        return (np.sin(p) + .38 * np.sin(2 * p) * np.exp(-13 * t)) * envelope(t, .007, .08) * np.exp(-5 * t)
    if voice == "plucked":
        shape = np.sin(p) + .39 * np.sin(2 * p) * np.exp(-6 * t) + .23 * np.sin(3 * p) * np.exp(-12 * t)
        return shape * envelope(t, .008, .07) * np.exp(-3.6 * t)
    return (np.sin(p) + .28 * np.sin(2 * p) + .13 * np.sin(3 * p)) * envelope(t, .015, .10) * np.exp(-1.7 * t)


def mix(buffer, signal, start, gain, pan=.0):
    indices = (np.arange(len(signal)) + round(start * RATE)) % len(buffer)
    buffer[indices, 0] += signal * gain * np.sqrt((1 - pan) / 2)
    buffer[indices, 1] += signal * gain * np.sqrt((1 + pan) / 2)


def noise_hit(rng, duration, pitch, filtered=True):
    t = time_axis(duration)
    noise = rng.uniform(-1, 1, len(t))
    if filtered:
        noise = np.convolve(noise, np.ones(11) / 11, mode="same")
    drum = np.sin(TAU * pitch * (t + .014 * (1 - np.exp(-20 * t))))
    decay = envelope(t, .003, .035) * np.exp(-t * 8 / duration)
    return (.7 * noise + .30 * drum) * decay


def arrange(theme, seed):
    tonic, tempo, scale_name, voice = theme
    scale = SCALES[scale_name]
    beat = round(RATE * 60 / tempo) / RATE
    bars = 16
    length = round(bars * 4 * beat * RATE)
    stereo = np.zeros((length, 2), dtype=np.float32)
    rng = np.random.default_rng(seed)
    progression = (0, 3, 1, 4, 0, 2, 3, 4) if len(scale) == 7 else (0, 2, 1, 3, 0, 2, 4, 3)

    def pitch(degree):
        octave, index = divmod(degree, len(scale))
        return tonic + scale[index] + 12 * octave

    for bar in range(bars):
        start = bar * 4 * beat
        chord = progression[bar % len(progression)]
        for i, degree in enumerate((chord, chord + 2, chord + 4)):
            mix(stereo, note(pitch(degree) - 12, 4.25 * beat, "pad"), start, .065, (i - 1) * .40)
        for offset, degree in ((0, chord), (1.85, chord + 4), (3.20, chord)):
            mix(stereo, note(pitch(degree) - 24, .61 * beat, "bass"), start + offset * beat, .24)
        motif = MOTIFS[(bar + seed // 7 + (bar // 8)) % len(MOTIFS)]
        for offset, step, held in motif:
            twist = 1 if (seed + bar) % 5 == 2 and offset > 2 else 0
            lead = note(pitch(chord + step + twist), held * beat, voice)
            pan = -.14 if bar % 2 else .14
            mix(stereo, lead, start + offset * beat, .26, pan)
            mix(stereo, lead, start + (offset + .32) * beat, .054, -pan * 3)
        for offset in (0.0, 1.18, 2.0, 3.36):
            tone = 103 if offset in (0.0, 2.0) else 183
            mix(stereo, noise_hit(rng, .121, tone), start + offset * beat, .155, (offset - 1.5) * .19)
        if bar % 4 in (1, 3):
            mix(stereo, noise_hit(rng, .084, 285, False), start + 3.72 * beat, .068, .5)
    return np.tanh(stereo * 1.42)


def chime(pitches, step, duration, voice="glass"):
    clip = np.zeros(round(duration * RATE), dtype=np.float32)
    for i, pitch in enumerate(pitches):
        start = round(i * step * RATE)
        signal = note(pitch, duration - start / RATE, voice)
        clip[start:start + len(signal)] += signal * (.73 / len(pitches) + .11)
    return np.tanh(clip)


def sweep(start, end, duration, grain=0, seed=6):
    t = time_axis(duration)
    phase = TAU * (start * t + (end - start) * t * t / (2 * duration))
    rng = np.random.default_rng(seed)
    noise = np.convolve(rng.uniform(-1, 1, len(t)), np.ones(7) / 7, mode="same")
    return (.74 * np.sin(phase) + .16 * np.sin(2 * phase) + grain * noise) * envelope(t, .009, .05) * np.exp(-2 * t / duration)


def effects():
    return {
        "plant": sweep(264, 136, .21, .52),
        "sfx_plant": sweep(298, 157, .20, .46),
        "plant_sprout": chime((65, 72, 76, 81), .052, .48, "mallet"),
        "sfx_shoot": sweep(740, 305, .112, .29),
        "shoot_hit": sweep(258, 103, .14, .63, 12),
        "sfx_sun": chime((71, 76), .083, .31, "glass"),
        "sun_collect": chime((76, 81, 88), .034, .33, "glass"),
        "sfx_wave": chime((45, 50, 53), .11, .52, "reed"),
        "sfx_die": sweep(338, 72, .29, .42, 15),
        "sfx_click": chime((83,), .03, .078, "mallet"),
        "sfx_error": chime((59, 55), .068, .20, "keys"),
        "sfx_shovel": sweep(480, 148, .25, 1.02, 42),
        "ui_open": chime((66, 74), .06, .25, "keys"),
        "ui_close": chime((72, 64), .05, .21, "keys"),
        "coin_drop": chime((83, 88), .047, .30, "mallet"),
        "gem_spawn": chime((72, 79, 86), .056, .36, "glass"),
        "zombie_groan": sweep(147, 78, .42, .26, 52),
        "zombie_groan2": sweep(96, 62, .32, .43, 64),
        "sfx_explosion": sweep(134, 44, .45, .98, 66),
        "sfx_boss_phase": chime((42, 54, 61), .105, .52, "reed"),
        "sfx_fusion": chime((63, 72, 80, 84), .051, .50, "glass"),
    }


def write_ogg(ffmpeg, path, pcm):
    channels = 1 if pcm.ndim == 1 else pcm.shape[1]
    subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "f32le", "-ar", str(RATE),
                    "-ac", str(channels), "-i", "pipe:0", "-map_metadata", "-1", "-c:a", "libvorbis", "-q:a", "4",
                    str(path)], input=pcm.astype("<f4", copy=False).tobytes(), check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--output", type=Path, default=ROOT / "packaging/audio")
    args = parser.parse_args()
    output = args.output.resolve()
    (output / "obb").mkdir(parents=True, exist_ok=True)
    manifest = []
    for name, clip in effects().items():
        file = f"{name}.wav"
        with wave.open(str(output / file), "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes(np.round(np.clip(clip, -.96, .96) * 32767).astype("<i2").tobytes())
        manifest.append({"name": name, "file": file, "fmt": "wav", "duration": round(len(clip) / RATE, 5)})
    for seed, (world, theme) in enumerate(THEMES.items(), start=1):
        name = world if world in {"menu", "chinesegarden_map"} else f"{world}_loop"
        write_ogg(args.ffmpeg, output / f"{name}.ogg", arrange(theme, seed * 13))
    write_ogg(args.ffmpeg, output / "victory.ogg", chime((62, 69, 75, 78, 86), .145, 1.42))
    write_ogg(args.ffmpeg, output / "defeat.ogg", chime((71, 66, 61, 57), .16, 1.27, "keys"))
    (output / "audio_report.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (output / "obb/durations.json").write_text("{}\n", encoding="utf-8")


if __name__ == "__main__":
    main()
