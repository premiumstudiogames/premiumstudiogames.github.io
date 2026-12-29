// ---- villagers (the original's «villagers: look like Minecraft villagers, talk, trade and make friends»): professions with
// their trades in cubes (the game's money, kept with your trophies), friendship with hearts, gifts, following you, running
// from zombies, little lines; a talk window with quick questions and your own words; the wandering trader sells the cure
namespace blocki {
struct VProf { const char* n; uint32_t robe, trim, hat; bool hood, apron; };
static const VProf VPROF[6] = {{"مزارع", 0x7d5b38, 0xc9a96a, 0xd9c36a, false, false}, {"أمين المكتبة", 0xe9e4d4, 0x9b2b2b, 0, false, false}, {"حداد", 0x6a6a6a, 0x2a2a2a, 0, false, true},
                               {"راعي", 0x8a6b4a, 0xeeeeee, 0, false, false}, {"قروي فاضي", 0x4f8a3a, 0x2f5a22, 0, false, false}, {"تاجر متجول", 0x2f4fa8, 0xd8b040, 0, true, false}};
// a trade: what you give, what you get (m = 0: cubes)
struct VItem { int m, n; };
struct VTrade { int prof; VItem give[1]; VItem get[1]; };
static const VTrade VTRADES[] = {
  {0, {{124, 10}}, {{0, 2}}}, {0, {{0, 3}}, {{125, 4}}}, {0, {{0, 1}}, {{123, 8}}},
  {1, {{134, 5}}, {{0, 1}}}, {1, {{0, 2}}, {{120, 8}}}, {1, {{0, 4}}, {{121, 1}}},
  {2, {{119, 8}}, {{0, 2}}}, {2, {{67, 3}}, {{0, 3}}}, {2, {{0, 6}}, {{67, 4}}},
  {3, {{69, 6}}, {{0, 2}}}, {3, {{133, 4}}, {{0, 2}}}, {3, {{0, 2}}, {{130, 3}}},
  {5, {{0, 10}}, {{88, 1}}}, {5, {{0, 3}}, {{89, 16}}}, {5, {{135, 10}}, {{0, 1}}},
  {5, {{0, 4}}, {{143, 2}}}, {5, {{0, 6}}, {{145, 1}}}, {5, {{0, 14}}, {{146, 1}}}, {5, {{0, 22}}, {{147, 1}}}, {5, {{0, 35}}, {{142, 1}}}};
static const char* const VL_IDLE[] = {"همم.", "أنا ما أسوي شي، أنا بس... متاح.", "أحب أشوفك تستخدم الباب.", "همم، الجو اليوم حلو للزراعة.", "أخبار عاجلة! مواطن شاف شخص مشهور في القرية!"};
static const char* const VL_NIGHT[] = {"أكيد هنا كل الزباين...", "الليل مخيف، لا تطفي الشعلة!", "همم، أسمع أصوات زومبي.", "وقت النوم، بس عيوني مفتوحة."};
static const char* const VL_DANGER[] = {"لا! أرجوك!", "أنا مشهور زيادة عشان أموت!", "زومبييي! الحقوني!"};
static const char* const VL_HURT[] = {"آخ! وقف عن هذا يا غريب!", "لو وقفت خطوتين على جنب كان ما تأذيت!", "وش سويت لك؟!", "همم! هذا مو أسلوب تعامل!"};
static const char* const VL_FRIEND[] = {"يا هلا بصاحبي!", "همم! صديقي رجع!", "كل ما أشوفك أتطمن.", "جاهز للمغامرة؟"};
static const char* const VL_NOTRADE[] = {"ما أقدر أتاجر معك.", "همم، أنا أتاجر بالخبرة بس.", "وش؟ أنا ما أسوي تجارة!"};
static const char* const VL_TRADER[] = {"بسس، هي أنت!", "إيه أنت، صاحب الوجه!", "تبي تشتري شي غريب؟"};
template <size_t N> static const char* vpick(const char* const (&a)[N], std::mt19937& r) { return a[std::uniform_int_distribution<int>(0, (int)N - 1)(r)]; }
// the cubes: kept with the trophies (they follow the player, not the world); a first gift of 10,500 like the original's
static double cubes() { if (statValue("cubesInit") <= 0) { stat("cubesInit", 1); stat("cubes", 10500); } return statValue("cubes"); }
static void addCubes(double n) { cubes(); stat("cubes", n); if (n > 0) stat("cubesE", n); }
static const char* vLevelName(float fr, int& h) { h = fr >= 80 ? 3 : fr >= 50 ? 2 : fr >= 20 ? 1 : 0; return fr >= 80 ? "أعز صديق" : fr >= 50 ? "صديق" : fr >= 20 ? "معرفة" : "غريب"; }
std::string Life::vName(const Mob& v) const { return std::string(v.prof == 5 ? (v.female ? "التاجرة" : "التاجر") : (v.female ? "قروية" : "قروي")) + " #" + std::to_string(v.num); }
Mob* Life::vFind(int num) { for (auto& m : mobs) if (m.kind == MK_VILL && m.num == num) return &m; return nullptr; }
void Life::vSpawn(const glm::dvec3& at, int prof) {
  std::uniform_real_distribution<double> R(0, 1); static const int K[7] = {0, 0, 1, 2, 3, 4, 5}; spawn(MK_VILL, at); Mob& v = mobs.back();
  v.prof = prof >= 0 ? prof : K[(int)(R(rng_) * 7) % 7]; v.num = ++vNum_ + (int)(R(rng_) * 40); v.female = R(rng_) < .5; v.sayT = (float)(3 + R(rng_) * 8); v.giftT = 120;
}
void Life::vSay(Mob& v, const std::string& t, int kind) {
  sound(kind == 1 ? "vyes" : kind == 2 ? "vno" : "vhmm", &v.p, .8f, .9f + (float)std::uniform_real_distribution<double>(0, .25)(rng_));
  if (vOpenNum_ == v.num) { vLog_.push_back({false, t}); if (vLog_.size() > 30) vLog_.erase(vLog_.begin()); }
  else { vSubs_.push_back({vName(v), t, 4.2f}); if (vSubs_.size() > 3) vSubs_.erase(vSubs_.begin()); }
}
void Life::vFriend(Mob& v, float n) {
  int was = 0, now = 0; vLevelName(v.fr, was); v.fr = std::clamp(v.fr + n, 0.f, 100.f); const char* nm = vLevelName(v.fr, now);
  if (now > was) { sound("vyes", &v.p, .8f); P.say(vName(v) + " صار " + nm); }
}
void Life::vOpen(Mob& v) {
  if (v.st == 2 && v.fr < 20) { vSay(v, "ابعد عني!", 2); return; }
  vOpenNum_ = v.num; vLog_.clear(); vShowTr_ = false; vInput_.clear(); SDL_StartTextInput();
  vSay(v, v.prof == 5 ? vpick(VL_TRADER, rng_) : v.fr >= 50 ? vpick(VL_FRIEND, rng_) : v.prof == 4 ? "همم؟ أنا متاح." : "همم! أهلاً يا غريب.");
}
void Life::vClose() { if (vOpenNum_ >= 0) { if (Mob* v = vFind(vOpenNum_)) v->st = 0; } vOpenNum_ = -1; SDL_StopTextInput(); }
void Life::vGift(Mob& v) {
  const int m = P.inv.hot[P.inv.sel];
  if (P.mode != Mode::Survival || m <= 0 || P.inv.count(m) <= 0) { vSay(v, "همم… عطني شي من يدك. امسك الهدية بالشريط.", 2); return; }
  P.inv.take(m, 1); const bool food = foodOf(m) > 0 || m == 124; vFriend(v, food ? 15.f : 10.f); vSay(v, food ? "واو! أكل! شكراً يا صاحبي" : "همم! هدية حلوة، شكراً.", 1);
}
void Life::vTrade(Mob& v, int ti) {
  const VTrade& t = VTRADES[ti]; if (P.mode != Mode::Survival) { vSay(v, "التجارة في وضع البقاء بس، همم.", 2); return; }
  const VItem g = t.give[0], r = t.get[0]; const bool has = g.m == 0 ? cubes() >= g.n : P.inv.count(g.m) >= g.n;
  if (!has) { vSay(v, "همم… ما عندك كفاية.", 2); return; }
  if (g.m == 0) addCubes(-g.n); else P.inv.take(g.m, g.n);
  if (r.m == 0) addCubes(r.n); else { const int got = P.inv.add(P.mode, r.m, r.n); if (got < r.n) P.dropAt(r.m, r.n - got, v.p + glm::dvec3(0, 1, 0)); }
  stat("trades"); vFriend(v, 6); static const char* const OK[] = {"صفقة حلوة! همم.", "تم! تعال مرة ثانية.", "همم، يسعدني التعامل معك."}; vSay(v, vpick(OK, rng_), 1);
}
// the answers stay inside the game's world (the original's vReply): words are matched after the letters are evened out
static std::string vNorm(std::string s) {
  for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  auto rep = [&](const char* a, const char* b) { size_t i = 0; const size_t la = std::strlen(a); while ((i = s.find(a, i)) != std::string::npos) { s.replace(i, la, b); i += std::strlen(b); } };
  for (const char* h : {"\u064b", "\u064c", "\u064d", "\u064e", "\u064f", "\u0650", "\u0651", "\u0652", "\u0640"}) rep(h, "");
  rep("أ", "ا"); rep("إ", "ا"); rep("آ", "ا"); rep("ة", "ه"); rep("ى", "ي"); rep("ؤ", "و"); rep("ئ", "ي"); return s; }
std::string Life::vReply(Mob& v, const std::string& raw) {
  const std::string s = vNorm(raw); auto has = [&](std::initializer_list<const char*> ws) { for (const char* w : ws) if (s.find(w) != std::string::npos) return true; return false; };
  const bool night = std::sin(2 * PI * (tod - 0.25)) < -.03; int h = 0; vLevelName(v.fr, h); const VProf& P_ = VPROF[std::clamp(v.prof, 0, 5)];
  bool blank = true; for (char c : s) if (c != ' ') blank = false; if (blank) return "همم؟";
  if (has({"باي", "مع السلامه", "الله معك", "bye", "وداعا"})) { vCloseT_ = .9f; return h >= 2 ? "الله معك يا صاحبي!" : "همم، ارجع بكرة."; }
  if (has({"شكرا", "مشكور", "يعطيك", "thanks", "thx"})) return "العفو! همم.";
  if (has({"سلام", "هلا", "مرحب", "اهلا", "hi", "hello", "هاي", "صباح", "مساء"})) return v.fr >= 50 ? vpick(VL_FRIEND, rng_) : "هلا! أنا " + vName(v) + "، " + P_.n + ". همم.";
  if (has({"اسمك", "مين انت", "من انت", "وش اسم", "who are"})) return "اسمي " + vName(v) + "، وأشتغل " + P_.n + ". ورقمي مكتوب فوق راسي!";
  if (has({"كيفك", "شلونك", "اخبارك", "كيف حالك", "how are"})) return night ? "خايف شوي، الليل طويل." : v.fr >= 50 ? "تمام دامك موجود!" : "بخير، الحقل يبيله شغل.";
  if (has({"صديق", "صاحب", "نتصاحب", "خوي", "رفيق", "friend"})) { if (v.fr >= 50) return "احنا أصحاب أصلاً! همم"; vFriend(v, 8); return v.fr >= 50 ? "خلاص، صرنا أصحاب!" : "همم... عطني هدية أو تاجر معي وبنصير أصحاب."; }
  if (has({"تعال", "اتبعني", "امش معي", "الحقني", "follow"})) { if (v.fr < 50) return "ما أعرفك زين عشان أمشي معك."; v.follow = true; return "يلا، أنا وراك!"; }
  if (has({"وقف", "انتظر", "خلك", "اجلس", "stay", "stop"})) { v.follow = false; return "تمام، أنتظرك هنا."; }
  if (has({"تجار", "بيع", "اشتري", "تبادل", "trade", "buy", "sell"})) { vShowTr_ = true; return v.prof == 4 ? vpick(VL_NOTRADE, rng_) : v.prof == 5 ? vpick(VL_TRADER, rng_) : "هذي بضاعتي، همم."; }
  if (has({"هديه", "خذ", "عطيتك", "gift"})) { vGift(v); return ""; }
  if (has({"شغل", "تسوي", "مهنه", "وظيف", "job"})) { static const char* J[6] = {"أزرع القمح وأسوي الخبز. عندك قمح؟ أشتريه منك.", "أقرأ الكتب وأبيع الشعل والسرائر.", "أشتغل بالحديد والفحم. جيب لي فحم.", "أرعى الغنم وأبيع الصوف والجلد.", "همم… ولا شي. أنا متاح بس.", "أتنقل بين القرى وأبيع أشياء نادرة… حتى علاج العدوى."}; return J[std::clamp(v.prof, 0, 5)]; }
  if (has({"خشب", "شجر", "حطب"})) return "اكسر جذع الشجرة وتطيح كلها! الخشب أساس كل شي.";
  if (has({"صناع", "طاوله", "اصنع", "craft"})) return "افتح الحقيبة (E) عشان تصنع، أو استخدم طاولة الصناعة.";
  if (has({"ليل", "زومبي", "وحوش", "وحش", "zombie"})) return "الزومبي يطلعون بالليل وفي الأماكن المظلمة مثل الكهوف. حط شعل حول بيتك، الوحوش ما تقرب من الضوء.";
  if (has({"عدوى", "علاج", "مصل", "حقن"})) return v.prof == 5 ? "عندي رؤوس حقن ومصل أحمر وأصفر وأخضر، وجهاز الحقن نفسه. شوف بضاعتي." : "التاجر المتجول يبيع علاج العدوى، دوره.";
  if (has({"زراع", "قمح", "بذور", "زرع", "farm"})) return "ازرع البذور فوق التراب، وانتظر لين ينضج القمح، بعدين سو منه خبز.";
  if (has({"جوع", "اكل", "جوعان", "خبز", "لحم", "food"})) return "الخبز واللحم المطبوخ أحسن شي. كل لا تجوع.";
  if (has({"بيت", "بناء", "ابني", "عمار", "build"})) return "ابن بيتك قبل الليل، وحط له باب وشعل!";
  if (has({"سيار", "مركب", "عجل", "محرك", "قطار", "car"})) return "همم، شفت ناس يبنون سيارات وقطارات. سريعة مرة!";
  if (has({"سرير", "نوم", "انام", "sleep"})) return "نام بالسرير بالليل ويطلع الصبح.";
  if (has({"مكعب", "فلوس", "عمله", "كيوب", "money"})) return "المكعبات هي العملة هنا. تاجر معي وتكسب منها.";
  if (has({"الماس", "حديد", "فحم", "تعدين", "كهف", "diamond"})) return "احفر تحت الأرض تلقى فحم وحديد، والألماس عميق مرة.";
  if (has({"وقت", "ساعه", "نهار", "مطر", "جو", "time"})) return night ? "الحين ليل، همم. خلك جنب الضوء." : "الحين نهار، وقت الشغل!";
  if (has({"نكت", "ضحك", "joke"})) { static const char* const JK[] = {"ليش القروي ما يلعب غميضة؟ لأن خشمه يبين! همم.", "قلت للخروف نكتة… قال: مااااء.", "الزومبي جاء الحفلة… وأكل الكيك."}; return vpick(JK, rng_); }
  if (has({"احبك", "love"})) return "همم… وأنا أحب أشوفك تستخدم الباب.";
  if (has({"ساعدني", "مساعده", "help", "وش اسوي", "نصيح"})) return night ? "ادخل بيت وسكر الباب!" : "اجمع خشب، اصنع أدوات، وابن بيت قبل الليل. وإذا تبي، تاجر معي.";
  static const char* const NO[] = {"همم… ما أفهم بهذا. أنا قروي، أعرف بس عن عالمنا: الزراعة، البناء، التجارة، والليل.", "وش هذا؟ ما سمعت فيه بالقرية. اسألني عن شي في عالمنا.", "همم؟ هذا مو من عالمنا يا غريب."};
  return vpick(NO, rng_);
}
void Life::vPlayer(const std::string& t) {
  Mob* v = vFind(vOpenNum_); if (!v || t.empty()) return; vLog_.push_back({true, t}); if (vChatT_ <= 0) { vChatT_ = 4; vFriend(*v, 2); }
  vPend_ = t; vPendT_ = .45f;   // it answers after a moment
}
void Life::vText(const char* utf8) { if (vInput_.size() < 160) vInput_ += utf8; }
void Life::vKey(int k) {
  if (k == SDLK_ESCAPE) { vClose(); return; }
  if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { const std::string t = vInput_; vInput_.clear(); vPlayer(t); return; }
  if (k == SDLK_BACKSPACE) { std::string& t = vInput_; while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); }
}
// the brain (from mobTick): true when it decided where to go
bool Life::villAI(Mob& v, double dt, const LifeIO& io, double& want, bool& walk, double& spd) {
  std::uniform_real_distribution<double> R(0, 1); const double dx = io.pos.x - v.p.x, dz = io.pos.z - v.p.z, d = std::hypot(dx, dz), toP = std::atan2(-dx, -dz);
  if (vOpenNum_ == v.num) { if (d > 7) vClose(); want = toP; walk = false; return true; }
  // zombies around: run away
  const Mob* z = nullptr; double zd = 9; for (const auto& m : mobs) if (MD[m.kind].hostile && m.hp > 0) { const double q = std::hypot(m.p.x - v.p.x, m.p.z - v.p.z); if (q < zd) { zd = q; z = &m; } }
  if (z) { want = std::atan2(-(v.p.x - z->p.x), -(v.p.z - z->p.z)) + PI; walk = true; spd = MD[MK_VILL].run; if (R(rng_) < dt * .25 && d < 16) vSay(v, vpick(VL_DANGER, rng_), 2); return true; }
  if (v.follow) { if (d > 40) v.follow = false; else if (d > 2.6) { want = toP; walk = true; spd = d > 8 ? 3.4 : 1.9; return true; } else { walk = false; want = toP; return true; } }
  v.sayT -= (float)dt;
  if (v.sayT <= 0 && d < 9) { v.sayT = (float)(12 + R(rng_) * 18); const bool night = std::sin(2 * PI * (tod - 0.25)) < -.03; vSay(v, v.prof == 5 ? vpick(VL_TRADER, rng_) : night ? vpick(VL_NIGHT, rng_) : v.fr >= 50 ? vpick(VL_FRIEND, rng_) : vpick(VL_IDLE, rng_)); }
  if (v.fr >= 80 && P.mode == Mode::Survival) { v.giftT -= (float)dt; if (v.giftT <= 0 && d < 5) { v.giftT = (float)(180 + R(rng_) * 120); static const int GM[3] = {125, 123, 124}; P.dropAt(GM[(int)(R(rng_) * 3) % 3], 1 + (int)(R(rng_) * 2), v.p + glm::dvec3(0, 1, 0)); vSay(v, "جبت لك شي من الحقل", 1); } }
  return false;
}
void Life::vHurt(Mob& v) { vFriend(v, -30); v.follow = false; if (vOpenNum_ == v.num) vClose(); vSay(v, vpick(VL_HURT, rng_), 2); }
void Life::villTick(double dt, const LifeIO& io) {
  vChatT_ = std::max(0.f, vChatT_ - (float)dt);
  cubeT_ += dt; if (cubeT_ >= 120) { cubeT_ = 0; shopEarn(1); }   // a cube every two minutes of play (two with the doubler)
  for (auto& m : mobs) if (m.kind == MK_VILL) { if (m.hp < m.lastHp - .01f && m.hp > 0) vHurt(m); m.lastHp = m.hp; }
  for (auto& s : vSubs_) s.t -= (float)dt; vSubs_.erase(std::remove_if(vSubs_.begin(), vSubs_.end(), [](const VSub& s) { return s.t <= 0; }), vSubs_.end());
  if (vPendT_ > 0) { vPendT_ -= (float)dt; if (vPendT_ <= 0) { if (Mob* v = vFind(vOpenNum_)) { const std::string r = vReply(*v, vPend_); if (!r.empty()) vSay(*v, r); } } }
  if (vCloseT_ > 0) { vCloseT_ -= (float)dt; if (vCloseT_ <= 0) vClose(); }
  if (vOpenNum_ >= 0 && !vFind(vOpenNum_)) vClose();
  // villagers come by in the day (groups of 1–3, now and then the wandering trader), up to 4 near you
  vSpawnT_ -= (float)dt; if (vSpawnT_ <= 0) { vSpawnT_ = 10; std::uniform_real_distribution<double> R(0, 1); int vc = 0; for (auto& m : mobs) if (m.kind == MK_VILL) vc++;
    const bool day = std::sin(2 * PI * (tod - 0.25)) > -.02;
    if (vc < 4 && day && !zr && !cityOn && W.world().cfg().genv != G_DRAGON && R(rng_) < .15) { const double a = R(rng_) * 2 * PI, r = 24 + R(rng_) * 30, x = io.pos.x + std::cos(a) * r, z = io.pos.z + std::sin(a) * r; const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C);
      if (W.chunkAt(gx, gz)) { const int top = W.topSolid(gx, gz); if (!W.waterAt(gx, top, gz)) { const int n = 1 + (int)(R(rng_) * 3); const int pf = R(rng_) < .15 ? 5 : -1;
          for (int i = 0; i < n; i++) vSpawn(glm::dvec3(x + (R(rng_) - .5) * 4, top * C, z + (R(rng_) - .5) * 4), i == 0 ? pf : -1); } } } }
}
void Life::villDraw(CpuPart& cp, const Mob& m, const glm::mat4& M, float hurtK, float sw) {
  const VProf& P_ = VPROF[std::clamp(m.prof, 0, 5)]; const uint32_t SK = 0xb98a6a;
  auto B = [&](glm::vec3 c, glm::vec3 s, uint32_t col, const glm::mat4& L = glm::mat4(1)) { cbox(cp, c, s, col, M * L, hurtK); };
  for (int i = 0; i < 2; i++) { const float x = i ? .11f : -.11f, a = i ? sw : -sw; const glm::mat4 L = glm::translate(glm::mat4(1), glm::vec3(x, .48f, 0)) * glm::rotate(glm::mat4(1), a, glm::vec3(1, 0, 0)); B({0, -.24f, 0}, {.2f, .48f, .22f}, 0x3d2f22, L); }
  B({0, .98f, 0}, {.5f, .82f, .3f}, P_.robe); B({0, .55f, 0}, {.52f, .36f, .32f}, P_.robe); B({0, .4f, 0}, {.52f, .06f, .32f}, P_.trim); B({0, 1.02f, -.005f}, {.08f, .7f, .31f}, P_.trim);
  if (P_.apron) B({0, .85f, -.17f}, {.4f, .7f, .02f}, 0x2a2a2a);
  B({0, 1.12f, -.2f}, {.62f, .2f, .22f}, P_.robe); B({-.31f, 1.2f, -.14f}, {.2f, .32f, .2f}, P_.robe); B({.31f, 1.2f, -.14f}, {.2f, .32f, .2f}, P_.robe); B({0, 1.11f, -.31f}, {.26f, .16f, .04f}, SK);   // folded arms
  // the head turns toward you when you're close
  const double dx = io_.pos.x - m.p.x, dz = io_.pos.z - m.p.z; const double toP = std::atan2(-dx, -dz); float hy = 0;
  if (std::hypot(dx, dz) < 7) hy = (float)std::clamp(std::remainder(toP - m.yaw, 2 * PI), -1.0, 1.0);
  const float nod = vOpenNum_ == m.num ? std::sin((float)SDL_GetTicks() * .02f) * .06f : 0;
  const glm::mat4 H = glm::translate(glm::mat4(1), glm::vec3(0, 1.39f, 0)) * glm::rotate(glm::mat4(1), hy, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), nod, glm::vec3(1, 0, 0));
  B({0, .26f, 0}, {.42f, .52f, .42f}, m.female ? 0xc09070 : SK, H); B({0, .12f, -.25f}, {.1f, .22f, .1f}, 0xa9785a, H); B({0, .37f, -.212f}, {.3f, .05f, .01f}, 0x3b2a1c, H);
  for (int i = 0; i < 2; i++) { const float x = i ? .09f : -.09f; B({x, .3f, -.212f}, {.09f, .06f, .01f}, 0xf4f4f4, H); B({x + (x < 0 ? .022f : -.022f), .3f, -.214f}, {.045f, .06f, .012f}, 0x2f9a3a, H); }
  B({0, .06f, -.212f}, {.14f, .03f, .01f}, 0x6e4a34, H);
  if (m.female) { B({0, .44f, .1f}, {.46f, .18f, .3f}, 0x3a2414, H); B({0, .2f, .2f}, {.44f, .4f, .06f}, 0x3a2414, H); }
  if (m.prof == 0) { B({0, .54f, 0}, {.66f, .04f, .66f}, P_.hat, H); B({0, .6f, 0}, {.44f, .14f, .44f}, P_.hat, H); }
  if (m.prof == 1) B({0, .55f, 0}, {.44f, .08f, .44f}, P_.trim, H);
  if (m.prof == 2) B({0, .5f, 0}, {.46f, .12f, .46f}, 0x333333, H);
  if (m.prof == 3) { B({0, .54f, 0}, {.46f, .1f, .46f}, 0x8a6b4a, H); B({0, .62f, 0}, {.2f, .16f, .46f}, 0x8a6b4a, H); }
  if (P_.hood) { B({0, .3f, .2f}, {.48f, .5f, .12f}, P_.robe, H); B({0, .56f, 0}, {.48f, .12f, .48f}, P_.robe, H); B({-.24f, .3f, 0}, {.06f, .5f, .48f}, P_.robe, H); B({.24f, .3f, 0}, {.06f, .5f, .48f}, P_.robe, H); }
}
// name tags with hearts, the lines at the bottom, and the talk window
void Life::villHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  ImFont* bf = bodyFont(); ImGuiIO& gio = ImGui::GetIO(); const bool click = ImGui::IsMouseClicked(0); const ImVec2 mp = gio.MousePos;
  auto text = [&](const std::string& s0, float sz, ImVec2 a, ImU32 col, float al = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); a.x -= ts.x * al; dl->AddText(bf, sz, a, col, s.c_str()); return ts; };
  auto hearts = [&](ImVec2 c, int n, float sz) { for (int i = 0; i < n; i++) { const ImVec2 p(c.x + (i - (n - 1) / 2.f) * sz * 1.3f, c.y); dl->AddCircleFilled({p.x - sz * .26f, p.y}, sz * .3f, IM_COL32(230, 60, 80, 255)); dl->AddCircleFilled({p.x + sz * .26f, p.y}, sz * .3f, IM_COL32(230, 60, 80, 255)); dl->AddTriangleFilled({p.x - sz * .55f, p.y + sz * .05f}, {p.x + sz * .55f, p.y + sz * .05f}, {p.x, p.y + sz * .6f}, IM_COL32(230, 60, 80, 255)); } };
  for (const Mob& m : mobs) { if (m.kind != MK_VILL || glm::length(m.p - io_.pos) > 10) continue; ImVec2 sp; if (!proj(m.p + glm::dvec3(0, 2.25, 0), sp)) continue;
    int h = 0; vLevelName(m.fr, h); const std::string v = pge::visualText(vName(m)); const ImVec2 ts = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({sp.x - ts.x / 2 - 8 * K, sp.y - 2 * K}, {sp.x + ts.x / 2 + 8 * K, sp.y + ts.y + 2 * K}, IM_COL32(0, 0, 0, 115), 4 * K);
    dl->AddText(bf, 14 * K, {sp.x - ts.x / 2, sp.y}, m.fr >= 50 ? IM_COL32(125, 255, 138, 255) : IM_COL32(255, 255, 255, 255), v.c_str()); if (h) hearts({sp.x, sp.y - 10 * K}, h, 10 * K); }
  { float y = S.y - 200 * K; for (int i = (int)vSubs_.size() - 1; i >= 0; i--) { const VSub& s = vSubs_[i]; const float a = std::min(1.f, s.t / .5f);
      const std::string line = s.who + ": " + s.text; const std::string v = pge::visualText(line); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, v.c_str());
      dl->AddRectFilled({S.x / 2 - ts.x / 2 - 12 * K, y - 4 * K}, {S.x / 2 + ts.x / 2 + 12 * K, y + ts.y + 4 * K}, IM_COL32(0, 0, 0, (int)(150 * a)), 6 * K); dl->AddText(bf, 15 * K, {S.x / 2 - ts.x / 2, y}, IM_COL32(255, 255, 255, (int)(255 * a)), v.c_str()); y -= ts.y + 12 * K; } }
  Mob* vp = vFind(vOpenNum_); if (!vp) return; Mob& v = *vp; K = std::min(K, S.y / 760.f);
  const float W = 560 * K, H = 640 * K, x0 = S.x / 2 - W / 2, x1 = x0 + W, y0 = S.y / 2 - H / 2; auto in = [&](ImVec2 a, ImVec2 b) { return mp.x >= a.x && mp.x < b.x && mp.y >= a.y && mp.y < b.y; };
  dl->AddRectFilled({x0, y0}, {x1, y0 + H}, IM_COL32(24, 26, 30, 240), 10 * K); dl->AddRect({x0, y0}, {x1, y0 + H}, IM_COL32(120, 90, 50, 255), 10 * K, 0, 2 * K);
  // the face (unibrow, green eyes, the big nose), name, profession, friendship
  { const ImVec2 f0(x1 - 80 * K, y0 + 16 * K); dl->AddRectFilled(f0, {f0.x + 62 * K, f0.y + 70 * K}, IM_COL32(185, 138, 106, 255), 6 * K); dl->AddRectFilled({f0.x + 12 * K, f0.y + 20 * K}, {f0.x + 50 * K, f0.y + 25 * K}, IM_COL32(59, 42, 28, 255));
    dl->AddRectFilled({f0.x + 14 * K, f0.y + 28 * K}, {f0.x + 24 * K, f0.y + 34 * K}, IM_COL32(47, 154, 58, 255)); dl->AddRectFilled({f0.x + 38 * K, f0.y + 28 * K}, {f0.x + 48 * K, f0.y + 34 * K}, IM_COL32(47, 154, 58, 255)); dl->AddRectFilled({f0.x + 26 * K, f0.y + 30 * K}, {f0.x + 36 * K, f0.y + 54 * K}, IM_COL32(169, 120, 90, 255)); }
  int h = 0; const char* lvn = vLevelName(v.fr, h); text(vName(v), 20 * K, {x1 - 96 * K, y0 + 16 * K}, IM_COL32(255, 220, 150, 255), 1); text(VPROF[std::clamp(v.prof, 0, 5)].n, 13 * K, {x1 - 96 * K, y0 + 44 * K}, IM_COL32(200, 200, 200, 255), 1);
  dl->AddRectFilled({x0 + 70 * K, y0 + 66 * K}, {x1 - 96 * K, y0 + 72 * K}, IM_COL32(50, 50, 50, 255), 3 * K); dl->AddRectFilled({x1 - 96 * K - (W - 166 * K) * v.fr / 100.f, y0 + 66 * K}, {x1 - 96 * K, y0 + 72 * K}, IM_COL32(125, 255, 138, 255), 3 * K);
  text(std::string(lvn) + " · " + std::to_string((int)std::lround(v.fr)) + "/100", 12 * K, {x1 - 96 * K, y0 + 76 * K}, IM_COL32(170, 230, 170, 255), 1); if (h) hearts({x0 + 120 * K, y0 + 82 * K}, h, 11 * K);
  { const ImVec2 a(x0 + 14 * K, y0 + 14 * K), b(x0 + 46 * K, y0 + 46 * K); const bool hv = in(a, b); dl->AddRectFilled(a, b, hv ? IM_COL32(200, 60, 50, 255) : IM_COL32(60, 60, 60, 255), 6 * K);
    dl->AddLine({a.x + 9 * K, a.y + 9 * K}, {b.x - 9 * K, b.y - 9 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); dl->AddLine({b.x - 9 * K, a.y + 9 * K}, {a.x + 9 * K, b.y - 9 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); if (hv && click) { vClose(); return; } }
  text("مكعباتك: " + std::to_string((long long)cubes()), 13 * K, {x0 + 56 * K, y0 + 22 * K}, IM_COL32(120, 220, 255, 255));
  // the talk (or the trades)
  float y = y0 + 104 * K; const float logH = vShowTr_ ? (v.prof == 5 ? 60 * K : 150 * K) : 330 * K;
  dl->AddRectFilled({x0 + 14 * K, y}, {x1 - 14 * K, y + logH}, IM_COL32(14, 15, 18, 255), 6 * K);
  { float ly = y + logH - 8 * K; dl->PushClipRect({x0 + 14 * K, y}, {x1 - 14 * K, y + logH}, true);
    for (int i = (int)vLog_.size() - 1; i >= 0 && ly > y; i--) { const VLine& l = vLog_[i]; const std::string vt = pge::visualText(l.text); const float maxW = W * .7f;
      const ImVec2 ts = bf->CalcTextSizeA(14 * K, maxW, maxW, vt.c_str()); ly -= ts.y + 14 * K; const float bx1 = l.me ? x0 + 28 * K + ts.x + 16 * K : x1 - 28 * K, bx0 = bx1 - ts.x - 16 * K;
      dl->AddRectFilled({bx0, ly}, {bx1, ly + ts.y + 8 * K}, l.me ? IM_COL32(40, 90, 150, 255) : IM_COL32(70, 58, 40, 255), 8 * K); dl->AddText(bf, 14 * K, {bx0 + 8 * K, ly + 4 * K}, IM_COL32(255, 255, 255, 255), vt.c_str(), nullptr, maxW); }
    dl->PopClipRect(); }
  y += logH + 8 * K;
  if (vShowTr_) { int shown = 0;
    for (int i = 0; i < (int)(sizeof VTRADES / sizeof VTRADES[0]); i++) { const VTrade& t = VTRADES[i]; if (t.prof != v.prof) continue; shown++;
      const ImVec2 a(x0 + 14 * K, y), b(x1 - 14 * K, y + 34 * K); const bool hv = in(a, b); const VItem g = t.give[0], r = t.get[0];
      const bool ok = P.mode == Mode::Survival && (g.m == 0 ? cubes() >= g.n : P.inv.count(g.m) >= g.n);
      dl->AddRectFilled(a, b, hv ? IM_COL32(80, 70, 50, 255) : ok ? IM_COL32(45, 60, 40, 255) : IM_COL32(40, 40, 44, 255), 6 * K);
      auto item = [&](VItem it, float xr) { if (it.m == 0) return text(std::to_string(it.n) + " مكعب", 14 * K, {xr, a.y + 8 * K}, IM_COL32(120, 220, 255, 255), 1).x;
        if (iconFn) iconFn(dl, it.m, {xr - 26 * K, a.y + 4 * K}, {xr, a.y + 30 * K}); return 30 * K + text(std::to_string(it.n) + " " + MAT_NAME[it.m], 14 * K, {xr - 30 * K, a.y + 8 * K}, IM_COL32(240, 240, 240, 255), 1).x; };
      const float w1 = item(g, b.x - 10 * K); text("←", 16 * K, {b.x - 24 * K - w1, a.y + 6 * K}, IM_COL32(255, 207, 74, 255), 1); item(r, b.x - 50 * K - w1);
      if (hv && click) vTrade(v, i); y += 40 * K; }
    if (!shown) text("هذا القروي ما يتاجر.", 14 * K, {S.x / 2, y + 6 * K}, IM_COL32(200, 200, 200, 255), .5f);
  }
  // the quick questions
  { const char* Q[7] = {"سلام", "وش تسوي؟", "نتصاحب؟", "تجارة", "هدية", v.follow ? "خلك هنا" : "تعال معي", "نصيحة"}; float bx = x1 - 14 * K; float by = y0 + H - 108 * K;
    for (int i = 0; i < 7; i++) { if (i == 5 && v.fr < 50) continue; const std::string q = Q[i]; const float w = bf->CalcTextSizeA(13 * K, FLT_MAX, 0, pge::visualText(q).c_str()).x + 22 * K;
      if (bx - w < x0 + 14 * K) { bx = x1 - 14 * K; by += 36 * K; } const ImVec2 a(bx - w, by), b(bx, by + 30 * K); const bool hv = in(a, b);
      dl->AddRectFilled(a, b, hv ? IM_COL32(255, 207, 74, 255) : IM_COL32(52, 56, 64, 255), 6 * K); text(q, 13 * K, {(a.x + b.x) / 2, a.y + 7 * K}, hv ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, 255), .5f);
      if (hv && click) { if (i == 4) { vLog_.push_back({true, "خذ هذي هدية"}); vGift(v); } else if (i == 3) { vLog_.push_back({true, "تجارة"}); vShowTr_ = !vShowTr_; if (vShowTr_) { const std::string r = vReply(v, "تجارة"); if (!r.empty()) vSay(v, r); } } else vPlayer(i == 6 ? "ساعدني" : q); }
      bx -= w + 6 * K; } }
  // what you type (Enter sends, Esc closes)
  { const ImVec2 a(x0 + 14 * K, y0 + H - 40 * K), b(x1 - 14 * K, y0 + H - 10 * K); dl->AddRectFilled(a, b, IM_COL32(10, 10, 12, 255), 6 * K);
    const bool blink = std::fmod(SDL_GetTicks() / 500.0, 2.0) < 1; const std::string shown = vInput_.empty() ? std::string("اكتب للقروي… (عن عالم اللعبة) · Enter يرسل") : vInput_ + (blink ? "|" : " ");
    text(shown, 14 * K, {b.x - 10 * K, a.y + 6 * K}, vInput_.empty() ? IM_COL32(130, 130, 130, 255) : IM_COL32(255, 255, 255, 255), 1); }
}
}  // namespace blocki
