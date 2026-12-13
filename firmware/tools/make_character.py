# Turns pictures and animated GIFs into alarm_clock/character.h, so the clock can show them.
# Every file becomes one character; tap the character on the clock to switch.
#
#   python make_character.py                (uses every GIF and PNG in firmware/character/, in name order)
#   python make_character.py one.gif two.png
#
# A transparent background is kept. A solid background (for example black)
# is cut away, starting from the picture's edge, so dark parts inside the
# character stay. Each picture is trimmed to its visible part and saved in
# two sizes: small for the clock screen, large for the ringing screen.
# Long animations are thinned out until everything fits in the flash.
# tools/character_preview.png shows what each character turned into.
# Delete character.h to go back to no characters.
import glob
import os
import sys
from PIL import Image, ImageSequence

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'alarm_clock', 'character.h')
PREVIEW = os.path.join(HERE, 'character_preview.png')
SIZES = {'S': (104, 72), 'L': (130, 98)}     # largest width, height in pixels
MAX_FRAMES = 48                              # longer animations are thinned out
FLASH_BUDGET = 11 * 1024 * 1024              # bytes for all characters (partitions.csv gives the app 14 MB)
WORK_SIZE = 300                              # pictures are shrunk to this before the background is cut
BG_TOLERANCE = 60                            # how far a pixel may differ from the corner colour


def spread(start, ok, w, h):
    """All pixels reachable from `start` through pixels where ok[i] is true."""
    seen = bytearray(w * h)
    stack = [i for i in start if ok[i]]
    for i in stack:
        seen[i] = 1
    while stack:
        i = stack.pop()
        x = i % w
        for j in (i - w, i + w, i - 1 if x else -1, i + 1 if x < w - 1 else -1):
            if 0 <= j < w * h and not seen[j] and ok[j]:
                seen[j] = 1
                stack.append(j)
    return seen


def cut_background(img):
    """Makes the background transparent, if the picture has no transparency of its own.

    The background is whatever touches the picture's edge and looks like the
    top-left corner. When that corner is dark, a dark greyish floor and shadow
    count as background too. Around a single character, small leftover specks
    are dropped; a scene made of many separate things is kept whole.
    """
    if img.getchannel('A').getextrema()[0] < 255:
        return img
    w, h = img.size
    data = list(img.getdata())
    bg = data[0]
    dark = max(bg[:3]) < 40

    def is_bg(p):
        r, g, b = p[:3]
        if dark:
            return max(r, g, b) < 100 and max(r, g, b) - min(r, g, b) < 40 and r <= b + 10
        return abs(r - bg[0]) + abs(g - bg[1]) + abs(b - bg[2]) <= BG_TOLERANCE

    ok = [is_bg(p) for p in data]
    border = [x for x in range(w)] + [(h - 1) * w + x for x in range(w)] + \
             [y * w for y in range(h)] + [y * w + w - 1 for y in range(h)]
    gone = spread(border, ok, w, h)

    # keep the big connected pieces of what is left, drop the specks
    left = [not g for g in gone]
    todo, pieces = bytearray(gone), []
    for i in range(w * h):
        if not todo[i]:
            piece = spread([i], left, w, h)
            idx = [k for k in range(w * h) if piece[k] and not todo[k]]
            for k in idx:
                todo[k] = 1
            pieces.append(idx)
    biggest = max((len(p) for p in pieces), default=0)
    scene = biggest < 0.6 * sum(len(p) for p in pieces)
    keep = bytearray(w * h)
    for p in pieces:
        if scene or len(p) >= biggest * 0.05:
            for k in p:
                keep[k] = 1
    img.putdata([data[i] if keep[i] else (0, 0, 0, 0) for i in range(w * h)])
    return img


