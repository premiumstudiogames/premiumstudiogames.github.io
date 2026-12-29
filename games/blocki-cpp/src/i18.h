#pragma once
// Languages (the original's I18): Arabic (Fusha as written · Saudi) or English (British · American). Every Arabic text the
// game draws passes through here (pge's text hook): a whole sentence from the table, a pattern with numbers in it ({} or the
// printf parts), the pieces between « · », and last the known words inside it. Item names stay as they are (like the original).
#include <string>
namespace blocki {
enum Lang { LANG_FUSHA = 0, LANG_SAUDI = 1, LANG_UK = 2, LANG_US = 3 };
void i18Load(const std::string& dataDir);
void i18Set(int lang);    // switches every text at once
int i18Lang();
bool i18En();
std::string tr(const std::string& s);   // the text in the chosen language (unchanged when there's nothing for it)
}
