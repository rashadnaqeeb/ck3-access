// ck3access_launch.exe: starts the game with the mod's loader in it, for a developer's run (tools/win/run.ps1).
//   ck3access_launch.exe <ck3.exe> <loader dll> [the game's own arguments...]
// It creates the game's process suspended, has it load the loader with a thread of its own before the game's first
// instruction runs, and lets it go. The game's files are not touched.
//
// Why not the proxy version.dll alone (which needs no launcher, and is what a player's install is meant to be): on
// this project's Windows-on-ARM test machine the game came up with System32's VERSION.dll already loaded and never
// looked at the proxy beside ck3.exe (seen 2026-11-18). Whether an x64 PC behaves the same is not known.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: ck3access_launch <ck3.exe> <loader dll> [game arguments...]\n"); return 2; }
  const std::string exe = argv[1], dll = argv[2];
  std::string command = "\"" + exe + "\"";
  for (int i = 3; i < argc; i++) command += std::string(" ") + argv[i];
  std::string folder = exe.substr(0, exe.find_last_of("\\/"));
  STARTUPINFOA si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessA(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, folder.c_str(), &si, &pi)) {
    std::fprintf(stderr, "could not start %s: error %lu\n", exe.c_str(), GetLastError());
    return 1;
  }
  // kernel32 is at the same address in every process of one architecture, so LoadLibraryA's address here is its
  // address there.
  bool ok = false;
  DWORD loaded = 0;
  if (void* remote = VirtualAllocEx(pi.hProcess, nullptr, dll.size() + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) {
    if (WriteProcessMemory(pi.hProcess, remote, dll.c_str(), dll.size() + 1, nullptr)) {
      if (HANDLE thread = CreateRemoteThread(pi.hProcess, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(LoadLibraryA), remote, 0, nullptr)) {
        WaitForSingleObject(thread, 30000);
        GetExitCodeThread(thread, &loaded);   // the low half of the module's address: zero means it did not load
        ok = loaded != 0;
        CloseHandle(thread);
      }
    }
  }
  if (!ok) {
    std::fprintf(stderr, "the loader was not loaded into the game (%s); the game was not started\n", dll.c_str());
    TerminateProcess(pi.hProcess, 1);
    return 1;
  }
  ResumeThread(pi.hThread);
  std::printf("started pid %lu with %s\n", pi.dwProcessId, dll.c_str());
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return 0;
}
