# makes the ground tops that are turned a random way per metre (grass 0, dirt 2, sand 4, snow 10) join in every turn:
# in a thin band along the edges every pixel takes the colour of one fixed pixel of its 8 turned/mirrored places (no blur: the pixels
# stay sharp), so all four edges are the same and read the same both ways; inside, the picture is untouched. Run once, then tools/gen_pbr.py. Writes data/cm.png.
import numpy as np
from PIL import Image
T, TILES, B = 30, [0, 2, 4, 10], 16
im = np.asarray(Image.open('data/cm.png').convert('RGBA')).astype(np.float32) / 255.0
TW = im.shape[0] // T
lin = lambda c: np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
srgb = lambda c: np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.clip(c, 0, 1), 1 / 2.4) - 0.055)
B = 4
def orbit(y, x, n):   # the 8 places a pixel goes under the square's turns and mirrors
    p = []; a, b = y, x
    for k in range(4):
        p.append((a, b)); p.append((a, n - 1 - b)); a, b = b, n - 1 - a
    return p
for t in TILES:
    x0, y0 = (t % T) * TW, (t // T) * TW
    tile = im[y0:y0 + TW, x0:x0 + TW].copy(); out = tile.copy(); done = np.zeros((TW, TW), bool)
    for y in range(TW):
        for x in range(TW):
            if done[y, x] or min(x, y, TW - 1 - x, TW - 1 - y) >= B: continue
            orb = orbit(y, x, TW); src = min(orb)
            for (a, b) in orb: out[a, b] = tile[src]; done[a, b] = True
    im[y0:y0 + TW, x0:x0 + TW] = out
Image.fromarray((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA').save('data/cm.png')
print('done', TILES)
