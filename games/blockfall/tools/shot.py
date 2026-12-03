# shot.py out_prefix "step;step;..." : open the original game headless, run steps (js:CODE | click:SEL | key:KEY | wait:MS | shot:NAME)
from playwright.sync_api import sync_playwright
import sys
pre = sys.argv[1]; steps = sys.argv[2].split(';;')
with sync_playwright() as p:
    b = p.chromium.launch(args=['--use-gl=swiftshader', '--enable-unsafe-swiftshader'])
    pg = b.new_page(viewport={'width': 1280, 'height': 720}); pg.set_default_timeout(900000)
    pg.on('pageerror', lambda e: print('PAGEERR:', str(e)[:300]))
    pg.goto('file:///tmp/claude-0/pv/a/b/index.html', wait_until='domcontentloaded')
    pg.wait_for_function("!!window.__ev", timeout=600000); pg.wait_for_timeout(3000)
    for st in steps:
        k, _, v = st.partition(':')
        if k == 'js': print('js>', str(pg.evaluate("(e)=>{ try { return String(window.__ev(e)); } catch(x) { return 'ERR '+x; } }", v))[:800])
        elif k == 'click': pg.click(v)
        elif k == 'key': pg.keyboard.press(v)
        elif k == 'down': pg.keyboard.down(v)
        elif k == 'up': pg.keyboard.up(v)
        elif k == 'wait': pg.wait_for_timeout(int(v))
        elif k == 'mouse': pg.mouse.move(640, 360); pg.mouse.down(button=v); pg.wait_for_timeout(1200); pg.mouse.up(button=v)
        elif k == 'dump': open(f'/tmp/claude-0/cmp/{pre}_{v}.json', 'w').write(pg.evaluate(open('/tmp/claude-0/pv/dump.js').read())); print('dump', v)
        elif k == 'shot': pg.screenshot(path=f'/tmp/claude-0/cmp/{pre}_{v}.png'); print('shot', v)
    b.close()
