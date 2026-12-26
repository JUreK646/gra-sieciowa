#!/usr/bin/env python3
"""
Rysuje teksturę paneli czołowych urządzeń 19" (assets/devices/faceplates.png)
na podstawie tools/blender/device_layout.py.   Uruchom:  python3 tools/make_device_atlas.py
"""
import os, sys, random
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
sys.path.insert(0, os.path.join(ROOT, 'tools', 'blender'))
import device_layout as L  # noqa: E402

FONT_DIR = os.path.join(ROOT, 'assets', 'fonts')
P = L.PX_PER_MM


def font(size_mm, bold=False):
    f = 'Inter-Bold.ttf' if bold else 'Inter-SemiBold.ttf'
    return ImageFont.truetype(os.path.join(FONT_DIR, f), max(8, int(size_mm * P)))


def luminance(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def draw_device(img, d, did, rect):
    x0, y0, w, h = rect
    face = d['face']
    dark = luminance(face) < 110
    ink = (230, 232, 236) if dark else (30, 32, 36)
    dim = (150, 154, 160) if dark else (90, 92, 98)
    # tło ze szczotkowanym metalem
    arr = np.zeros((h, w, 3), np.float32)
    arr[:] = face
    noise = np.random.default_rng(hash(did) & 0xffff).normal(0, 1, (1, w)).repeat(h, 0) * 3.0
    noise += np.random.default_rng(7).normal(0, 1, (h, w)) * 1.5
    arr += noise[..., None]
    img.paste(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)), (x0, y0))
    g = ImageDraw.Draw(img)
    H_mm = d['units'] * L.U_MM

    def px(x, y):  # mm (od lewego dolnego rogu) -> piksele obrazu
        return x0 + x * P, y0 + (H_mm - y) * P

    def rect_mm(x, y, ww, hh, fill=None, outline=None, width=1):
        a = px(x, y + hh)
        b = px(x + ww, y)
        g.rectangle([a, b], fill=fill, outline=outline, width=width)

    def text_mm(x, y, s, size=3.2, color=None, bold=False, anchor='lm'):
        g.text(px(x, y), s, fill=color or ink, font=font(size, bold), anchor=anchor)

    # fazy krawędzi
    g.line([px(0, H_mm - 0.3), px(L.PANEL_W, H_mm - 0.3)], fill=tuple(min(255, c + 40) for c in face), width=2)
    g.line([px(0, 0.3), px(L.PANEL_W, 0.3)], fill=tuple(max(0, c - 40) for c in face), width=2)
    # uszy montażowe z otworami
    for ex in (0, L.PANEL_W - 17):
        rect_mm(ex, 0, 17, H_mm, fill=tuple(max(0, c - 18) for c in face))
        for k in range(d['units']):
            for yy in (6.35, L.U_MM - 6.35):
                cx, cy = px(ex + 8.5, k * L.U_MM + yy)
                r = 3.2 * P
                g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(14, 14, 16))
                g.ellipse([cx - r * 0.55, cy - r * 0.55, cx + r * 0.55, cy + r * 0.55], fill=(120, 122, 126))
    ex = d.get('extra', [])
    # logo / nazwa
    if d['brand']:
        text_mm(24, H_mm - 10 if d['units'] > 1 else H_mm / 2, d['brand'], 4.6 if d['units'] > 1 else 3.6, ink, True)
    # dodatki
    if 'vents' in ex:
        for i in range(18):
            rect_mm(120 + i * 8, 10, 4, H_mm - 22, fill=tuple(max(0, c - 25) for c in face))
    if 'lcd' in ex:
        rect_mm(330, 30, 70, 30, fill=(20, 22, 20), outline=(90, 90, 92), width=3)
        rect_mm(334, 34, 62, 22, fill=(120, 170, 60))
        text_mm(337, 50, '230V  OK', 3.4, (20, 40, 10), True)
        text_mm(337, 40, 'OBC. 32%  BAT 100%', 2.6, (20, 40, 10))
    if 'buttons' in ex:
        for i, lab in enumerate(('ON', 'OFF', 'TEST')):
            cx, cy = px(420 + i * 14, 45)
            r = 4.5 * P
            g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(60, 62, 66), outline=(150, 150, 150), width=2)
            text_mm(420 + i * 14, 34, lab, 2.2, dim, anchor='mm')
    if 'drives' in ex:
        for i in range(4):
            bx = 130 + i * 62
            rect_mm(bx, 8, 58, 26, fill=(34, 35, 38), outline=(100, 102, 106), width=2)
            rect_mm(bx + 4, 12, 30, 4, fill=(70, 72, 76))
            text_mm(bx + 40, 26, f'HDD{i}', 2.6, dim)
    if 'cdrom' in ex:
        rect_mm(130, 50, 140, 20, fill=(40, 41, 44), outline=(110, 110, 112), width=2)
        rect_mm(140, 58, 100, 3, fill=(15, 15, 16))
        text_mm(250, 60, 'CD-ROM 48×', 2.6, dim)
    if 'console' in ex:
        for i, lab in enumerate(('CONSOLE', 'AUX')):
            rect_mm(150 + i * 30, 14, 11.7, 13.6, fill=(18, 18, 20), outline=(140, 140, 140), width=2)
            text_mm(156 + i * 30, 33, lab, 2.4, dim, anchor='mm')
    if 'e1stub' in ex:
        rect_mm(250, 14, 11.7, 13.6, fill=(18, 18, 20), outline=(150, 150, 150), width=2)
        text_mm(256, 33, 'E1 LINIA', 2.4, ink, anchor='mm')
    if 'boards' in ex:
        # karty: procesor, E1 i karta CPRI (12 portów w dwóch rzędach) – uchwyty poza polem gniazd
        for lab, bx, hx in (('CPU', 130, 180), ('E1', 200, 236), ('CPRI 0–11', 288, 452)):
            rect_mm(bx, 4, 2, H_mm - 8, fill=(110, 112, 116))
            text_mm(bx + 6, H_mm - 30, lab, 2.8, ink, True)
            rect_mm(hx, 8, 6, H_mm - 16, fill=(130, 132, 136), outline=(80, 80, 82))   # uchwyt karty
    if 'fans' in ex:
        for i in range(2):
            cx, cy = px(30 + i * 34, 30)
            for rr in (13, 10, 7, 4):
                r = rr * P
                g.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(60, 62, 66), width=3)
    if 'rectifiers' in ex:
        for i in range(3):   # trzy moduły prostownicze (węższe – obok kolumn wyjść RRU 4–12)
            bx = 14 + i * 88
            rect_mm(bx, 4, 80, H_mm - 8, fill=(150, 152, 156), outline=(90, 92, 96), width=3)
            for k in range(8):
                rect_mm(bx + 8 + k * 8, 30, 4, 40, fill=(70, 72, 76))
            rect_mm(bx + 6, 10, 18, 12, fill=(110, 112, 116))
            text_mm(bx + 26, 16, f'REC {i + 1} −48V', 2.4, (30, 32, 36), True)
            cx, cy = px(bx + 73, 16)
            r = 2.2 * P
            g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(60, 200, 80))
    if 'batlabel' in ex:
        rect_mm(40, 30, 280, 60, fill=(230, 200, 40))
        text_mm(50, 75, '48 V  100 Ah', 7.0, (20, 20, 20), True)
        text_mm(50, 55, 'AKUMULATOR KWASOWO-OŁOWIOWY · VRLA', 3.0, (20, 20, 20), True)
        text_mm(50, 42, '⚠ Uwaga: wysoki prąd zwarcia', 3.0, (120, 20, 10), True)
    if 'portleds' in ex:
        for i in range(8):
            for row in range(2):
                cx, cy = px(150 + i * 19 + 5.85, 36.0 if row == 0 else 6.0)
                r = 0.9 * P
                g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(30, 90, 40))
    # gniazda
    for pid, pname, kind, x, y in d['ports']:
        if kind == 'rj45':
            w_, h_ = L.RJ45
            rect_mm(x - w_ / 2, y - h_ / 2, w_, h_, fill=(10, 10, 12), outline=(170, 170, 172) if dark else (40, 40, 44), width=2)
            rect_mm(x - 3, y + h_ / 2 - 3.2, 6, 2.6, fill=(40, 40, 44))   # wycięcie na zatrzask
            for k in range(8):
                rect_mm(x - 4.2 + k * 1.2, y - h_ / 2 + 1.0, 0.5, 2.2, fill=(190, 160, 70))   # styki
        elif kind == 'ac':
            cx, cy = px(x, y)
            r = L.CEE / 2 * P
            g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(30, 90, 190), outline=(200, 210, 230), width=3)
            r2 = r * 0.7
            g.ellipse([cx - r2, cy - r2, cx + r2, cy + r2], fill=(15, 40, 90))
            for a in (90, 210, 330):
                import math
                bx, by = cx + math.cos(math.radians(a)) * r * 0.42, cy - math.sin(math.radians(a)) * r * 0.42
                rb = r * 0.12
                g.ellipse([bx - rb, by - rb, bx + rb, by + rb], fill=(200, 190, 120))
        elif kind == 'sfp':
            w_, h_ = L.SFP
            rect_mm(x - w_ / 2, y - h_ / 2, w_, h_, fill=(150, 152, 156), outline=(200, 202, 206), width=2)
            rect_mm(x - w_ / 2 + 1.2, y - h_ / 2 + 1.2, w_ - 2.4, h_ - 2.4, fill=(12, 12, 14))
        else:
            w_, h_ = L.POWER
            rect_mm(x - w_ / 2, y - h_ / 2, w_, h_, fill=(30, 30, 32), outline=(160, 160, 160), width=2)
            for k, col in enumerate(((200, 40, 30), (25, 25, 28))):
                cx, cy = px(x - 4 + k * 8, y)
                r = 2.6 * P
                g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col, outline=(200, 200, 200), width=2)
        label = pname if did not in ('switch', 'patch') else pname.split(' ')[-1]
        if did == 'psu' and kind == 'power':
            label = {'dc1': 'A', 'dc2': 'B', 'bat': 'BAT'}.get(pid, pid.upper())
        if kind == 'sfp':
            label = pid.upper()
        if did == 'patch' and pid in ('office', 'tower'):
            label = '1 BIURO' if pid == 'office' else '2 WIEŻA'
        ly = y + (L.RJ45[1] / 2 + 3.5 if did != 'switch' else (8.6 if y > 20 else -8.6))
        if kind == 'ac':
            ly = y - L.CEE / 2 - 3.0
        if did == 'switch':
            ly = y + 9.0 if y > 20 else y - 9.0
        text_mm(x, ly, label, 2.2 if did in ('switch', 'patch', 'ddf') else 2.4, dim, anchor='mm')
    # diody
    for lx, ly, col, lab in d['leds']:
        c = {'green': (60, 200, 80), 'amber': (230, 150, 30), 'off': (60, 60, 60)}[col]
        cx, cy = px(lx, ly)
        r = 1.5 * P
        g.ellipse([cx - r, cy - r, cx + r, cy + r], fill=c)
        if lab:
            text_mm(lx, ly - 5, lab, 2.0, dim, anchor='mm')


