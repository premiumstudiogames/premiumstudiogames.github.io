/* Premium Games · the games we sell: one list for the store (app.js) and the phone app (m/). Games published from Premium
   Engine come on top of these from catalog.json (Premium Cloud). */
export const GAMES = [
  {id:"blockfall", title:"BLOCK I", ar:false, pcOnly:true, sub:"بناء · نجاة · عالم مفتوح",
   tagline:"عالم ما بعد الحرب. اجمع، اصنع، ابنِ مركبتك، وانجُ.",
   about:["سنة 3001. ثلاث سنوات مرّت على الحرب النووية والبيولوجية اللي بدأت في 2998 ودمّرت العالم. اللي بقى: أنقاض، مرتزقة، وزومبي، وأنت.",
          "اجمع بلوكات بأحجام مختلفة من 20 سم إلى متر كامل، اصنع أدواتك وأسلحتك، وابنِ مركباتك فوق منصة الرفع."],
   feat:["قصة من 5 فصول تغطي 2998 إلى 3001","بلوكات بأحجام مختلفة ومركبات تبنيها بنفسك","صناعة مثل ماينكرافت وأكثر من 100 سلاح واقعي","زومبي بستة أنواع ومرتزقة بالـ AK-47","دعم يد PS5 و Xbox"],
   tags:["بناء","نجاة","قصة","أكشن"],
   editions:[{id:"demo",name:"Demo",price:0,d:"جرّب أول العالم مجانًا"},{id:"std",name:"BLOCK I",price:39.99,d:"اللعبة كاملة"},{id:"gold",name:"BLOCK I Gold",price:99.99,d:"الإصدار الذهبي",gold:true}]},
  // the Developer edition is its own program; it shows only for players who have it (the studio gives it)
  {id:"blockfall-dev", title:"BLOCK I المطور", en:"BLOCK I DEV", ar:false, pcOnly:true, hidden:true, from:"blockfall", sub:"نسخة المطورين",
   tagline:"نسخة المطورين من BLOCK I: قائمة المطور وورشة المشاريع.",
   about:["برنامج مستقل عن BLOCK I العادية، له أيقونته وعوالمه وإعداداته.", "يعطيها الاستوديو للمطورين."],
   feat:["قائمة المطور","ورشة المشاريع","عوالم وإعدادات مستقلة"], tags:["مطورين"],
   editions:[{id:"dev",name:"BLOCK I المطور",price:null,studio:true,d:"قائمة المطور وورشة المشاريع"}]},
  // BLOCKFALL rebuilt on our own engine (Premium Engine 1): its own game, only on Premium Games
  {id:"blockfall-pge", title:"BLOCK I · Premium Engine 1", en:"BLOCK I · PREMIUM ENGINE", ar:false, sub:"على محرك Premium Engine · حصريًا على Premium Games",
   tagline:"عالم BLOCK I مبني من جديد على محركنا Premium Engine.",
   about:["نفس عالم BLOCK I بأرضه وأشجاره وكهوفه وبحيراته وبلوكاته بأحجامها من 20 سم إلى متر، شغّال على محرك Premium Engine.", "موجودة على متجر Premium Games بس، وتتحدّث تلقائيًا من التطبيق."],
   feat:["محرك Premium Engine 1","عالم من −98 إلى +302 متر","بلوكات من 20 سم إلى متر بتسعة أشكال","تعديلاتك على العالم تنحفظ"],
   tags:["بناء","عالم مفتوح","Premium Engine 1"],
   editions:[{id:"std",name:"BLOCK I · Premium Engine 1",price:0,d:"مجانية"}]},
  // BLOCK I rewritten in C++ on Premium Engine (a test build while it is made to match the original)
  {id:"blocki-cpp", title:"BLOCK I C++ (تجريبي)", en:"BLOCK I C++ TEST", ar:false, pcOnly:true, sub:"نسخة تجريبية · مكتوبة بـ C++ على Premium Engine",
   tagline:"BLOCK I مكتوبة من جديد بلغة C++ على محرك Premium Engine: عالم بحجم الأرض، تتبع أشعة، وخريطة كروية.",
   about:["نفس عالم BLOCK I (نفس البذرة تعطي نفس العالم)، منقول للغة C++ ويرسمه محرك الرسم الجديد بتتبع الأشعة: ظلال وانعكاسات وإضاءة حقيقية، ماء وغيوم وضباب يخفي نهاية الرؤية.",
          "العالم الطبيعي بحجم 22,627 كم (تريليونين شنك)، وعالم الأرض بنفس شكل الأرض الحقيقية ومساحاتها: الجزيرة العربية، الأمريكتين، أفريقيا وآسيا في أماكنها. الجبال والكهوف مبنية ببلوكات كاملة وقطع 20 سم، والرؤية لين 100 شنك بأرض بعيدة ناعمة.",
          "خريطة مثل JourneyMap: كرة من بعيد مثل خرائط أبل، مسطحة من قريب بلوكة ببكسل، و3D لما تقرّب لآخر حد، والكواكب حول الشمس لو بعّدت أكثر. نقاط طريق بأشعة في العالم، وانتقال سريع في الإبداع.",
          "نسخة تجريبية: لسا ناقصها أشياء، وتتحدّث تلقائيًا من التطبيق."],
   feat:["مكتوبة بـ C++ على Premium Engine","تتبع أشعة وPBR وغيوم وماء واقعي","عالم طبيعي بحجم 22,627 كم وعالم الأرض الحقيقي","جبال وكهوف بقطع 20 سم وبلوكات كاملة","خريطة كروية ومسطحة و3D ونقاط طريق","رؤية لين 100 شنك بأرض بعيدة ناعمة"],
   tags:["بناء","عالم مفتوح","تجريبي"],
   editions:[{id:"std",name:"BLOCK I C++ (تجريبي)",price:0,d:"مجانية · تجريبية"}]},
  {id:"last-recording-cpp", title:"التسجيل الأخير", en:"THE LAST RECORDING", ar:true, pcOnly:true, sub:"رعب نفسي · قصة · كاميرا جسم",
   tagline:"شريط واحد. ليلة واحدة. مول ما يطلع منه أحد.",
   about:["ليلة 3 نوفمبر 1999، الساعة 3:33 الفجر. ميغا مول مقفّل من سبع سنين، الكهرباء شبه طافية، وكاميرا الجسم على صدرك ما زالت تسجّل.",
          "دوّر على أشرطة المراقبة الخمسة بين خمس أدوار و150 محل، بمسدس وشوزن وحقيبة وخريطة، والظلال تلاحقك. وكل ما لقيت شريط تصفر الصفّارة ويتحوّل المول أحمر. رعب نفسي واقعي على محرك Premium Engine، مستوحى من Resident Evil و Silent Hill."],
   feat:["منظور كاميرا جسم (Body Cam) واقعي بحركة كاميرا بالكود","مول كامل بخمس أدوار و150 محل، سينما وملاهي ومطاعم","مسدس وشوزن واقعيين، حقيبة، خريطة بالأدوار، وعلاج","وضع المبرمج: ارسم خريطتك بالمربعات والعبها"],
   tags:["رعب نفسي","قصة","Premium Engine 1"],
   editions:[{id:"demo",name:"Demo",price:0,d:"جرّب أول شريطين مجانًا"},{id:"std",name:"التسجيل الأخير",price:69.99,d:"اللعبة كاملة"},{id:"gold",name:"التسجيل الأخير · الذهبي",price:999999.99,d:"الإصدار الذهبي مع البيضة الذهبية",gold:true,egg:true}]},
  {id:"shift13-cpp", title:"الوردية 13", en:"SHIFT 13", ar:true, pcOnly:true, sub:"رعب قواعد · قصة · 3 ليالي",
   tagline:"13 قاعدة. 3 ليالي. بقالة ما تقفل.",
   about:["فيصل قبل وظيفة وردية ليلية في «بقالة الواحة 24» على الطريق القديم: ألف ريال في الليلة، كاش. الشرط الوحيد: تتبع القواعد المكتوبة على الجدار ورا الكاونتر.",
          "من 12 بالليل لين 6 الصبح: حاسب الزباين، رد على التلفون، راقب الكاميرات، ورجّع القاطع لما تطفي الكهرباء. وانتبه… مو كل زبون يطلع في الكاميرات، والمراية في الممر ما لازم تطالع فيها بعد الساعة 2. كسرت قاعدة؟ ما فيه فرصة ثانية — إلا من أول الساعة."],
   feat:["13 قاعدة، كل وحدة لها حدث ولعب حقيقي","3 ليالي بأحداث مختلفة ونهاية","كاميرات مراقبة تشتغل فعلاً (1-4)","زباين يدخلون ويتسوقون وينتظرون عند الكاشير","انقطاع كهرباء، تلفون، باب خلفي، ثلاجة رقم 4","مكتوبة بـ C++ على Premium Engine"],
   tags:["رعب","قصة","Premium Engine 1"],
   editions:[{id:"std",name:"الوردية 13",price:0,d:"مجانية حالياً"}]}
];
// what you need to run each game
export const REQ = {
  blockfall:{min:[["النظام","Windows 10 64-bit"],["المعالج","Intel Core i3 / AMD Ryzen 3"],["الذاكرة","4 GB RAM"],["كرت الشاشة","Intel UHD 620 أو أفضل (WebGL 2)"],["المساحة","500 MB"]],
             rec:[["النظام","Windows 11 64-bit"],["المعالج","Intel Core i5 / AMD Ryzen 5"],["الذاكرة","8 GB RAM"],["كرت الشاشة","NVIDIA GTX 1050 / AMD RX 560"],["المساحة","1 GB SSD"]]},
  "last-recording-cpp":{min:[["النظام","Windows 10 64-bit"],["المعالج","Intel Core i3 / AMD Ryzen 3"],["الذاكرة","4 GB RAM"],["كرت الشاشة","NVIDIA GTX 1050 / AMD RX 560 (OpenGL 3.3)"],["المساحة","200 MB"]],
             rec:[["النظام","Windows 11 64-bit"],["المعالج","Intel Core i7 / AMD Ryzen 7"],["الذاكرة","16 GB RAM"],["كرت الشاشة","NVIDIA RTX 3060 / AMD RX 6700"],["المساحة","500 MB SSD"]]},
  "shift13-cpp":{min:[["النظام","Windows 10 64-bit"],["المعالج","Intel Core i3 / AMD Ryzen 3"],["الذاكرة","4 GB RAM"],["كرت الشاشة","NVIDIA GTX 1050 / AMD RX 560 (OpenGL 3.3)"],["المساحة","200 MB"]],
             rec:[["النظام","Windows 11 64-bit"],["المعالج","Intel Core i5 / AMD Ryzen 5"],["الذاكرة","8 GB RAM"],["كرت الشاشة","NVIDIA RTX 2060 / AMD RX 6600"],["المساحة","300 MB SSD"]]}
};
// our games' pictures (the coming games' art is img/soon/<id>.jpg and img/soon/g/<id>-1..3.jpg)
export const PICS = {
  'blockfall': ['img/covers/blockfall.jpg', 'img/shots/blockfall-1.jpg', 'img/shots/blockfall-2.jpg', 'img/shots/blockfall-3.jpg'],
  'blockfall-pge': ['img/covers/blockfall-pge.jpg', 'img/shots/blockfall-1.jpg', 'img/shots/blockfall-2.jpg', 'img/shots/blockfall-3.jpg'],
  'blocki-cpp': ['img/covers/blocki-cpp.jpg', 'img/shots/blocki-cpp-1.jpg', 'img/shots/blocki-cpp-2.jpg', 'img/shots/blocki-cpp-3.jpg', 'img/shots/blocki-cpp-4.jpg', 'img/shots/blocki-cpp-5.jpg'],
  'last-recording-cpp': ['img/covers/last-recording.jpg', 'img/shots/last-recording-cpp-1.jpg?v=2', 'img/shots/last-recording-cpp-2.jpg?v=2', 'img/shots/last-recording-cpp-3.jpg?v=2'],
  'shift13-cpp': ['img/covers/shift13-cpp.jpg', 'img/shots/shift13-cpp-1.jpg', 'img/shots/shift13-cpp-2.jpg', 'img/shots/shift13-cpp-3.jpg'] };
