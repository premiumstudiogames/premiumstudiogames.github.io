// The debugger (debugger.h): finding where a statement starts in a script (strings, comments, template literals, regular
// expressions, object literals and class bodies told apart), the breakpoints.
#include "debugger.h"
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

namespace pge {

static bool idStart(char c) { return std::isalpha((unsigned char)c) || c == '_' || c == '$' || (unsigned char)c >= 0x80; }
static bool idChar(char c) { return idStart(c) || std::isdigit((unsigned char)c); }

std::string dbgInstrument(const std::string& code, const std::string& script, std::vector<int>* lines, std::vector<std::string>* names) {
  const std::string sq = nlohmann::json(script).dump();
  struct Ins { size_t at, len; std::string text; };   // insert (len 0) or replace
  std::vector<Ins> ins; std::set<std::string> nm;
  std::vector<char> st;            // B block, O object / other, C class body, P paren, K bracket, E template ${ }, Q template text
  std::vector<size_t> parenAt;     // where each P opened
  char prevSig = 0; std::string prevWord; bool wordJustBefore = false; std::string declNext;   // let / const / var: the next name is declared
  std::string beforeParen;         // the word before the last "(" (function NAME ( ... ))
  int line = 1; bool lineStart = true; size_t n = code.size(), i = 0;
  auto top = [&]() -> char { return st.empty() ? 'B' : st.back(); };
  auto params = [&](size_t a, size_t b) {   // the names in a parameter list (plain names and defaults; destructuring skipped)
    int depth = 0; bool expect = true;
    for (size_t k = a; k < b; k++) { char c = code[k];
      if (c == '(' || c == '[' || c == '{') { depth++; expect = false; continue; } if (c == ')' || c == ']' || c == '}') { depth--; continue; }
      if (depth == 0 && c == ',') { expect = true; continue; }
      if (depth == 0 && expect && idStart(c)) { size_t e = k; while (e < b && idChar(code[e])) e++; std::string w = code.substr(k, e - k); if (w != "async") { nm.insert(w); expect = false; } k = e - 1; continue; }
      if (!std::isspace((unsigned char)c) && c != '.') expect = expect && false; } };
  auto skipTemplateText = [&]() {   // inside `...`: to its end or to ${
    while (i < n) { char c = code[i];
      if (c == '\\') { i += 2; continue; }
      if (c == '\n') { line++; i++; continue; }
      if (c == '`') { st.pop_back(); i++; prevSig = '`'; wordJustBefore = false; return; }
      if (c == '$' && i + 1 < n && code[i + 1] == '{') { st.push_back('E'); i += 2; prevSig = '{'; wordJustBefore = false; return; }
      i++; } };
  while (i < n) {
    if (!st.empty() && st.back() == 'Q') { skipTemplateText(); continue; }
    char c = code[i];
    if (c == '\n') { line++; lineStart = true; i++; continue; }
    if (std::isspace((unsigned char)c)) { i++; continue; }
    // comments (and the Blueprint compiler's node marks)
    if (c == '/' && i + 1 < n && code[i + 1] == '/') { while (i < n && code[i] != '\n') i++; continue; }
    if (c == '/' && i + 1 < n && code[i + 1] == '*') {
      size_t e = code.find("*/", i + 2); if (e == std::string::npos) e = n; else e += 2;
      if (code.compare(i, 6, "/*@bp:") == 0) { int node = std::atoi(code.c_str() + i + 6); if (node > 0) ins.push_back({i, e - i, "__dbgN(" + sq + "," + std::to_string(node) + ",(__x)=>eval(__x));"}); }
      for (size_t k = i; k < e; k++) if (code[k] == '\n') { line++; lineStart = true; }
      i = e; continue; }
    // the first thing on a line: can a statement start here?
    if (lineStart) { lineStart = false;
      std::string w; if (idStart(c)) { size_t e = i; while (e < n && idChar(code[e])) e++; w = code.substr(i, e - i); }
      bool ok = top() == 'B' && (prevSig == 0 || prevSig == ';' || prevSig == '{' || prevSig == '}');
      if (ok && std::string("([`+-*/%.,?:)]}=<>&|^!~").find(c) != std::string::npos) ok = false;
      if (ok && (w == "else" || w == "catch" || w == "finally" || w == "case" || w == "default" || (w == "while" && prevSig == '}'))) ok = false;
      if (ok && prevSig == '{' && st.empty()) ok = true;
      if (ok) { ins.push_back({i, 0, "__dbgL(" + sq + "," + std::to_string(line) + ",(__x)=>eval(__x));"}); if (lines) lines->push_back(line); } }
    // strings
    if (c == '"' || c == '\'') { char q = c; i++; while (i < n && code[i] != q) { if (code[i] == '\\') i++; else if (code[i] == '\n') { line++; } i++; } i++; prevSig = q; wordJustBefore = false; continue; }
    if (c == '`') { st.push_back('Q'); i++; continue; }
    // regular expressions (where a value is expected)
    if (c == '/') { bool re = prevSig == 0 || std::string("(,=:[!&|?{};+-*%<>~^").find(prevSig) != std::string::npos ||
        (wordJustBefore && (prevWord == "return" || prevWord == "typeof" || prevWord == "case" || prevWord == "do" || prevWord == "else" || prevWord == "in" || prevWord == "of" || prevWord == "new" || prevWord == "delete" || prevWord == "void" || prevWord == "throw"));
      if (re) { i++; bool cls = false; while (i < n && code[i] != '\n') { char d = code[i]; if (d == '\\') { i += 2; continue; } if (d == '[') cls = true; else if (d == ']') cls = false; else if (d == '/' && !cls) break; i++; }
        i++; while (i < n && idChar(code[i])) i++; prevSig = '/'; wordJustBefore = false; continue; } }
    // words
    if (idStart(c)) { size_t e = i; while (e < n && idChar(code[e])) e++; std::string w = code.substr(i, e - i);
      if (!declNext.empty()) { if (w != "async") nm.insert(w); declNext.clear(); }
      if (w == "let" || w == "const" || w == "var" || w == "function" || w == "class") declNext = w;
      prevWord = w; wordJustBefore = true; prevSig = code[e - 1]; i = e;
      // a single parameter arrow: x => ...
      size_t k = e; while (k < n && (code[k] == ' ' || code[k] == '\t')) k++; if (k + 1 < n && code[k] == '=' && code[k + 1] == '>') nm.insert(w);
      continue; }
    if (std::isdigit((unsigned char)c)) { while (i < n && (std::isalnum((unsigned char)code[i]) || code[i] == '.' || code[i] == '_')) i++; prevSig = '0'; wordJustBefore = false; continue; }
    // brackets
    if (c == '{') { char kind = 'O';
      bool arrow = prevSig == '>' && i >= 2; if (arrow) { size_t k = i; while (k > 0 && std::isspace((unsigned char)code[k - 1])) k--; arrow = k >= 2 && code[k - 2] == '=' && code[k - 1] == '>'; }
      if (prevSig == ')' || arrow) kind = 'B';
      else if (wordJustBefore && (prevWord == "else" || prevWord == "try" || prevWord == "finally" || prevWord == "do")) kind = 'B';
      else if (prevSig == 0 || prevSig == ';' || prevSig == '{' || prevSig == '}') kind = top() == 'B' ? 'B' : 'O';
      else if (prevSig == ':') kind = top() == 'B' ? 'B' : 'O';
      else if (wordJustBefore && prevWord != "return" && prevWord != "typeof" && prevWord != "in" && prevWord != "of" && prevWord != "new") kind = 'C';
      st.push_back(kind); prevSig = '{'; wordJustBefore = false; i++; continue; }
    if (c == '}') { if (!st.empty() && st.back() == 'E') { st.pop_back(); i++; continue; }   // back into the template's text
      if (!st.empty()) st.pop_back(); prevSig = '}'; wordJustBefore = false; i++; continue; }
    if (c == '(') { beforeParen = wordJustBefore ? prevWord : ""; st.push_back('P'); parenAt.push_back(i + 1); prevSig = '('; wordJustBefore = false; i++; continue; }
    if (c == ')') { if (!st.empty() && st.back() == 'P') st.pop_back(); size_t a = parenAt.empty() ? i : parenAt.back(); if (!parenAt.empty()) parenAt.pop_back();
      size_t k = i + 1; while (k < n && std::isspace((unsigned char)code[k])) k++;
      bool fnParams = (k + 1 < n && code[k] == '=' && code[k + 1] == '>') || (k < n && code[k] == '{');
      if (fnParams && beforeParen != "if" && beforeParen != "while" && beforeParen != "for" && beforeParen != "switch" && beforeParen != "catch") params(a, i);
      if (beforeParen == "catch") params(a, i);
      prevSig = ')'; wordJustBefore = false; i++; continue; }
    if (c == '[') { st.push_back('K'); prevSig = '['; wordJustBefore = false; i++; continue; }
    if (c == ']') { if (!st.empty() && st.back() == 'K') st.pop_back(); prevSig = ']'; wordJustBefore = false; i++; continue; }
    if (c == ';' && !declNext.empty()) declNext.clear();
    prevSig = c; wordJustBefore = false; i++;
  }
  std::string out = code;
  std::sort(ins.begin(), ins.end(), [](const Ins& a, const Ins& b) { return a.at > b.at; });
  for (auto& x : ins) out.replace(x.at, x.len, x.text);
  if (names) { names->assign(nm.begin(), nm.end()); }
  return out;
}

bool Debugger::toggleLine(const std::string& s, int line) { auto& b = lineBps[s]; if (b.count(line)) { b.erase(line); return false; } b.insert(line); return true; }
bool Debugger::toggleNode(const std::string& s, int node) { auto& b = nodeBps[s]; if (b.count(node)) { b.erase(node); return false; } b.insert(node); return true; }
bool Debugger::canStop(const std::string& s, int line) const { auto it = stopLines.find(s); return it != stopLines.end() && std::find(it->second.begin(), it->second.end(), line) != it->second.end(); }
int Debugger::nearestStop(const std::string& s, int line) const { auto it = stopLines.find(s); if (it == stopLines.end()) return 0; int best = 0; for (int l : it->second) if (l >= line && (!best || l < best)) best = l; return best; }
}
