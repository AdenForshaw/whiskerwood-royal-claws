#!/usr/bin/env python3
"""Draws the three Claw drink icons (512x512, transparent) into Portraits/:

  T_Drink_MainerBeer.png       Baron Maine's beer: a wooden tankard with a foam head, iron hoops
  T_Drink_PersianaWine.png     Lady Persiana's berry wine: a plum bottle and a filled glass
  T_Drink_AdmiraltyGin.png     Admiral Birman's gin: a square navy-blue bottle with an anchor label

Superseded in step 5 (20 Dec): the shipped icons are painted to match the game's own icons, so running this
script overwrites them with the old stand-ins. Stand-in art in the style of the silver probe icon (flat shapes, dark outline, soft shadow). Run with Pillow:
    python3 scripts/make_drink_icons.py
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

S = 512
K = 4  # supersample, then shrink for smooth edges
W = S * K
OUTLINE = (40, 32, 30, 255)
LW = 6 * K
OUT_DIR = Path(__file__).resolve().parent.parent / "Portraits"

Box = tuple[float, float, float, float]


def p(*xy: float) -> list[float]:
    return [v * K for v in xy]


def shadow(img: Image.Image, box: Box) -> None:
    sh = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse(p(*box), fill=(0, 0, 0, 110))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(12 * K)))


def finish(img: Image.Image, name: str) -> None:
    img.resize((S, S), Image.LANCZOS).save(OUT_DIR / f"{name}.png")


def beer() -> None:
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    shadow(img, (96, 430, 420, 478))
    d = ImageDraw.Draw(img)
    # handle (behind the body)
    d.rounded_rectangle(p(330, 190, 430, 380), radius=48 * K, fill=(120, 74, 40, 255), outline=OUTLINE, width=LW)
    d.rounded_rectangle(p(352, 220, 404, 350), radius=26 * K, fill=(0, 0, 0, 0), outline=OUTLINE, width=LW)
    # wooden body with staves
    body = p(110, 160, 350, 455)
    d.rounded_rectangle(body, radius=18 * K, fill=(158, 98, 52, 255), outline=OUTLINE, width=LW)
    for x in (150, 190, 230, 270, 310):
        d.line(p(x, 168, x, 447), fill=(124, 76, 40, 255), width=4 * K)
    d.rectangle(p(126, 168, 150, 447), fill=(186, 124, 72, 255))  # sheen
    # iron hoops
    for y in (200, 395):
        d.rectangle(p(108, y, 352, y + 22), fill=(92, 96, 104, 255), outline=OUTLINE, width=4 * K)
    # foam head spilling over the rim
    foam = (246, 238, 214, 255)
    for cx, cy, r in ((140, 150, 44), (196, 128, 52), (258, 132, 50), (314, 150, 44), (230, 160, 40), (128, 186, 22)):
        d.ellipse(p(cx - r, cy - r, cx + r, cy + r), fill=foam, outline=OUTLINE, width=LW)
    for cx, cy, r in ((140, 150, 40), (196, 128, 48), (258, 132, 46), (314, 150, 40), (230, 160, 36)):
        d.ellipse(p(cx - r, cy - r, cx + r, cy + r), fill=foam)
    d.ellipse(p(178, 104, 214, 128), fill=(255, 252, 240, 255))
    finish(img, "T_Drink_MainerBeer")


def wine() -> None:
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    shadow(img, (70, 432, 450, 480))
    d = ImageDraw.Draw(img)
    plum = (104, 34, 76, 255)
    plum_hi = (156, 72, 122, 255)
    # bottle: neck, shoulders, body
    d.rectangle(p(160, 60, 214, 170), fill=plum, outline=OUTLINE, width=LW)
    d.rectangle(p(154, 50, 220, 82), fill=(214, 178, 92, 255), outline=OUTLINE, width=LW)  # gold foil
    d.rounded_rectangle(p(110, 160, 264, 458), radius=60 * K, fill=plum, outline=OUTLINE, width=LW)
    d.rectangle(p(126, 220, 146, 420), fill=plum_hi)
    # label with a berry sprig
    d.rounded_rectangle(p(130, 270, 244, 370), radius=12 * K, fill=(240, 226, 196, 255), outline=OUTLINE, width=4 * K)
    for cx, cy in ((176, 318), (198, 330), (186, 302), (206, 308)):
        d.ellipse(p(cx - 13, cy - 13, cx + 13, cy + 13), fill=(132, 28, 74, 255), outline=OUTLINE, width=3 * K)
    d.line(p(186, 290, 214, 276), fill=(70, 110, 50, 255), width=5 * K)
    # glass: bowl, stem, foot
    d.chord(p(276, 196, 436, 356), 0, 180, fill=(180, 30, 82, 255), outline=OUTLINE, width=LW)
    d.line(p(276, 276, 288, 210), fill=OUTLINE, width=LW)
    d.line(p(436, 276, 424, 210), fill=OUTLINE, width=LW)
    d.line(p(288, 210, 424, 210), fill=OUTLINE, width=LW)
    d.rectangle(p(348, 354, 364, 430), fill=(230, 236, 240, 255), outline=OUTLINE, width=4 * K)
    d.ellipse(p(306, 422, 406, 450), fill=(230, 236, 240, 255), outline=OUTLINE, width=LW)
    d.line(p(296, 226, 300, 262), fill=(255, 255, 255, 200), width=6 * K)
    finish(img, "T_Drink_PersianaWine")


def gin() -> None:
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    shadow(img, (100, 432, 412, 480))
    d = ImageDraw.Draw(img)
    navy = (46, 86, 150, 235)
    navy_hi = (122, 168, 220, 255)
    # stopper and neck
    d.rounded_rectangle(p(214, 44, 298, 96), radius=10 * K, fill=(150, 104, 60, 255), outline=OUTLINE, width=LW)
    d.rectangle(p(226, 92, 286, 150), fill=navy, outline=OUTLINE, width=LW)
    # square-shouldered case bottle
    d.polygon(p(226, 150, 286, 150, 376, 196, 376, 196, 136, 196), fill=navy)
    d.line(p(226, 150, 136, 196), fill=OUTLINE, width=LW)
    d.line(p(286, 150, 376, 196), fill=OUTLINE, width=LW)
    d.rounded_rectangle(p(136, 190, 376, 458), radius=20 * K, fill=navy, outline=OUTLINE, width=LW)
    d.rectangle(p(152, 206, 174, 440), fill=navy_hi)
    # label with an anchor
    d.rounded_rectangle(p(170, 262, 342, 392), radius=10 * K, fill=(240, 232, 210, 255), outline=OUTLINE, width=4 * K)
    a = (36, 58, 104, 255)
    d.ellipse(p(244, 274, 268, 298), outline=a, width=5 * K)
    d.line(p(256, 298, 256, 372), fill=a, width=7 * K)
    d.line(p(232, 312, 280, 312), fill=a, width=6 * K)
    d.arc(p(214, 320, 298, 380), 20, 160, fill=a, width=7 * K)
    # gold rim band
    d.rectangle(p(222, 98, 290, 112), fill=(214, 178, 92, 255))
    finish(img, "T_Drink_AdmiraltyGin")


if __name__ == "__main__":
    beer()
    wine()
    gin()
