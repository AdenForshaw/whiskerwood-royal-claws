# Royal Houses of the Claw: Voices and Voice Lines

Every Claw voice line in `Audio/` is generated with Gemini text-to-speech using a custom designed voice per Claw.

## Voices

| Claw | Asset prefix | Voice ID (`--voice`) | Style (`--style`) | Original voice design prompt |
| :--- | :--- | :--- | :--- | :--- |
| Lady Persiana (house 0) | `VO_Persiana_*` | `voice_ju9csnqjbwyp` | `Regal, poised, lightly amused` | Refined aristocratic British noblewoman, warm yet condescending, silky smooth alto voice |
| Admiral Birman (house 1) | `VO_Birman_*` | `voice_9cdrbnt0aiju` | `Crisp naval command, measured and uncompromising` | Stern disciplined British naval admiral, crisp baritone, authoritative and formal |
| Baron Maine (house 2) | `VO_Tama_*` | `voice_yns0q05yfio6` | `Gruff, commanding, impatient` | Deep gravelly baritone voice of a tough impatient factory baron |

Baron Maine's files keep the older internal name `Tama`.

## Generating a line

The `gemini-api` command line tool (in `~/.local/bin`) uses the `gemini-3.8-flash-tts` model and writes a 24 kHz mono WAV. It reads the API key from the `GEMINI_API_KEY` environment variable. Keep the key in `~/.config/royalclaws/gemini_key` (readable only by you: `chmod 600`), load it for the one command, and never commit it or paste it into a file in the repository.

```bash
export GEMINI_API_KEY="$(cat ~/.config/royalclaws/gemini_key)"
~/.local/bin/gemini-api tts "<the exact letter text>" \
  --voice voice_ju9csnqjbwyp \
  --style "Regal, poised, lightly amused" \
  --out /tmp/VO_Persiana_Slot1.raw.wav
unset GEMINI_API_KEY
```

Swap in the voice and style from the table for the other Claws.

## Other languages

German, Japanese, Korean and Simplified Chinese each have their own copy of the 13 letter recordings, named `VO_<line>_<code>.wav` (for example `VO_Persiana_Slot1_de.wav`), recorded with the same voice and style as the English line. Recorded 2026-12-07 from the draft translations: re-record any line whose text changes after the native-speaker review.

What each line says is in `loc/vo_lines.tsv`:

- `VO_<Claw>_Slot<N>`: the slot letter, read word for word from `rc.quest.{p,b,t}.N.body` in `loc/<code>.tsv`.
- `VO_Birman_Q1` to `Q5`: the game's own translation of the vanilla letter they play on (`story.quest.40.quest` to `44`, from its `Loc_<Code>` tables), so the recording matches the letter on screen. `Q4` reads the first three sentences, as the English does.
- `VO_<Claw>_Survivors`: the survivors letter (`rc.s<0|1|2>.body`) without its sign-off. Added in 1.5.3.
- `VO_<Claw>_Mission`: the mod's own line, translated from the English recording. The letters these play on show unrelated vanilla text, in English too.

`scripts/generate_vo.py` records them. It passes a language hint (`de-DE`, `ja-JP`, `ko-KR`, `cmn-CN`), matches loudness as below, and waits and retries when the model's rate limit (10 requests a minute) refuses a take:

```bash
export GEMINI_API_KEY="$(cat ~/.config/royalclaws/gemini_key)"
python3 scripts/generate_vo.py de ja ko zh                               # all 13 lines per language
python3 scripts/generate_vo.py ja --lines VO_Birman_Q4 VO_Tama_Slot5     # redo some lines
unset GEMINI_API_KEY
```

Check every take by transcribing it in its language with the larger Whisper model, which reads Japanese, Korean and Chinese far better than the default:

```bash
uvx --from mlx-whisper mlx_whisper Audio/VO_Tama_Slot5_ja.wav --language ja --model mlx-community/whisper-large-v3-turbo
```

Whisper often mishears the Claws' names and titles (メイン男爵, 缅因男爵) and writes numbers as words, so listen to any line where those differ. The translated lines run from about the same length as the English to about 20% longer.

The script lists the lines in `Dist/RoyalClaws/vo_en.txt` and writes `vo_<code>.txt` for each language in `VO_LANGS`, pointing each letter at the `_<code>` recording; the commandlet imports every recording those files name. At save load the mod runs the active language's `vo_<code>.txt`, or `vo_en.txt` when that language has no recordings, and logs `[RoyalClaws] VO language: <code or en>`.

To add a language:

1. Add its line texts to `loc/vo_lines.tsv` and its hint to `LANGUAGE_HINTS` in `scripts/generate_vo.py`, then record and check the 13 WAVs.
2. Add the code to `VO_LANGS` in `scripts/generate_mod_data.py`. For a first test before the recordings exist, put it on `STAND_IN_VO_LANGS` instead, which copies the English WAVs under the language's names (git-ignore those copies).
3. Regenerate and cook. The build log shows `[Loc] Voice-over for <code>: <n> letter rows`.

Each language adds about 6.5 MB of WAV to `Audio/`.

## Format and loudness

The game files are 24 kHz, mono, 16-bit PCM WAV. Match each new line's mean loudness to its Claw's existing recordings, so lines do not jump in volume:

| Claw | Target mean volume |
| :--- | :--- |
| Persiana | -17.9 dB |
| Birman | -16.9 dB |
| Maine | -17.1 dB |

```bash
# Measure the raw take
ffmpeg -i /tmp/VO_Persiana_Slot1.raw.wav -af volumedetect -f null - 2>&1 | grep mean_volume
# Apply gain = target - measured (here -17.9 - (-19.9) = 2.0 dB), with a limiter to stop clipping
ffmpeg -y -i /tmp/VO_Persiana_Slot1.raw.wav -af "volume=2.0dB,alimiter=limit=0.97" \
  -ar 24000 -ac 1 -c:a pcm_s16le Audio/VO_Persiana_Slot1.wav
```

Listen to every take, or check it with a transcription (for example `uvx --from mlx-whisper mlx_whisper file.wav --language en`). Transcription mishears some words that sound alike ("sails" as "sales", "sink" as "sync", "Coal" as "cold"), so listen to any line where it differs.

## Wiring a new line into the mod

1. Put the WAV in `Audio/` with the right prefix, for example `VO_Birman_Slot3.wav`.
2. Add its name to the `AudioNames` list in `cpp/RoyalClawsBuildCommandlet.cpp` (section "Import the Claw mission voiceover WAVs"). A file missing from that list is not imported.
3. Point a letter at it in `scripts/generate_mod_data.py`. Letters are rows of the vanilla `MailManLetters` table; the script writes `WRITE MailManLetters <row>|voiceover /Game/Mods/RoyalClaws/Audio/<Name>.<Name>` into `startup.txt`. The five quest slot letters (`radient.claw.1` to `.5`) pick their line automatically as `VO_<Claw>_Slot<N>`.
4. Make the letter text match the recording word for word. The slot letter texts are the `rc.quest.{p,b,t}.N.body` entries in `STATIC_STRINGS`.
5. Run `python3 scripts/generate_mod_data.py`, then cook (see `BUILDING.md`).

## Recordings in `Audio/`

- `VO_<Claw>_Slot1` to `Slot5`: the five quest slot letters (Persiana 1 and 2, Birman 3 and 4, Tama 5). Each reads its letter exactly.
- `VO_<Claw>_Mission`: one general order per Claw, used by other Claw letters.
- `VO_<Claw>_Q1` to `Q5`: older generic lines. Only `VO_Birman_Q1` to `Q5` are still used, by vanilla letters `letter.40` to `letter.44`.
