// ---- the marketplace's goods and your cubes (ماركت بلايس, the original's shop): outfits worn in every world, vehicles and parts
// that reach your bag in a survival world, add-ons (the cube doubler, the bigger stacks, packs). Kept with the trophies.
namespace blocki {
const Outfit OUTFITS[7] = {
  {0, "الزي العادي", "ملابسك اللي اخترتها في شخصيتي", 0, {0, 0, 0, 0}, 0, 0, false, false},
  {1, "عسكري صحراوي", "تمويه صحراوي مع خوذة وسترة تكتيكية", 300, {0xc8b48a, 0xa8915f, 0x7d6a45, 0xd9c9a3}, 0x8a7a52, 0xa8915f, false, false},
  {2, "عسكري غابات", "تمويه أخضر للغابات مع خوذة وسترة", 300, {0x5b6b3a, 0x3e4a2a, 0x7a7f4a, 0x2a2f1e}, 0x3e4a2a, 0x4f5a33, false, false},
  {3, "عسكري حضري", "تمويه رمادي للمدن", 400, {0x8a8d90, 0x5d6064, 0xb4b6b8, 0x3a3c3f}, 0x3a3c3f, 0x5d6064, false, false},
  {4, "بحري", "تمويه أزرق رقمي للقوات البحرية", 400, {0x3d5a80, 0x24395a, 0x6a86a8, 0x1a2638}, 0x24395a, 0x2e4566, false, false},
  {5, "قوات خاصة", "أسود كامل مع نظارة ليلية وسترة ثقيلة", 700, {0x2a2b2e, 0x1b1c1e, 0x3a3c40, 0x121314}, 0x1b1c1e, 0x24252a, true, false},
  {6, "طيار مقاتل", "بدلة طيران زيتية مع خوذة ونظارة", 600, {0x6b7246, 0x5c623c, 0x7a8152, 0x5c623c}, 0x4a4f30, 0xd8d8d0, false, true}};
const ShopItem SHOP_VEH[7] = {{39, 1500, "سيارة رياضية جاهزة تنحط وتمشي"}, {41, 1800, "بيك أب قوي للمشاوير والحمولة"}, {92, 3000, "قاطرة ديزل V20 للبضائع"}, {105, 5000, "قطار سريع كهربائي E6"},
                              {95, 600, "عربة بضائع للقطار"}, {97, 700, "عربة صهريج"}, {98, 700, "عربة حبوب وفحم"}};
const ShopItem SHOP_PART[7] = {{49, 1200, "محرك V20 بقوة 3,000 حصان"}, {104, 2500, "أقوى محرك كهربائي: 10,000 حصان"}, {102, 900, "محرك كهربائي 2,500 حصان"}, {109, 400, "معول ألماس يكسر الصخر بسرعة"},
                               {107, 350, "سيف ألماس"}, {93, 900, "قاذفة صواريخ"}, {94, 60, "صاروخ ×1"}};
const int STACKS[6] = {64, 100, 500, 1000, 5000, 10000}, STACK_P[6] = {0, 300, 800, 1500, 3000, 5000};
double shopCubes() { return cubes(); }
void shopEarn(double n) { addCubes(n * (shopAddon("x2") ? 2 : 1)); }
bool shopPay(int p, std::string& msg) { const double c = cubes(); if (c < p) { char b[96]; std::snprintf(b, sizeof b, "ما يكفي، تحتاج %.0f كيوب زيادة", p - c); msg = b; return false; } stat("cubes", -p); stat("cubesSpent", p); trophiesSave(); return true; }
int outfitWorn() { return std::clamp((int)statValue("outfit"), 0, 6); }
bool outfitOwned(int id) { return id == 0 || statValue("outOwn" + std::to_string(id)) > 0; }
void outfitOwn(int id) { if (!outfitOwned(id)) stat("outOwn" + std::to_string(id), 1); trophiesSave(); }
void outfitSet(int id) { stat("outfit", id - statValue("outfit")); trophiesSave(); }
void shopStash(int m, int n) { stat("stash" + std::to_string(m), n); trophiesSave(); }
std::vector<std::pair<int, int>> shopStashList() { std::vector<std::pair<int, int>> v; for (auto& [k, x] : g_stats) if (k.rfind("stash", 0) == 0 && x > 0) v.push_back({std::atoi(k.c_str() + 5), (int)x}); return v; }
void shopStashClear() { for (auto& [k, x] : g_stats) if (k.rfind("stash", 0) == 0) x = 0; g_troDirty = true; trophiesSave(); }
bool shopAddon(const char* id) { return statValue(std::string("addon_") + id) > 0; }
void shopAddonSet(const char* id) { if (!shopAddon(id)) stat(std::string("addon_") + id, 1); trophiesSave(); }
int shopStackLv() { return std::clamp((int)statValue("stackLv"), 0, 5); }
void shopStackSet(int lv) { stat("stackLv", lv - statValue("stackLv")); g_stackMax = STACKS[std::clamp(lv, 0, 5)]; trophiesSave(); }
long long scoreOf() { return (long long)(statValue("t") / 60) * 2 + (long long)statValue("brk") + (long long)statValue("plc") + (long long)statValue("tree") * 10 + (long long)statValue("k_sheep") * 5; }
const ModDef MODS[9] = {
  {"p_real", "pack", "حزمة الواقعية", "Deep Voxel + Dynamic Lights + Cubic Sun & Moon بسعر أقل", 2600, {0xc86a6a, 0xffb347, 0x3cf0a0}, {"deep", "light", "cube"}},
  {"p_cine", "pack", "الحزمة السينمائية", "Immersive Interfaces + Nature X + Cubic Sun & Moon", 2200, {0x8a5a2b, 0x5aa0e8, 0xe88a1f}, {"chest", "nat", "cube"}},
  {"chest", "mod", "Immersive Interfaces", "الصندوق ينفتح قدامك بأنيميشن والخانات تطلع منه", 800, {0x8a5a2b, 0x5b3a1a, 0xc9c9c9}, {nullptr, nullptr, nullptr}},
  {"cube", "mod", "Cubic Sun & Moon", "شمس وقمر مكعبات تدور بالسما، وشفق قطبي ملوّن بالليل", 1000, {0xffd23d, 0xd9dde6, 0x3cf0a0}, {nullptr, nullptr, nullptr}},
  {"light", "mod", "Dynamic Lights", "الشعلة بيدك تنوّر اللي حولك وتتحرك معك", 900, {0xffb347, 0x2a2018, 0xffe08a}, {nullptr, nullptr, nullptr}},
  {"deep", "shader", "Deep Voxel", "كل بكسل في البلوكة يصير بارز بعمق حقيقي، مع ظلاله (Vulkan)", 1500, {0xc86a6a, 0xe6e1e8, 0xffd27a}, {nullptr, nullptr, nullptr}},
  {"nat", "rp", "Nature X", "خريف كامل: أوراق حمراء وبرتقالية، عشب ذهبي، وأوراق تتساقط من الأشجار", 1200, {0xc8401e, 0xe88a1f, 0xf2c23a}, {nullptr, nullptr, nullptr}},
  {"story", "load", "Story Loading", "شاشة التحميل الأساسية: الأرض والعالم واسمه وشريط التحميل", 0, {0x5aa0e8, 0xf3eee4, 0xe8a83a}, {nullptr, nullptr, nullptr}},
  {"classicLS", "load", "الكلاسيكية", "الشاشة السوداء القديمة مع أيقونة الحفظ في الزاوية", 0, {0x000000, 0xffffff, 0x888888}, {nullptr, nullptr, nullptr}}};
static std::string modK(const char* id) { return std::string("mod_") + id; }
bool modOn(const char* id) { if (!std::strcmp(id, "story")) return !modOn("classicLS"); return statValue(modK(id)) >= 2; }   // 0 not owned · 1 owned, off · 2 on
static bool ownOne(const char* id) { return !std::strcmp(id, "story") || !std::strcmp(id, "classicLS") || statValue(modK(id)) >= 1; }
bool modOwned(const ModDef& m) { if (m.inc[0]) { for (auto* i : m.inc) if (i && !ownOne(i)) return false; return true; } return ownOne(m.id); }
bool modIsOn(const ModDef& m) { if (m.inc[0]) { for (auto* i : m.inc) if (i && !modOn(i)) return false; return true; } return modOn(m.id); }
static void setOne(const char* id, int v) { if (!std::strcmp(id, "story")) return; stat(modK(id), v - statValue(modK(id))); }
void modBuy(const ModDef& m) { if (m.inc[0]) { for (auto* i : m.inc) if (i) setOne(i, 2); } else setOne(m.id, 2); trophiesSave(); }
void modToggle(const ModDef& m) {
  if (!std::strcmp(m.cat, "load")) { setOne("classicLS", !std::strcmp(m.id, "classicLS") ? 2 : 1); trophiesSave(); return; }   // the loading screens: one of them
  const bool on = modIsOn(m); if (m.inc[0]) { for (auto* i : m.inc) if (i) setOne(i, on ? 1 : 2); } else setOne(m.id, on ? 1 : 2); trophiesSave(); }
// in a survival world: what you bought reaches your bag; the stacks the shop sold; a cube for every 10 blocks broken or placed
void Life::shopTick(double dt, bool survival) {
  g_stackMax = STACKS[shopStackLv()];
  if (statValue("gift10k") <= 0 && giftT_ > 6) { stat("gift10k", 1); addCubes(10000); trophiesSave(); P.say("هدية: وصلتك 10,000 كيوب"); } giftT_ += dt;
  const double a = statValue("brk") + statValue("plc"); if (shopA_ < 0) shopA_ = a; if (a - shopA_ >= 10) { shopA_ = a; shopEarn(1); }
  shopT_ -= dt; if (shopT_ > 0 || !survival || zr || P.mode != Mode::Survival) return; shopT_ = 2;
  const auto L = shopStashList(); if (L.empty()) return; int n = 0; for (auto& [m, k] : L) if (m > 0 && m < NMATS) { P.give(m, k); n += k; }
  shopStashClear(); P.say("وصلت مشترياتك من الماركت بلايس (" + std::to_string(n) + " غرض)");
}
}  // namespace blocki
