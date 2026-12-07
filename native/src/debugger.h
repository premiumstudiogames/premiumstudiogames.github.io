#pragma once
// The script and Blueprint debugger (like Visual Studio's and Unreal's Blueprint debugger), in the editor's Play:
// breakpoints on script lines and on Blueprint nodes, the game stops there (the editor keeps running: look around, read the
// values of the variables, the call stack, watches), then Continue, Step Over, Step Into, Step Out or Stop.
//
// How: in Play, each script's code gets a call before every statement that can stop it - __dbgL("SC_Door", 12, x => eval(x))
// (same line numbers: nothing is added on a line of its own) - and every Blueprint node a call at its start (its compiled code
// has a /*@bp:12*/ mark there). The eval gives the debugger the stopped function's own variables. Shipped games have none of it.
#include <string>
#include <vector>
#include <map>
#include <set>
#include <functional>

namespace pge {

// the code with the debugger's calls: before each statement that starts a line (and at Blueprint marks); `lines` gets the lines
// that can stop, `names` the names the script declares (shown as its variables where they exist). Same line numbers as the code.
std::string dbgInstrument(const std::string& code, const std::string& script, std::vector<int>* lines = nullptr, std::vector<std::string>* names = nullptr);

struct DbgVar { std::string name, value; };
struct DbgHit {
  std::string script; int line = 0, node = 0;   // a script's line, or a Blueprint's node (line 0)
  std::string actor, error;                     // error: stopped because the script failed
  std::vector<std::string> stack;               // "onUpdate (SC_Door:12)", the newest first
  std::vector<DbgVar> locals;
};
enum class DbgAction { Continue, StepOver, StepInto, StepOut, Stop };

class Debugger {
public:
  std::map<std::string, std::set<int>> lineBps;   // script -> its lines with a breakpoint (1-based)
  std::map<std::string, std::set<int>> nodeBps;   // Blueprint (its script) -> nodes with a breakpoint
  std::map<std::string, std::vector<int>> stopLines;   // the lines that can stop (from the instrumenting)
  std::map<std::string, std::vector<std::string>> names;
  std::map<std::string, std::map<int, std::vector<std::pair<std::string, std::string>>>> pinExprs;   // Blueprint -> node -> (pin, expression)
  std::vector<std::string> watches;               // expressions to show while stopped
  bool pauseOnErrors = true;
  // the editor: runs itself while the game stands still at `hit` and returns what to do next
  std::function<DbgAction(DbgHit& hit)> onPause;
  // while stopped: evaluates an expression where the game stopped ("" = not stopped)
  std::function<std::string(const std::string&)> evalHere;
  // the flow: the game time each Blueprint node last ran (its graph glows), lines that ran
  std::map<std::pair<std::string, int>, double> ran;
  bool paused = false; DbgHit hit; int stops = 0;
  // stepping
  DbgAction step = DbgAction::Continue; int stepDepth = 0;
  bool toggleLine(const std::string& script, int line);   // true = now set
  bool toggleNode(const std::string& script, int node);
  bool hasLine(const std::string& s, int line) const { auto it = lineBps.find(s); return it != lineBps.end() && it->second.count(line); }
  bool hasNode(const std::string& s, int node) const { auto it = nodeBps.find(s); return it != nodeBps.end() && it->second.count(node); }
  bool canStop(const std::string& s, int line) const;     // a statement starts on that line
  int nearestStop(const std::string& s, int line) const;  // the first line at or after it that can stop (0 = none)
};
}
