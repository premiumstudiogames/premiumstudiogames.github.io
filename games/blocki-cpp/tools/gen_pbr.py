# makes the blocks' PBR maps from the original's pictures (data/cm.png, 30 x 30 tiles of 100 px) and their names (data/mats.json):
#   data/cm_n.png  normal map (RGB, tangent space: x right, y down in the picture) + height (A)
#   data/cm_s.png  R roughness, G metalness, B cavity (small hollows: less light), A 255
# Each tile repeats: the maps are made with wrap-around, so block faces join without seams. Run: python3 tools/gen_pbr.py
import json, numpy as np
from PIL import Image
from scipy import ndimage
T = 30
im = np.asarray(Image.open('data/cm.png').convert('RGBA')).astype(np.float32) / 255.0
TW = im.shape[0] // T
mats = json.load(open('data/mats.json', encoding='utf8'))
names = {}
for e in mats:
    if e and 't' in e:
        for t in e['t']: names.setdefault(t, e['n'])
# a material for a name: roughness, metalness, bump strength (first rule that matches)
RULES = [
    (['متأكسد'], (0.55, 0.6, 0.9)), (['نذرايت'], (0.38, 1.0, 0.8)),
    (['خام'], (0.82, 0.0, 1.25)),
    (['حديد', 'ذهب', 'نحاس', 'سبيكة', 'معدن', 'ألومنيوم', 'فولاذ'], (0.28, 1.0, 0.5)),
    (['جليد'], (0.04, 0.0, 0.25)), (['زجاج', 'بلورة'], (0.03, 0.0, 0.15)),
    (['ألماس', 'زمرد', 'أميثيست'], (0.12, 0.0, 0.5)), (['أوبسيديان'], (0.1, 0.0, 0.5)),
    (['مزجج'], (0.18, 0.0, 0.45)), (['مصقول', 'كوارتز', 'بريزمارين'], (0.3, 0.0, 0.45)),
    (['كونكريت', 'خرسانة'], (0.7, 0.0, 0.5)), (['بودرة', 'رمل', 'رملي'], (0.92, 0.0, 0.7)),
    (['ثلج'], (0.55, 0.0, 0.5)), (['صوف', 'سجاد'], (1.0, 0.0, 0.6)),
    (['اسفلت', 'طريق'], (0.9, 0.0, 0.6)), (['طوب', 'طوبة'], (0.85, 0.0, 1.3)),
    (['طين'], (0.8, 0.0, 0.6)),
    (['حجر', 'أنديزيت', 'ديوريت', 'جرانيت', 'توف', 'كالسايت', 'بازلت', 'سليت', 'مرصوف', 'ديب'], (0.82, 0.0, 1.2)),
    (['جذع', 'ألواح', 'خشب', 'رف'], (0.7, 0.0, 1.0)), (['أوراق'], (0.6, 0.0, 0.8)),
    (['عشب'], (0.78, 0.0, 0.9)), (['تراب', 'طحلبي'], (0.95, 0.0, 0.9)),
    (['عسل', 'سلايم'], (0.15, 0.0, 0.3)), (['فانوس', 'متوهج'], (0.4, 0.0, 0.6)),
]
METAL_ORES = ['حديد', 'ذهب', 'نحاس', 'ألماس', 'زمرد', 'لازورد']
def matOf(n):
    for keys, v in RULES:
        if any(k in n for k in keys): return v
    return (0.8, 0.0, 0.8)
N = np.zeros((T * TW, T * TW, 4), np.float32); Sm = np.zeros((T * TW, T * TW, 4), np.float32)
for t in range(T * T):
    x0, y0 = (t % T) * TW, (t // T) * TW
    tile = im[y0:y0 + TW, x0:x0 + TW]
    n = names.get(t, ''); rough, metal, bump = matOf(n)
    lum = tile[..., 0] * 0.2126 + tile[..., 1] * 0.7152 + tile[..., 2] * 0.0722
    # height: brighter = higher (pixel art: the light parts stand out), smoothed a little; wrap so tiles repeat
    h = ndimage.gaussian_filter(lum, 1.1, mode='wrap'); h = (h - h.min()) / max(h.max() - h.min(), 1e-4)
    gx = ndimage.sobel(h, axis=1, mode='wrap') / 8.0; gy = ndimage.sobel(h, axis=0, mode='wrap') / 8.0
    k = bump * 5.5
    nx, ny, nz = -gx * k, -gy * k, np.ones_like(h)
    l = np.sqrt(nx * nx + ny * ny + nz * nz); nx, ny, nz = nx / l, ny / l, nz / l
    N[y0:y0 + TW, x0:x0 + TW] = np.stack([nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5, h], -1)
    # roughness: darker hollows a bit rougher; cavity: how much lower than the area around
    r = np.clip(rough + (0.5 - h) * 0.12, 0.02, 1.0); m = np.full_like(h, metal)
    if 'خام' in n and any(k2 in n for k2 in METAL_ORES):   # the ore's specks shine (metal/gem), the stone around stays rough
        sat = tile[..., :3].max(-1) - tile[..., :3].min(-1); speck = np.clip((sat - 0.12) * 6.0, 0, 1)
        gem = any(k2 in n for k2 in ['ألماس', 'زمرد', 'لازورد'])
        r = r * (1 - speck) + speck * (0.15 if gem else 0.3); m = speck * (0.0 if gem else 1.0)
    cav = np.clip(1.0 - (ndimage.gaussian_filter(h, 3.0, mode='wrap') - h) * 2.2 * bump, 0.35, 1.0)
    Sm[y0:y0 + TW, x0:x0 + TW] = np.stack([r, m, cav, np.ones_like(h)], -1)
Image.fromarray((np.clip(N, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA').save('data/cm_n.png')
Image.fromarray((np.clip(Sm, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA').save('data/cm_s.png')
print('wrote data/cm_n.png, data/cm_s.png', TW, 'px tiles')