def thin(frames, times, most):
    """Keeps at most `most` frames, spread evenly; a kept frame takes over the time of the skipped ones."""
    n = len(frames)
    if n <= most:
        return frames, times
    picks = [i * n // most for i in range(most)]
    bounds = picks[1:] + [n]
    return [frames[i] for i in picks], [sum(times[a:b]) for a, b in zip(picks, bounds)]


def load(src):
    """One picture or GIF -> its frames (background cut, trimmed) and their times in ms."""
    frames, times = [], []
    for f in ImageSequence.Iterator(Image.open(src)):
        times.append(max(20, int(f.info.get('duration', 100) or 100)))
        frames.append(f.convert('RGBA'))
    frames, times = thin(frames, times, MAX_FRAMES)
    for i, f in enumerate(frames):
        if max(f.size) > WORK_SIZE:
            k = WORK_SIZE / max(f.size)
            f = f.resize((round(f.width * k), round(f.height * k)), Image.LANCZOS)
        frames[i] = cut_background(f)

    box = None                                   # one trim box for all frames, so the animation stays steady
    for f in frames:
        b = f.getchannel('A').getbbox()
        if b:
            box = b if not box else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    if not box:
        return None, None
    return [f.crop(box) for f in frames], times


def sizes(frame):
    """Pixel size of a character in each of SIZES."""
    out = {}
    for tag, (mw, mh) in SIZES.items():
        s = min(mw / frame.width, mh / frame.height)
        out[tag] = (max(1, round(frame.width * s)), max(1, round(frame.height * s)))
    return out


def emit(name, values, per_line, fmt):
    lines = [', '.join(fmt % v for v in values[i:i + per_line]) for i in range(0, len(values), per_line)]
    return 'static const %s[] PROGMEM = {\n  %s\n};\n' % (name, ',\n  '.join(lines))


def main():
    sys.stdout.reconfigure(errors='replace')
    if len(sys.argv) > 1:
        found = sys.argv[1:]
    else:
        folder = os.path.join(HERE, '..', 'character')
        found = sorted(glob.glob(os.path.join(folder, '*.gif')) + glob.glob(os.path.join(folder, '*.png')))
        if not found:
            sys.exit('Put a GIF or PNG in firmware/character/ first')

    chars = []
    for src in found:
        frames, times = load(src)
        if not frames:
            print('skipped %s: nothing left after cutting the background' % os.path.basename(src))
            continue
        dims = sizes(frames[0])
        chars.append({'src': src, 'frames': frames, 'times': times, 'dims': dims,
                      'cost': 3 * sum(w * h for w, h in dims.values())})   # bytes per frame

    most = MAX_FRAMES                            # thin the long animations until everything fits
    while most > 2 and sum(min(len(c['frames']), most) * c['cost'] for c in chars) > FLASH_BUDGET:
        most -= 1
    total = 0

    out = ['// Made by tools/make_character.py\n#pragma once\n',
           '// one character: animation frames in two sizes (S = clock screen, L = ringing screen)\n'
           'struct CharDef {\n  uint8_t frames; uint16_t totalMs; const uint16_t* ms;\n'
           '  uint8_t sw, sh, lw, lh;\n  const uint16_t* srgb; const uint8_t* sa; const uint16_t* lrgb; const uint8_t* la;\n};\n']
    rows = []
    for n, c in enumerate(chars):
        frames, times = thin(c['frames'], c['times'], most)
        out.append('// %s' % os.path.basename(c['src']).encode('ascii', 'replace').decode())
        out.append(emit('uint16_t C%d_MS' % n, [min(t, 65535) for t in times], 16, '%d'))
        for tag, (w, h) in c['dims'].items():
            rgb, alpha = [], []
            for f in frames:
                for r, g, b, a in f.resize((w, h), Image.LANCZOS).getdata():
                    rgb.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
                    alpha.append(a)
            out.append(emit('uint16_t C%d_%s_RGB' % (n, tag), rgb, 16, '0x%04X'))
            out.append(emit('uint8_t C%d_%s_A' % (n, tag), alpha, 24, '%d'))
        (sw, sh), (lw, lh) = c['dims']['S'], c['dims']['L']
        rows.append('  {%d, %d, C%d_MS, %d, %d, %d, %d, C%d_S_RGB, C%d_S_A, C%d_L_RGB, C%d_L_A}' % (
            len(frames), min(sum(times), 65535), n, sw, sh, lw, lh, n, n, n, n))
        total += len(frames) * c['cost']
        print('%d: %s, %d frame(s), %d KB' % (n + 1, os.path.basename(c['src']), len(frames), len(frames) * c['cost'] // 1024))
    out.append('#define CHAR_COUNT %d\nstatic const CharDef CHARS[CHAR_COUNT] = {\n%s\n};\n' % (len(rows), ',\n'.join(rows)))
    with open(OUT, 'w', newline='\n') as f:
        f.write('\n'.join(out))
    print('wrote %s: %d character(s), %d KB of flash' % (os.path.normpath(OUT), len(rows), total // 1024))

    # contact sheet: each character's first frame, large size, on black and on blue
    if chars:
        cw, ch = SIZES['L']
        sheet = Image.new('RGB', (len(chars) * (cw + 6), 2 * (ch + 6)), (60, 60, 60))
        for n, c in enumerate(chars):
            f = c['frames'][0].resize(c['dims']['L'], Image.LANCZOS)
            for row, bg in enumerate(((0, 0, 0), (46, 155, 240))):
                cell = Image.new('RGB', (cw, ch), bg)
                cell.paste(f, ((cw - f.width) // 2, ch - f.height), f)
                sheet.paste(cell, (n * (cw + 6) + 3, row * (ch + 6) + 3))
        sheet.save(PREVIEW)


main()
