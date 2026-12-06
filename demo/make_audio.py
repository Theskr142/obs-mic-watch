"""Generate two mono WAV fixtures using only the Python standard library."""
from array import array
from math import pi, sin
from pathlib import Path
import sys
import wave


def write_tone(path, seconds, frequency, audible):
    rate = 16000
    with wave.open(str(path), "wb") as wav:
        wav.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        for second in range(seconds):
            block = array("h")
            for i in range(rate):
                t = second + i / rate
                # A short fade at each pulse boundary avoids clicks.
                phase = t % 0.5
                envelope = max(0, min(1, phase * 80, (0.34 - phase) * 80))
                sample = 4000 * envelope * sin(2 * pi * frequency * t) if audible(t) else 0
                block.append(round(sample))
            if sys.byteorder != "little":
                block.byteswap()
            wav.writeframes(block.tobytes())


def main():
    folder = Path(__file__).resolve().parent
    write_tone(folder / "microphone.wav", 23, 330, lambda t: t < 3 or t >= 19)
    write_tone(folder / "other-speaker.wav", 5, 550, lambda t: True)
    print("Generated microphone.wav (23 seconds) and other-speaker.wav (loop this one).")


if __name__ == "__main__":
    main()