def main():
    img = Image.new('RGB', (L.ATLAS_W, L.ATLAS_H), (40, 40, 42))
    for did, rect in L.atlas_layout().items():
        draw_device(img, L.DEVICES[did], did, rect)
    g = ImageDraw.Draw(img)
    for name, (x, y, w, h, bg, fg, txt) in L.LABELS.items():
        g.rectangle([x, y, x + w - 1, y + h - 1], fill=bg)
        size = int(h * 0.62)
        f = ImageFont.truetype(os.path.join(FONT_DIR, 'InterDisplay-Bold.ttf'), size)
        while g.textlength(txt, font=f) > w * 0.9 and size > 10:
            size -= 4
            f = ImageFont.truetype(os.path.join(FONT_DIR, 'InterDisplay-Bold.ttf'), size)
        if name.startswith('plate'):   # polska tablica: niebieski pasek UE z „PL”, ramka
            g.rectangle([x, y, x + w - 1, y + h - 1], outline=(30, 30, 30), width=6)
            g.rectangle([x + 6, y + 6, x + 70, y + h - 7], fill=(0, 51, 153))
            fs = ImageFont.truetype(os.path.join(FONT_DIR, 'Inter-Bold.ttf'), 30)
            g.text((x + 38, y + h - 30), 'PL', fill=(255, 255, 255), font=fs, anchor='mm')
            for k in range(12):
                import math as _m
                a_ = k / 12 * 6.283
                g.ellipse([x + 38 + 18 * _m.cos(a_) - 2, y + 38 + 18 * _m.sin(a_) - 2, x + 38 + 18 * _m.cos(a_) + 2, y + 38 + 18 * _m.sin(a_) + 2], fill=(255, 204, 0))
            g.text((x + 70 + (w - 70) / 2, y + h / 2), txt, fill=fg, font=f, anchor='mm')
            continue
        if name == 'iveco':   # atrapa: poziome żebra + litery
            for k in range(5):
                g.rectangle([x, y + 8 + k * 21, x + w, y + 14 + k * 21], fill=(42, 43, 46))
        g.text((x + w / 2, y + h / 2), txt, fill=fg, font=f, anchor='mm')
    out = os.path.join(ROOT, 'assets', 'devices')
    os.makedirs(out, exist_ok=True)
    img.save(os.path.join(out, 'faceplates.png'), optimize=True)
    print('zapisano', os.path.join(out, 'faceplates.png'))


if __name__ == '__main__':
    random.seed(1)
    main()
