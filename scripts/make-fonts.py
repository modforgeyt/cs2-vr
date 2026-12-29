#!/usr/bin/env python3
"""Makes the menus' four typefaces: smaller copies of Saira and Noto Sans, under names of their own.

    python scripts/make-fonts.py <folder with the original .ttf files>

The originals are the ones Google Fonts has, under the SIL Open Font License 1.1. That license
asks a changed copy of Saira to go by another name, so all four do. Needs fonttools and brotli.
It writes window/fonts.css for the window on the PC, and src/AfxHookSource2/MirvVrFonts.inl for
the headset.
"""
import base64
import io
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

HERE = Path(__file__).resolve().parent.parent
LATIN = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [0x2013, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2122, 0x2212]
MORE = LATIN + list(range(0x100, 0x180))
FONTS = [
    ('SairaCondensed_600SemiBold.ttf', 'Vrmenu Caps', 'Caps', LATIN),        # values, titles, buttons
    ('SairaSemiCondensed_700Bold.ttf', 'Vrmenu Wide', 'Wide', LATIN),        # tabs and small capitals
    ('NotoSans_400Regular.ttf', 'Vrmenu Text', 'Text', MORE),                # what a row is called
    ('NotoSans_600SemiBold.ttf', 'Vrmenu Strong', 'Strong', MORE),
]


def small(path, family, letters):
    font = TTFont(path, recalcTimestamp=False)
    options = subset.Options(layout_features=['kern', 'liga', 'mark', 'ccmp', 'tnum'], notdef_outline=True, name_IDs=['*'], hinting=False)
    s = subset.Subsetter(options)
    s.populate(unicodes=letters)
    s.subset(font)
    names = font['name']
    kept = {i: names.getDebugName(i) for i in (0, 13, 14)}
    names.names = []
    said = {1: family, 2: 'Regular', 3: family + ' 1', 4: family, 5: 'Version 1.000', 6: family.replace(' ', '') + '-Regular', **{k: v for k, v in kept.items() if v}}
    for i, text in said.items():
        names.setName(text, i, 3, 1, 0x409)
    # One face to a family, so that nobody makes it fatter by himself.
    font['OS/2'].usWeightClass = 400
    font['OS/2'].fsSelection = (font['OS/2'].fsSelection & ~0x21) | 0x40
    font['head'].macStyle = 0
    return font


def packed(font, flavor):
    font.flavor = flavor
    out = io.BytesIO()
    font.save(out)
    return out.getvalue()


def main():
    given = Path(sys.argv[1])
    css = ['/* Made by scripts/make-fonts.py. Smaller copies of Saira (The Saira Project Authors) and Noto Sans',
           '   (The Noto Project Authors), SIL Open Font License 1.1: see THIRD-PARTY.md. */']
    code = ['// Made by scripts/make-fonts.py out of Saira and Noto Sans, SIL Open Font License 1.1: see',
            '// THIRD-PARTY.md. Part of MirvVrText.cpp.', '']
    for name, family, short, letters in FONTS:
        found = next(given.rglob(name))
        web = packed(small(found, family, letters), 'woff2')
        css.append("@font-face{font-family:'%s';font-display:block;src:url(data:font/woff2;base64,%s) format('woff2')}" % (family, base64.b64encode(web).decode()))
        plain = packed(small(found, family, letters), None)
        if len(sys.argv) > 2:
            for data, end in ((web, 'woff2'), (plain, 'ttf')):
                (Path(sys.argv[2]) / (family.replace(' ', '') + '.' + end)).write_bytes(data)
        padded = plain + b'\0' * (-len(plain) % 4)
        words = [int.from_bytes(padded[i:i + 4], 'little') for i in range(0, len(padded), 4)]
        code.append('const unsigned kFont%s[] = {' % short)
        code += ['    ' + ' '.join('0x%x,' % w for w in words[i:i + 16]) for i in range(0, len(words), 16)]
        code += ['};', 'const unsigned kFont%sSize = %d;' % (short, len(plain)), '']
        print(family, len(plain), len(web))
    (HERE / 'window/fonts.css').write_text('\n'.join(css) + '\n', encoding='utf-8', newline='\n')
    (HERE / 'src/AfxHookSource2/MirvVrFonts.inl').write_text('\n'.join(code), encoding='utf-8', newline='\n')


main()
