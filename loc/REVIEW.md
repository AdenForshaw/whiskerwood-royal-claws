# Translation review

The German, Japanese, Korean and Simplified Chinese files in this folder are first drafts. Each needs a native speaker's check before release.

`REVIEW.tsv` has one row per key: the English, the four translations side by side, and a note where a choice was idiomatic or uncertain. Open it in a spreadsheet. Make corrections in `loc/<code>.tsv`, not in `REVIEW.tsv`, which is a snapshot of the drafts.

## Please check first

1. **Vanilla terms.** Resource names, Whiskers, the Claws, the colony, the tax collector countdown and the shipment buttons follow the game's own Loc_De, Loc_Ja, Loc_Ko and Loc_Zh tables. Words the game doesn't have (Blood Tithe, Admiralty, Trust) are our own.
2. **Whiskers.** The game's word for its colonists: de Fiepser, ja 髭の民, ko 위스커, zh 鼠鼠.
3. **Blood Tithe.** de Blutzehnt, ja 血の徴収, ko 피의 십일조, zh 血税. In everyday Chinese, 血税 also means hard-earned taxpayers' money.
   - New: `rc.tithe.heading` and the three `rc.tithe.<card>.cost` lines (1.5: one, two, three whiskers, taken at random) show on Baron Maine's Blood Tithe gift cards. They are short first drafts; please check the wording reads naturally on a small card.
   - New: `rc.mural.{p,b,t}.name` and `.desc` name and describe the three wall murals in the Decor menu. First drafts; the descriptions state the tax discount (20 gold per mural, at most 100).
   - New: `rc.toolbar.murals` names the murals' folder in the Decor build bar.
   - New: `rc.poster.{p,b,t}.{name,desc}` name and describe the three poster murals.
4. **Character voice.** The voiced letters are `rc.quest.p.1`, `p.4`, `b.1`, `b.3` and `t.1`, plus the three Mission lines in `vo_lines.tsv`. A correction to any of them means re-recording that line (`VOICE_IDS.md`).
   - Lady Persiana: gracious and a little condescending. Japanese uses ojousama keigo.
   - Admiral Birman: clipped and naval.
   - Baron Maine: coarse and threatening.
   - German addresses the player as "du", as the game does.
5. **Fit.** German runs up to about 1.4 times the English on short labels. The longest are `reward.persian.tea`, `reward.persian.grandmaster` and `rc.b.sendpartial`. The dossier bullets need checking on screen. Japanese, Korean and Chinese are shorter than the English.

## Names

The Claws' names are fixed per language in `TRANSLATING.md`. Every quest title must keep its Claw's name, because the quest-card portrait is found by that name. The survivors quests (`rc.s*.title`) are found by their whole title instead.
