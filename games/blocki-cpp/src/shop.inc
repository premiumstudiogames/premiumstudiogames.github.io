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
// in a survival world: what you bought reaches your bag; the stacks the shop sold; a cube for every 10 blocks broken or placed
void Life::shopTick(double dt, bool survival) {
  g_stackMax = STACKS[shopStackLv()];
  const double a = statValue("brk") + statValue("plc"); if (shopA_ < 0) shopA_ = a; if (a - shopA_ >= 10) { shopA_ = a; shopEarn(1); }
  shopT_ -= dt; if (shopT_ > 0 || !survival || zr || P.mode != Mode::Survival) return; shopT_ = 2;
  const auto L = shopStashList(); if (L.empty()) return; int n = 0; for (auto& [m, k] : L) if (m > 0 && m < NMATS) { P.give(m, k); n += k; }
  shopStashClear(); P.say("وصلت مشترياتك من الماركت بلايس (" + std::to_string(n) + " غرض)");
}
}  // namespace blocki
