"""Record the Claw letter voice-over for other languages with Gemini TTS (see VOICE_IDS.md).

    export GEMINI_API_KEY="$(cat ~/.config/royalclaws/gemini_key)"
    python3 scripts/generate_vo.py de ja ko zh                      # all 13 lines per language
    python3 scripts/generate_vo.py ja --lines VO_Birman_Q4 VO_Tama_Slot5   # redo some lines
    unset GEMINI_API_KEY

The text of each line comes from loc/vo_lines.tsv: its own cells, or for the slot letters the rc.quest.*.body entry
in loc/<code>.tsv. Each take is written to Audio/VO_<line>_<code>.wav as 24 kHz mono 16-bit PCM, its mean volume
matched to the Claw's English recordings. The raw takes stay in --raw-dir. Listen to, or transcribe, every take.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MOD_ROOT = Path(__file__).resolve().parent.parent
LOC_DIR = MOD_ROOT / "loc"
AUDIO_DIR = MOD_ROOT / "Audio"
GEMINI = Path.home() / ".local/bin/gemini-api"

# Claw (as in the file names) -> (voice, style, target mean volume in dB). Same as the English lines: VOICE_IDS.md.
VOICES = {
    "Persiana": ("voice_ju9csnqjbwyp", "Regal, poised, lightly amused", -17.9),
    "Birman": ("voice_9cdrbnt0aiju", "Crisp naval command, measured and uncompromising", -16.9),
    "Tama": ("voice_yns0q05yfio6", "Gruff, commanding, impatient", -17.1),
}
LANGUAGE_HINTS = {"en": "en-GB", "de": "de-DE", "ja": "ja-JP", "ko": "ko-KR", "zh": "cmn-CN"}


def read_tsv(path: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#") and "\t" in line:
            key, text = line.split("\t", 1)
            out[key] = text.replace("\\n", " ")
    return out


def vo_lines() -> list[dict[str, str]]:
    rows = [l for l in (LOC_DIR / "vo_lines.tsv").read_text(encoding="utf-8").splitlines() if l and not l.startswith("#")]
    header = rows[0].split("\t")
    return [dict(zip(header, r.split("\t") + [""] * (len(header) - len(r.split("\t"))))) for r in rows[1:]]


def line_text(row: dict[str, str], lang: str) -> str:
    """The line's own cell, else (for the slot letters) the letter text in loc/<code>.tsv."""
    if row.get(lang):
        return row[lang]
    return read_tsv(LOC_DIR / f"{lang}.tsv")[row["source"]]


def mean_volume(wav: Path) -> float:
    err = subprocess.run(["ffmpeg", "-i", str(wav), "-af", "volumedetect", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    m = re.search(r"mean_volume: (-?[\d.]+) dB", err)
    if not m:
        raise SystemExit(f"No mean volume for {wav}")
    return float(m.group(1))


def record(row: dict[str, str], lang: str, raw_dir: Path) -> Path:
    claw = row["line"].split("_")[1]
    voice, style, target = VOICES[claw]
    text = line_text(row, lang)
    raw = raw_dir / f"{row['line']}_{lang}.raw.wav"
    # The TTS model allows 10 requests a minute on our tier: wait and retry when refused.
    for attempt in range(6):
        if subprocess.run([str(GEMINI), "tts", text, "--voice", voice, "--style", style, "--language",
                           LANGUAGE_HINTS[lang], "--out", str(raw)], stdout=subprocess.DEVNULL).returncode == 0:
            break
        time.sleep(35)
    else:
        raise SystemExit(f"TTS failed for {row['line']} ({lang})")
    gain = target - mean_volume(raw)
    out = AUDIO_DIR / (f"{row['line']}.wav" if lang == "en" else f"{row['line']}_{lang}.wav")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(raw), "-af", f"volume={gain:.1f}dB,alimiter=limit=0.97",
                    "-ar", "24000", "-ac", "1", "-c:a", "pcm_s16le", str(out)], check=True)
    print(f"{out.name}: gain {gain:+.1f} dB, mean {mean_volume(out):.1f} dB (target {target})")
    return out


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("langs", nargs="+", choices=sorted(LANGUAGE_HINTS))
    ap.add_argument("--lines", nargs="*", help="Only these lines, e.g. VO_Birman_Q4")
    ap.add_argument("--raw-dir", type=Path, default=Path(tempfile.gettempdir()) / "royalclaws_vo_raw")
    args = ap.parse_args()
    if not os.environ.get("GEMINI_API_KEY"):
        sys.exit("Set GEMINI_API_KEY first (see the top of this file).")
    args.raw_dir.mkdir(parents=True, exist_ok=True)
    rows = [r for r in vo_lines() if not args.lines or r["line"] in args.lines]
    for lang in args.langs:
        for row in rows:
            if row.get(lang) or row["source"] != "mod":
                record(row, lang, args.raw_dir)
            else:
                print(f"{row['line']}: no {lang} text yet, skipped")


if __name__ == "__main__":
    main()
