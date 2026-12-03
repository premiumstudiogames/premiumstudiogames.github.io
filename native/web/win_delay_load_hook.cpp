// Windows: the module links against node.exe's functions; the game's program may have another name (BLOCKFALL.exe is
// Node with the runtime inside), so node.exe is looked up as the program itself.
#ifdef _WIN32
#include <windows.h>
#include <delayimp.h>
#include <cstring>
static FARPROC WINAPI load_exe_hook(unsigned int event, DelayLoadInfo* info) {
  if (event != dliNotePreLoadLibrary) return nullptr;
  if (_stricmp(info->szDll, "node.exe") != 0) return nullptr;
  return (FARPROC)GetModuleHandle(nullptr);
}
decltype(__pfnDliNotifyHook2) __pfnDliNotifyHook2 = load_exe_hook;
#endif
