# BLOCKFALL 3001 على Premium Engine: حالة النقل (B3)

## الطريقة
اللعبة الأصلية **00.00.74** نفسها (`web/play/game`: `index.html` + `game.js` + `game.css`، والأصول في `web/assets`، والخطوط في `web/fonts`)
تشتغل على **Premium Web Runtime** (`native/web`): جزء من المحرك يشغّل ألعاب الويب كما هي بدون متصفح:
- JavaScript على V8 (Node 22) — نفس محرك الأصلية في Electron، فالكود ما يتغيّر ولا سطر.
- `premium_web.node` (C++): النافذة والإدخال وأيدي التحكم (SDL2)، WebGL 1/2 على OpenGL 3.3، canvas 2D (canvas_ity)،
  النصوص (HarfBuzz + الخطوط، العربي)، رسّام الصفحة (صناديق، حدود، ظلال، تدرجات، صور، نصوص، 3D CSS، filter و backdrop-filter)،
  الصوت (WebAudio كامل: gain، oscillator، buffer، biquad، delay، compressor، convolver، panner …، على miniaudio).
- `runtime/*.js`: DOM و CSS (المحدِّدات، الوراثة، الحركات، الانتقالات) والتخطيط (block، inline ثنائي الاتجاه، flex، grid، absolute/fixed،
  التحويلات)، الأحداث، التخزين (localStorage و indexedDB في ملفات)، fetch، Workers، WebRTC/WebSocket (اللعب الجماعي)،
  النوافذ المنبثقة للنماذج (select، اللون، الملفات)، أشرطة التمرير، SVG.
- الجزء اللي كان في تطبيق ويندوز الأصلي (`web/desk`: net.js، servers.js، premium.js، preload.js) يشتغل كما هو:
  LAN، الحساب، حفظ السحابة، الإصدار المملوك (ديمو/ستاندرد/قولد)، التروفيات تروح لـ Premium Games.

## السلاسة (00.00.77)
- سياق GL واحد: كل canvas WebGL سياق افتراضي داخل سياق الصفحة (حالته محفوظة وترجع لما يرسم)، بدون تبديل سياقات كل فريم.
- الأنماط: تغيّر style أو نص يعيد حساب العنصر وحده (وأولاده لو تغيّر الموروث)؛ القراءات المتكررة (clientWidth) ما تعيد شي لو ما تغيّر شي.
- التخطيط: تغيّر داخل صندوق absolute/fixed يعيد تخطيط ذاك الصندوق بس؛ تغيّرات الأجزاء المخفية ما تكلف شي.
- النصوص المشكّلة (HarfBuzz) محفوظة، وأطلس الحروف يرفع الأسطر الجديدة بس.
- الأحجام مثل المتصفح: مقياس ويندوز (125% …) يعطي devicePixelRatio والصفحة بوحدات CSS.

## البرنامج على ويندوز
`.github/workflows/blockfall-pge.yml`: يبني `premium_web.node` بـ MSVC، يسوي **BLOCKFALL 3001.exe** (Node كبرنامج واحد، بأيقونة اللعبة)
وجنبه `runtime/` و `game/`، يشغّله فعليًا (OpenGL برمجي): القائمة، عالم جديد، القصة، المشي، التكسير، البناء، الحقيبة، الإيقاف؛
ثم يرفع الـ zip إلى `games/blockfall/dist` (`version.json`) اللي يقرأه Premium Games (المتجر: `blockfall-pge`).
- النافذة 1600×900 مكبّرة (أصغر حد 800×500)، F11 ملء الشاشة، وفي وضع الكونسول ملء الشاشة من البداية.
- البيانات: `%APPDATA%\PremiumGames\blockfall-3001` (Premium Games يكتب فيها `premium_account.json`).

## الاختبار محليًا
`node native/web/runtime/boot.js games/blockfall/web [--size WxH] [--data DIR] [--drive FILE] [--log FILE]`
أوامر `--drive`: wait N، js CODE، until EXPR ~N، key CODE [down|up]، text، click/rclick X Y، clickel SELECTOR، mdown/mup، look DX DY، wheel، mem، shot NAME، quit.

## ما ينقل
- أدوات نسخة المطور (لعبة منفصلة).
- موسيقى C418.
- تشغيل السيرفرات من المشغّل (ميزة المشغّل نفسه، مو اللعبة): الانضمام للسيرفرات واللعب الجماعي داخل اللعبة شغّالين.
