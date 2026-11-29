import json, glob, sys
from PIL import Image, ImageDraw, ImageFont
TK = sys.argv[1]; OUT = sys.argv[2]
FONT = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf', 15)
BOLD = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf', 15)
CW = round(FONT.getlength('M')); CH = 19
ROWS = [0, 1, 2, 3, 4, 5, 6, 15]   # message line, map, HP
COLS = 64
BG = (12, 12, 16); RED = (255, 90, 90); GRN = (110, 220, 110); GREY = (170, 170, 170)

def load(prefix):
    d = glob.glob(f'{TK}/{prefix}-play-bounce-*/rec')[0]
    frames = [json.loads(l) for l in open(f'{d}/frames.jsonl')]
    msgs = [json.loads(l) for l in open(f'{d}/messages.jsonl')]
    scr = [(32, 1)] * (80 * 24); out = []
    for f in frames:
        if f['full']: scr = [(32, 1)] * (f['width'] * f['height'])
        for i, ch, at in f['cells']: scr[i] = (ch, at)
        out.append(dict(turn=f['turn'], depth=f['depth'], dead=f['dead'], hp=f['hp'],
                        scr=list(scr), pal=f.get('palette') or out[-1]['pal'] if out else f['palette'], idx=f['index']))
    return out, msgs

def state(frames, msgs, t):
    cur = None
    for f in frames:
        if f['turn'] > t: break
        if f['depth'] != 5: break
        if ''.join(chr(c) for c, _ in f['scr'][80:85]) != 'Human': continue
        cur = f
    last = cur['idx']
    notes = [m['text'] for m in msgs if m['frame'] <= last and m['text'].startswith('#')]
    forgets = sum('Forgetting a monster' in n for n in notes)
    note = next((n for n in reversed(notes) if 'Forgetting' in n or 'Flowing toward up-stairs' in n), '')
    left = any(f['depth'] != 5 and f['turn'] <= t for f in frames)
    return cur, forgets, note, left

def panel(title, sub, frames, msgs, t):
    cur, forgets, note, left = state(frames, msgs, t)
    W = COLS * CW + 20; H = (len(ROWS) + 5) * CH + 20
    im = Image.new('RGB', (W, H), BG); dr = ImageDraw.Draw(im)
    dr.text((10, 6), title, font=BOLD, fill=(255, 255, 255))
    dr.text((10, 6 + CH), sub, font=FONT, fill=GREY)
    y0 = 10 + 2 * CH + 6
    pal = cur['pal']
    for r, row in enumerate(ROWS):
        for c in range(COLS):
            ch, at = cur['scr'][row * 80 + c]
            if ch == 32: continue
            col = tuple(pal[at]) if at < len(pal) else (255, 255, 255)
            dr.text((10 + c * CW, y0 + r * CH), chr(ch), font=FONT, fill=col)
    y = y0 + len(ROWS) * CH + 6
    dr.text((10, y), f'game turn {cur["turn"]:4d}   forgot the worm: {forgets:2d}x', font=FONT,
            fill=RED if forgets else GREY)
    dr.text((10, y + CH), note[:COLS], font=FONT, fill=RED if 'Forgetting' in note else GREY)
    if any(f['dead'] and f['turn'] <= t for f in frames):
        dr.text((10, y + 2 * CH), 'DIED - killed by the green worm masses', font=BOLD, fill=RED)
    elif left:
        dr.text((10, y + 2 * CH), 'TOOK THE STAIRS - alive', font=BOLD, fill=GRN)
    return im

B = load('base'); F = load('fix')
end = max(f['turn'] for f in B[0])
imgs = []
for t in list(range(1, end + 1, 10)) + [end]:
    a = panel('base 574b618c3', 'torch lights radius 1, borg assumes 2', *B, t)
    b = panel('fix d8d31359e', 'light map = engine light', *F, t)
    im = Image.new('RGB', (a.width + b.width + 6, a.height), (60, 60, 70))
    im.paste(a, (0, 0)); im.paste(b, (a.width + 6, 0)); imgs.append(im)
dur = [180] * (len(imgs) - 1) + [4000]
imgs[0].save(OUT, save_all=True, append_images=imgs[1:], duration=dur, loop=0, optimize=True)
print(len(imgs), 'frames', imgs[0].size)
