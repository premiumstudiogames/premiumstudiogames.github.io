// BLOCK I (C++): PMS (PREMIUM Modular System) in the game — the parts you download from inside it, like DLC: the open world
// (طور اللعب), each BLOCK STORY MODE part, each official island. Premium Games puts a part in <game>\PMS\<id>\ (its files at their
// own places + pms.json) and writes PMS\.progress.json while it downloads; the game asks for one by a line in its events file.
#pragma once
#include <string>
#include <vector>

namespace blocki {

struct PmsPart { std::string id, name, desc; long long size = 0; };
struct PmsProg { std::string id, state, err; double frac = 0; };   // state: download · done · error · removed · ""

void pmsInit(const std::string& gameDir, const std::string& dataDir);
const std::vector<PmsPart>& pmsParts();                 // every part the game has (Premium Games' catalog, or the built-in list)
bool pmsHas(const std::string& id);                     // in (its files are here)
const std::string& pmsDataDir();   // the game's data folder
std::string pmsFile(const std::string& id, const std::string& rel);   // a file of a part ("data/story/part-01.json"), "" if it isn't in
bool pmsCanAsk();                                       // started by Premium Games (it downloads the parts)
bool pmsAsk(const std::vector<std::string>& ids, bool add);   // download (add) or remove these
PmsProg pmsProgress();
void pmsTick(double now);                               // looks at the folder again now and then (a part arrives while you play)

}  // namespace blocki
