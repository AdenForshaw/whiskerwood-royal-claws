# Royal Houses of the Claw — Voice IDs & TTS Reference

All custom voiceover `.wav` files in `Audio/` (`24 kHz` WAV) were generated via `gemini-api tts` (`gemini-3.8-flash-tts`) using the designed custom voice IDs below.

## Character Voice Table

| House / Character | Internal Asset Prefix | Gemini TTS Voice ID | Style Prompt (`--style`) | Original Voice-Design Prompt (`--voice-prompt`) |
| :--- | :--- | :--- | :--- | :--- |
| **House 0 — Lady Persiana** | `VO_Persiana_*` | `voice_ju9csnqjbwyp` | `"Regal, poised, lightly amused"` | `"Refined aristocratic British noblewoman, warm yet condescending, silky smooth alto voice"` |
| **House 1 — Admiral Birman** | `VO_Birman_*` | `voice_9cdrbnt0aiju` | `"Crisp naval command, measured and uncompromising"` | `"Stern disciplined British naval admiral, crisp baritone, authoritative and formal"` |
| **House 2 — Baron Maine** *(internal: `Tama`)* | `VO_Tama_*` | `voice_yns0q05yfio6` | `"Gruff, commanding, impatient"` | `"Deep gravelly baritone voice of a tough impatient factory baron"` |

## Example CLI Usage

```bash
export PATH="$HOME/.local/bin:$PATH"

# Lady Persiana
gemini-api tts "<line text>" \
  --voice "voice_ju9csnqjbwyp" \
  --style "Regal, poised, lightly amused" \
  --out /Users/aden/general-admin/whiskerwood-royal-claws/Audio/VO_Persiana_Example.wav

# Admiral Birman
gemini-api tts "<line text>" \
  --voice "voice_9cdrbnt0aiju" \
  --style "Crisp naval command, measured and uncompromising" \
  --out /Users/aden/general-admin/whiskerwood-royal-claws/Audio/VO_Birman_Example.wav

# Baron Maine (internal prefix: VO_Tama_*)
gemini-api tts "<line text>" \
  --voice "voice_yns0q05yfio6" \
  --style "Gruff, commanding, impatient" \
  --out /Users/aden/general-admin/whiskerwood-royal-claws/Audio/VO_Tama_Example.wav
```

## Existing Audio Assets (`Audio/`)

- **Pre-Arrival / Generic Mission:** `VO_Persiana_Mission.wav`, `VO_Birman_Mission.wav`, `VO_Tama_Mission.wav`
- **Radiant Claw Missions (`Q1`–`Q5`):**
  - `VO_Persiana_Q1.wav` .. `VO_Persiana_Q5.wav`
  - `VO_Birman_Q1.wav` .. `VO_Birman_Q5.wav`
  - `VO_Tama_Q1.wav` .. `VO_Tama_Q5.wav`
