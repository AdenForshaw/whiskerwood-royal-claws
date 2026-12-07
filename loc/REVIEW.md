# Translation review

The German, Japanese, Korean and Simplified Chinese files in this folder are first drafts. Each needs a native speaker's check before release.

`REVIEW.tsv` has one row per key: the English, the four translations side by side, and a note where a choice was idiomatic or uncertain. Open it in a spreadsheet. Make corrections in `loc/<code>.tsv`, not in `REVIEW.tsv`, which is a snapshot of the drafts.

## Please check first

1. **Vanilla terms.** Only the German had the game's own wording to follow (Tand, Fiepser, Geschenkgüter, Steuereintreiber). In Japanese, Korean and Chinese, the names of resources, Whiskers, Trinkets and Trust are guesses. They should match the game's own translation, which a reviewer can see by playing in that language.
2. **Whiskers.** The game's word for its colonists: de Fiepser, ja ウィスカー, ko 위스커, zh 须民.
3. **Blood Tithe.** de Blutzehnt, ja 血の徴収, ko 피의 십일조, zh 血税. In everyday Chinese, 血税 also means hard-earned taxpayers' money.
4. **Character voice.** The voiced letters are `rc.quest.p.1`, `p.4`, `b.1`, `b.3` and `t.1`.
   - Lady Persiana: gracious and a little condescending. Japanese uses ojousama keigo.
   - Admiral Birman: clipped and naval.
   - Baron Maine: coarse and threatening.
   - German addresses the player as "du", as the game does.
5. **Fit.** German runs up to about 1.4 times the English on short labels. The longest are `reward.persian.tea`, `reward.persian.grandmaster` and `rc.b.sendpartial`. The dossier bullets need checking on screen. Japanese, Korean and Chinese are shorter than the English.

## Names

The Claws' names are fixed per language in `TRANSLATING.md`. Every quest title must keep its Claw's name, because the quest-card portrait is found by that name.
