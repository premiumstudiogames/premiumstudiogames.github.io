"""Premium Games for Android: the icons, the start screen, the colours, the camera (QR) and the version, put into the
Android project that `npx cap add android` makes (run from mobile/)."""
import re, sys, pathlib
from PIL import Image, ImageDraw, ImageFilter
R = pathlib.Path('android/app/src/main/res'); SRC = Image.open('../docs/img/brand/gems-icon.png').convert('RGBA')
BG = (7, 9, 12, 255)
def mark(S, frac):
    w = int(S * frac); h = int(w * SRC.height / SRC.width); im = SRC.resize((w, h), Image.LANCZOS)
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0)); out.paste(im, ((S - w) // 2, (S - h) // 2), im); return out
def full(S, frac, round_=False):
    bg = Image.new('RGBA', (S, S), BG); g = Image.new('L', (S, S), 0); d = ImageDraw.Draw(g); r = int(S * .42); d.ellipse((S / 2 - r, S / 2 - r, S / 2 + r, S / 2 + r), fill=46)
    bg = Image.composite(Image.new('RGBA', (S, S), (60, 68, 78, 255)), bg, g.filter(ImageFilter.GaussianBlur(S * .12))); bg.alpha_composite(mark(S, frac))
    if round_: m = Image.new('L', (S, S), 0); ImageDraw.Draw(m).ellipse((0, 0, S - 1, S - 1), fill=255); bg.putalpha(m)
    return bg
for name, s in {'mdpi': 48, 'hdpi': 72, 'xhdpi': 96, 'xxhdpi': 144, 'xxxhdpi': 192}.items():
    d = R / f'mipmap-{name}'; d.mkdir(parents=True, exist_ok=True)
    full(s, .62).convert('RGB').save(d / 'ic_launcher.png'); full(s, .58, True).save(d / 'ic_launcher_round.png')
    fg = int(s * 108 / 48); mark(fg, .42).save(d / 'ic_launcher_foreground.png')
(R / 'values').mkdir(exist_ok=True)
(R / 'values' / 'ic_launcher_background.xml').write_text('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n    <color name="ic_launcher_background">#07090C</color>\n</resources>\n')
for p in R.rglob('splash.png'):
    w, h = Image.open(p).size; sp = Image.new('RGBA', (w, h), BG); m = mark(min(w, h), .34); sp.alpha_composite(m, ((w - m.width) // 2, (h - m.height) // 2)); sp.convert('RGB').save(p)
st = R / 'values' / 'styles.xml'; x = st.read_text()
x = re.sub(r'(<style name="AppTheme.NoActionBar"[^>]*>)', r'\1\n        <item name="android:statusBarColor">#07090C</item>\n        <item name="android:navigationBarColor">#0C1015</item>\n        <item name="android:windowBackground">#07090C</item>', x, count=1)
st.write_text(x)
mf = pathlib.Path('android/app/src/main/AndroidManifest.xml'); x = mf.read_text()
if 'android.permission.CAMERA' not in x: x = x.replace('<uses-permission android:name="android.permission.INTERNET" />', '<uses-permission android:name="android.permission.INTERNET" />\n    <uses-permission android:name="android.permission.CAMERA" />\n    <uses-feature android:name="android.hardware.camera" android:required="false" />')
x = x.replace('android:screenOrientation="unspecified"', 'android:screenOrientation="portrait"')
mf.write_text(x)
ver = pathlib.Path('VERSION').read_text().strip(); code = int(ver.replace('.', ''))
bg = pathlib.Path('android/app/build.gradle'); x = bg.read_text()
x = re.sub(r'versionCode \d+', f'versionCode {code}', x); x = re.sub(r'versionName "[^"]*"', f'versionName "{ver}"', x)
if 'signingConfigs' not in x:
    x = x.replace('    buildTypes {', '''    signingConfigs {
        release {
            storeFile file(System.getenv("PG_KEYSTORE") ?: "pg-release.jks")
            storePassword System.getenv("PG_KEY_PASS")
            keyAlias "premiumgames"
            keyPassword System.getenv("PG_KEY_PASS")
        }
    }
    buildTypes {''', 1)
    x = re.sub(r'(release \{\s*\n\s*minifyEnabled false)', r'\1\n            signingConfig signingConfigs.release', x, count=1)
bg.write_text(x)
print('android project ready', ver, code)
