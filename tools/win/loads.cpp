// loads.exe: starts a program under Windows' debug API and prints every library it maps, IN ORDER, with the full
// path, for N seconds; then ends it (a program being debugged dies with its debugger).
//   loads.exe <seconds> <program> [its arguments...]
// The question it answers: which copy of a library did the program take, and what had loaded it by then? It is how
// the stand-in version.dll's failure was explained on 2026-11-19: apphelp.dll and AcGenral.dll (Windows' own
// compatibility layer, applied to ck3.exe) came fifth and sixth and brought in System32's version.dll before the
// game's own imports were looked at. Run it on any machine where the stand-in beside ck3.exe is not picked up:
// tools/win/loads.ps1 builds it and runs it on the game.
#include <windows.h>
#include <cstdio>
#include <string>
int main(int argc, char** argv) {
  if (argc < 3) return 2;
  int seconds = atoi(argv[1]);
  std::string exe = argv[2], cmd = "\"" + exe + "\"";
  for (int i = 3; i < argc; i++) cmd += std::string(" ") + argv[i];
  std::string folder = exe.substr(0, exe.find_last_of("\\/"));
  STARTUPINFOA si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
  if (!CreateProcessA(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, DEBUG_ONLY_THIS_PROCESS, nullptr, folder.c_str(), &si, &pi)) { printf("CreateProcess failed %lu\n", GetLastError()); return 1; }
  DWORD start = GetTickCount(); int n = 0;
  for (;;) {
    DEBUG_EVENT ev;
    if (GetTickCount() - start > (DWORD)seconds * 1000) break;
    if (!WaitForDebugEvent(&ev, 500)) continue;
    DWORD cont = DBG_CONTINUE;
    if (ev.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
      char path[1024] = "?";
      if (ev.u.LoadDll.hFile) { GetFinalPathNameByHandleA(ev.u.LoadDll.hFile, path, sizeof path, 0); CloseHandle(ev.u.LoadDll.hFile); }
      printf("%4d %6lu ms LOAD   %p %s\n", ++n, GetTickCount() - start, ev.u.LoadDll.lpBaseOfDll, path);
    } else if (ev.dwDebugEventCode == UNLOAD_DLL_DEBUG_EVENT) {
      printf("     %6lu ms UNLOAD %p\n", GetTickCount() - start, ev.u.UnloadDll.lpBaseOfDll);
    } else if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
      DWORD code = ev.u.Exception.ExceptionRecord.ExceptionCode;
      if (code != EXCEPTION_BREAKPOINT && code != 0x4000001f) { cont = DBG_EXCEPTION_NOT_HANDLED; if (ev.u.Exception.dwFirstChance) printf("     %6lu ms EXCEPTION %#lx\n", GetTickCount() - start, code); }
    } else if (ev.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
      if (ev.u.CreateProcessInfo.hFile) CloseHandle(ev.u.CreateProcessInfo.hFile);
    } else if (ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) {
      printf("     %6lu ms EXIT code %#lx\n", GetTickCount() - start, ev.u.ExitProcess.dwExitCode); ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont); return 0;
    }
    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
  }
  TerminateProcess(pi.hProcess, 0);
  printf("killed after %d s\n", seconds);
  return 0;
}
