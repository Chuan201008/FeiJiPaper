#!/usr/bin/env python3
"""把 src/icon_src.png（白底线稿）转成透明底镂空风格，并生成多尺寸 icon.ico。"""
from PIL import Image, ImageFilter

import os

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'src', 'icon_src.png')
ICO = os.path.join(HERE, 'src', 'icon.ico')

def cutout(im):
    """白底 -> 透明底：按每像素最暗通道判定线稿，白底全透明，线条/填充保持不透明。"""
    rgb = im.convert('RGB')
    w, h = rgb.size
    px = rgb.load()
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    o = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            m = min(r, g, b)
            a = (252 - m) / 16.0
            if a <= 0.0:
                continue
            if a > 1.0:
                a = 1.0
            o[x, y] = (r, g, b, int(round(a * 255)))
    return out

def trim_square(im, pad_ratio=0.06):
    bbox = im.getbbox()
    im = im.crop(bbox)
    w, h = im.size
    side = int(max(w, h) * (1 + pad_ratio * 2))
    canvas = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    canvas.paste(im, ((side - w) // 2, (side - h) // 2), im)
    return canvas

art = trim_square(cutout(Image.open(SRC)))
master = art.resize((1024, 1024), Image.LANCZOS)
master.save('/tmp/icon_preview.png')

# 小尺寸专用亮绿：深墨绿(#22452E)在深灰任务栏上几乎看不见，<=32px 换成这个绿
LIGHT_GREEN = (78, 148, 100)


def brighten_ink(im):
    """把深绿线稿换成亮绿（黄色叶片和透明度不动），只用于小尺寸。"""
    im = im.copy()
    px = im.load()
    w, h = im.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a and g > r and g > b and max(r, g, b) < 150:
                px[x, y] = (LIGHT_GREEN[0], LIGHT_GREEN[1], LIGHT_GREEN[2], a)
    return im


def frame(size):
    """<=32px 换亮绿（否则任务栏上看不清）；>=40px 保持原图配色，不改线条粗细。"""
    im = master.resize((size, size), Image.LANCZOS)
    if size <= 32:
        im = brighten_ink(im)
    return im

sizes = [256, 128, 64, 48, 40, 32, 24, 16]
frames = [frame(s) for s in sizes]
frames[0].save(ICO, format='ICO', sizes=[(s, s) for s in sizes],
               append_images=frames[1:])
print('icon.ico ok, master', master.size, 'bbox', art.size)
