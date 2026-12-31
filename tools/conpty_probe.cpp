// conpty_probe: does a Windows pseudo console (ConPTY) pass the escape strings of imterm's ImGui layer, in both directions?  (Windows only.)
//
// The ImGui layer sends a DCS string with final "i" (ESC P <type> i <base64> ESC \) from an app to the console, and the console sends APC
// strings (ESC _ I ... ESC \) back.  A Windows imterm would run ssh.exe on a pseudo console, so this decides whether a Linux app can be
// drawn by it.  The probe starts a copy of itself on a pseudo console, has that child write the strings, and compares what comes out of
// the console with what went in, then writes APC strings into the console and has the child say what it received.
//
//     conpty_probe system                    the pseudo console built into Windows
//     conpty_probe open [OpenConsole.exe]    Windows Terminal's OpenConsole.exe (found under %LOCALAPPDATA%\vtmux\openconsole if no path)
//
// It prints a report, and writes the same to conpty_probe_report.txt in the current folder.  It changes nothing else.
// The way OpenConsole is started is vtmux's (src/session_win.inc, same author), which has it from Windows Terminal's src/winconpty (MIT).
//
// Build, from a Developer prompt for Visual Studio:   cl /nologo /std:c++17 /EHsc /utf-8 /Fe:conpty_probe.exe tools\conpty_probe.cpp

#ifndef _WIN32
#error conpty_probe is for Windows
#endif

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winternl.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cwchar>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace
{

const char ESC = '\x1b';

// What the child writes, one after another (each is checked as a whole in what comes out).
std::string make_pattern(size_t size, int salt)
{
  static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string text;
  text.reserve(size);
  for (size_t i = 0; i < size; i++)
  {
    text += alphabet[(i * 7 + (i / 64) * 3 + (size_t)salt) % 64];
  }
  return text;
}

struct TEST
{
  const char *TAG;      // written before it, so that it can be found in what comes out
  const char *NAME;
  std::string SENT;
};

std::vector<TEST> output_tests()
{
  std::vector<TEST> tests;
  tests.push_back({"T1", "small DCS string (ESC P 5 i ... ESC \\)", std::string(1, ESC) + "P5iAAAA" + ESC + "\\"});
  tests.push_back({"T2", "3000-character DCS string", std::string(1, ESC) + "P2i" + make_pattern(3000, 1) + ESC + "\\"});
  tests.push_back({"T3", "300000-character DCS string (a frame of an app)", std::string(1, ESC) + "P2i" + make_pattern(300000, 2) + ESC + "\\"});
  tests.push_back({"T4", "APC question (ESC _ I ? ESC \\)", std::string(1, ESC) + "_I?" + ESC + "\\"});
  return tests;
}

// What the parent writes into the console for the child to read.
std::string input_sent()
{
  std::string text;
  text += std::string(1, ESC) + "_I!;1;800;600;9;18" + ESC + "\\";     // the answer to the question: version, size, cell
  text += std::string(1, ESC) + "_Im;10;20" + ESC + "\\";              // the pointer moved
  text += std::string(1, ESC) + "_Id;0;10;20" + ESC + "\\";            // a button went down
  text += std::string(1, ESC) + "_Iw;0;-100" + ESC + "\\";             // the wheel
  text += "abc";                                                        // keys
  return text;
}

// Printable text for a report: escape as \e, other control characters and anything over 126 as \xNN.
std::string show(const std::string &text, size_t limit = 400)
{
  std::string out;
  for (size_t i = 0; i < text.size() && out.size() < limit; i++)
  {
    const unsigned char c = (unsigned char)text[i];
    char buffer[8];
    if (c == 0x1b)
    {
      out += "\\e";
    }
    else if (c == '\\')
    {
      out += "\\\\";
    }
    else if (c >= 32 && c < 127)
    {
      out += (char)c;
    }
    else
    {
      std::snprintf(buffer, sizeof buffer, "\\x%02X", c);
      out += buffer;
    }
  }
  if (out.size() >= limit)
  {
    out += " ...";
  }
  return out;
}

std::wstring widen(const std::string &text)
{
  if (text.empty()) return std::wstring();
  const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
  std::wstring wide((size_t)std::max(n, 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), &wide[0], n);
  return wide;
}

std::string narrow(const std::wstring &wide)
{
  if (wide.empty()) return std::string();
  const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
  std::string text((size_t)std::max(n, 0), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), &text[0], n, nullptr, nullptr);
  return text;
}

void write_all(HANDLE handle, const std::string &text)
{
  size_t at = 0;
  while (at < text.size())
  {
    DWORD wrote = 0;
    if (WriteFile(handle, text.data() + at, (DWORD)std::min<size_t>(text.size() - at, 1 << 16), &wrote, nullptr) == FALSE || wrote == 0)
    {
      return;
    }
    at += wrote;
  }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The child: writes the strings, says READY, and writes down what arrives on its input for a few seconds.

int child(const std::string &result_file)
{
  HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (GetConsoleMode(in, &mode))
  {
    mode &= ~(DWORD)(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT);
    mode |= ENABLE_VIRTUAL_TERMINAL_INPUT;
    SetConsoleMode(in, mode);
  }
  if (GetConsoleMode(out, &mode))
  {
    SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN);
  }

  std::string received;
  CRITICAL_SECTION lock;
  InitializeCriticalSection(&lock);
  std::thread reader([&]
  {
    char buffer[4096];
    for (;;)
    {
      DWORD got = 0;
      if (ReadFile(in, buffer, sizeof buffer, &got, nullptr) == FALSE || got == 0)
      {
        break;
      }
      EnterCriticalSection(&lock);
      received.append(buffer, got);
      LeaveCriticalSection(&lock);
    }
  });
  reader.detach();

  write_all(out, "[[A]]");
  for (const TEST &test : output_tests())
  {
    write_all(out, "[[" + std::string(test.TAG) + "]]");
    write_all(out, test.SENT);
  }
  write_all(out, "[[READY]]");

  Sleep(6000);                                    // the parent answers in this time

  EnterCriticalSection(&lock);
  const std::string got = received;
  LeaveCriticalSection(&lock);
  FILE *file = std::fopen(result_file.c_str(), "wb");
  if (file != nullptr)
  {
    std::fwrite(got.data(), 1, got.size(), file);
    std::fclose(file);
  }
  return 0;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// OpenConsole.exe, started as vtmux does (and Windows Terminal's conpty.dll before it).

struct OWN_CONSOLE
{
  HANDLE SIGNAL = nullptr;
  HANDLE REFERENCE = nullptr;
  HANDLE PROCESS = nullptr;
};

typedef LONG(NTAPI *NT_OPEN_FILE)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, ULONG, ULONG);

HANDLE open_console_driver(const wchar_t *name, ACCESS_MASK access, HANDLE parent, bool inherit, ULONG options)
{
  static const NT_OPEN_FILE nt_open_file = (NT_OPEN_FILE)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtOpenFile");
  if (nt_open_file == nullptr)
  {
    return nullptr;
  }
  UNICODE_STRING path;
  path.Buffer = const_cast<PWSTR>(name);
  path.Length = (USHORT)(std::wcslen(name) * sizeof(wchar_t));
  path.MaximumLength = (USHORT)(path.Length + sizeof(wchar_t));
  OBJECT_ATTRIBUTES attributes;
  InitializeObjectAttributes(&attributes, &path, OBJ_CASE_INSENSITIVE | (inherit ? OBJ_INHERIT : 0), parent, nullptr);
  IO_STATUS_BLOCK status{};
  HANDLE handle = nullptr;
  if (nt_open_file(&handle, access, &attributes, &status, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, options) < 0)
  {
    return nullptr;
  }
  return handle;
}

void close_own_console(OWN_CONSOLE *console)
{
  if (console == nullptr) return;
  if (console->REFERENCE != nullptr) CloseHandle(console->REFERENCE);
  if (console->SIGNAL != nullptr) CloseHandle(console->SIGNAL);
  if (console->PROCESS != nullptr)
  {
    if (WaitForSingleObject(console->PROCESS, 2000) != WAIT_OBJECT_0) TerminateProcess(console->PROCESS, 1);
    CloseHandle(console->PROCESS);
  }
  delete console;
}

OWN_CONSOLE *create_own_console(const std::wstring &exe, COORD size, HANDLE in, HANDLE out, std::string &why)
{
  HANDLE server = open_console_driver(L"\\Device\\ConDrv\\Server", GENERIC_ALL, nullptr, true, 0);
  if (server == nullptr)
  {
    why = "could not open the console driver";
    return nullptr;
  }
  SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
  HANDLE signal_theirs = nullptr;
  HANDLE signal_ours = nullptr;
  if (CreatePipe(&signal_theirs, &signal_ours, &inherit, 0) == FALSE)
  {
    CloseHandle(server);
    why = "CreatePipe failed";
    return nullptr;
  }
  SetHandleInformation(signal_ours, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(in, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
  SetHandleInformation(out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

  wchar_t arguments[160];
  std::swprintf(arguments, 160, L" --headless --width %hu --height %hu --signal 0x%x --server 0x%x", (unsigned short)size.X, (unsigned short)size.Y,
                (unsigned)(uintptr_t)signal_theirs, (unsigned)(uintptr_t)server);
  std::wstring line = L"\"" + exe + L"\"" + arguments;
  std::vector<wchar_t> command_line(line.begin(), line.end());
  command_line.push_back(L'\0');

  HANDLE handles[4] = {server, in, out, signal_theirs};
  SIZE_T attribute_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_size);
  std::vector<unsigned char> attribute_buffer(attribute_size);
  LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_buffer.data());
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = in;
  startup.StartupInfo.hStdOutput = out;
  startup.StartupInfo.hStdError = out;
  PROCESS_INFORMATION process{};
  BOOL ok = InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_size);
  if (ok)
  {
    ok = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof handles, nullptr, nullptr);
    startup.lpAttributeList = attributes;
    if (ok)
    {
      ok = CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS, nullptr, nullptr,
                          &startup.StartupInfo, &process);
    }
    DeleteProcThreadAttributeList(attributes);
  }
  SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
  CloseHandle(signal_theirs);
  if (ok == FALSE)
  {
    why = "CreateProcess of OpenConsole failed, error " + std::to_string(GetLastError());
    CloseHandle(signal_ours);
    CloseHandle(server);
    return nullptr;
  }
  CloseHandle(process.hThread);
  HANDLE reference = open_console_driver(L"\\Reference", GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, server, false, FILE_SYNCHRONOUS_IO_NONALERT);
  CloseHandle(server);
  OWN_CONSOLE *console = new OWN_CONSOLE;
  console->SIGNAL = signal_ours;
  console->REFERENCE = reference;
  console->PROCESS = process.hProcess;
  if (reference == nullptr)
  {
    why = "could not open a reference to OpenConsole's console";
    close_own_console(console);
    return nullptr;
  }
  return console;
}

// The newest OpenConsole.exe in %LOCALAPPDATA%\vtmux\openconsole\<version>\ (where vtmux keeps its copy), or empty.
std::wstring find_open_console()
{
  wchar_t base[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
  if (n == 0 || n >= MAX_PATH)
  {
    return std::wstring();
  }
  const std::wstring folder = std::wstring(base, n) + L"\\vtmux\\openconsole\\";
  WIN32_FIND_DATAW found;
  HANDLE search = FindFirstFileW((folder + L"*").c_str(), &found);
  std::wstring best;
  if (search != INVALID_HANDLE_VALUE)
  {
    do
    {
      if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.cFileName[0] != L'.')
      {
        const std::wstring candidate = folder + found.cFileName + L"\\OpenConsole.exe";
        if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES && candidate > best)
        {
          best = candidate;
        }
      }
    } while (FindNextFileW(search, &found));
    FindClose(search);
  }
  return best;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The parent.

std::string REPORT;

void say(const std::string &line)
{
  std::fputs((line + "\n").c_str(), stdout);
  std::fflush(stdout);
  REPORT += line + "\n";
}

std::string self_path()
{
  wchar_t path[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
  return narrow(std::wstring(path, n));
}

int parent(bool own, const std::wstring &open_console_path)
{
  const COORD size{120, 30};
  HANDLE in_read = nullptr;
  HANDLE in_write = nullptr;
  HANDLE out_read = nullptr;
  HANDLE out_write = nullptr;
  if (CreatePipe(&in_read, &in_write, nullptr, 65536) == FALSE || CreatePipe(&out_read, &out_write, nullptr, 65536) == FALSE)
  {
    say("CreatePipe failed");
    return 2;
  }

  HPCON console = nullptr;
  OWN_CONSOLE *own_console = nullptr;
  if (own)
  {
    std::string why;
    own_console = create_own_console(open_console_path, size, in_read, out_write, why);
    if (own_console == nullptr)
    {
      say("OpenConsole could not be started: " + why);
      return 2;
    }
    console = (HPCON)own_console;
  }
  else
  {
    const HRESULT result = CreatePseudoConsole(size, in_read, out_write, 0, &console);
    if (FAILED(result))
    {
      say("CreatePseudoConsole failed, HRESULT 0x" + std::to_string((unsigned)result) + " (Windows 10 1809 or later is needed)");
      return 2;
    }
  }
  CloseHandle(in_read);
  CloseHandle(out_write);

  // read from the start: the console must never wait to write
  std::string output;
  std::atomic<bool> reader_done{false};
  CRITICAL_SECTION lock;
  InitializeCriticalSection(&lock);
  std::thread reader([&]
  {
    std::vector<char> buffer(65536);
    for (;;)
    {
      DWORD got = 0;
      if (ReadFile(out_read, buffer.data(), (DWORD)buffer.size(), &got, nullptr) == FALSE || got == 0)
      {
        break;
      }
      EnterCriticalSection(&lock);
      output.append(buffer.data(), got);
      LeaveCriticalSection(&lock);
    }
    reader_done = true;
  });

  char temp[MAX_PATH];
  const DWORD temp_length = GetTempPathA(MAX_PATH, temp);
  const std::string result_file = std::string(temp, temp_length) + "conpty_probe_child.txt";
  DeleteFileA(result_file.c_str());

  // the child: this program again, on the pseudo console
  std::wstring line = L"\"" + widen(self_path()) + L"\" --child \"" + widen(result_file) + L"\"";
  std::vector<wchar_t> command_line(line.begin(), line.end());
  command_line.push_back(L'\0');
  SIZE_T attribute_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_size);
  std::vector<unsigned char> attribute_buffer(attribute_size);
  LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_buffer.data());
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  PROCESS_INFORMATION process{};
  BOOL ok = InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_size);
  if (ok)
  {
    ok = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console, sizeof(HPCON), nullptr, nullptr);
    startup.lpAttributeList = attributes;
    if (ok)
    {
      ok = CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &process);
    }
    DeleteProcThreadAttributeList(attributes);
  }
  if (ok == FALSE)
  {
    say("the child could not be started, error " + std::to_string(GetLastError()));
    return 2;
  }
  CloseHandle(process.hThread);

  // wait for READY, then answer
  bool ready = false;
  for (int i = 0; i < 200 && ready == false; i++)
  {
    Sleep(50);
    EnterCriticalSection(&lock);
    ready = output.find("[[READY]]") != std::string::npos;
    LeaveCriticalSection(&lock);
  }
  say(ready ? "the child wrote everything and said READY" : "the child never said READY (what it wrote may have been held back or lost)");
  const std::string sent = input_sent();
  write_all(in_write, sent);

  const DWORD waited = WaitForSingleObject(process.hProcess, 15000);
  if (waited != WAIT_OBJECT_0)
  {
    say("the child did not finish in 15 s");
    TerminateProcess(process.hProcess, 1);
  }
  CloseHandle(process.hProcess);

  // close the console (it waits for the reader, which is still reading) and let the pipe end
  std::thread closer([&]
  {
    if (own_console != nullptr) close_own_console(own_console);
    else ClosePseudoConsole(console);
  });
  closer.join();
  for (int i = 0; i < 100 && reader_done.load() == false; i++)
  {
    Sleep(30);
  }
  while (reader_done.load() == false)               // the console has gone but the pipe has not ended: stop the read
  {
    CancelSynchronousIo((HANDLE)reader.native_handle());
    Sleep(10);
  }
  reader.join();

  EnterCriticalSection(&lock);
  const std::string got = output;
  LeaveCriticalSection(&lock);

  // ---- the report
  say("");
  say(std::string("pseudo console: ") + (own ? "OpenConsole.exe  " + narrow(open_console_path) : "the one built into Windows"));
  say("bytes read from the console: " + std::to_string(got.size()));
  say("");
  say("OUT (child to parent: what an app sends to imterm)");
  int passed = 0;
  int total = 0;
  for (const TEST &test : output_tests())
  {
    total++;
    const size_t at = got.find(test.SENT);
    if (at != std::string::npos)
    {
      passed++;
      say(std::string("  PASS  ") + test.NAME + ": came out whole");
      continue;
    }
    say(std::string("  FAIL  ") + test.NAME + ": not found as sent");
    // show what is around its marker, to see what became of it
    const std::string marker = "[[" + std::string(test.TAG) + "]]";
    const size_t mark = got.find(marker);
    if (mark == std::string::npos)
    {
      say("        (its marker " + marker + " is not in the output either)");
    }
    else
    {
      const size_t from = mark + marker.size();
      say("        sent  begins: " + show(test.SENT.substr(0, 40)) + "   length " + std::to_string(test.SENT.size()));
      say("        found begins: " + show(got.substr(from, 80)));
      const size_t next = got.find("[[", from);
      say("        (up to the next marker there are " + std::to_string(next == std::string::npos ? got.size() - from : next - from) + " bytes)");
    }
  }

  say("");
  say("IN (parent to child: what imterm sends to an app)");
  std::string child_got;
  {
    FILE *file = std::fopen(result_file.c_str(), "rb");
    if (file != nullptr)
    {
      char buffer[4096];
      size_t n;
      while ((n = std::fread(buffer, 1, sizeof buffer, file)) > 0)
      {
        child_got.append(buffer, n);
      }
      std::fclose(file);
    }
    else
    {
      say("  (the child left no result file: it did not finish)");
    }
  }
  total++;
  if (child_got == sent)
  {
    passed++;
    say("  PASS  the APC strings and keys arrived exactly as written");
  }
  else
  {
    say("  FAIL  what the child received is not what was written");
    say("        written : " + show(sent));
    say("        received: " + show(child_got));
  }

  say("");
  say(std::to_string(passed) + " of " + std::to_string(total) + " checks passed");

  FILE *report = std::fopen("conpty_probe_report.txt", "wb");
  if (report != nullptr)
  {
    std::fwrite(REPORT.data(), 1, REPORT.size(), report);
    std::fclose(report);
    std::fputs("(the report is also in conpty_probe_report.txt)\n", stdout);
  }
  return passed == total ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv)
{
  if (argc >= 3 && std::strcmp(argv[1], "--child") == 0)
  {
    return child(argv[2]);
  }
  if (argc >= 2 && std::strcmp(argv[1], "system") == 0)
  {
    return parent(false, std::wstring());
  }
  if (argc >= 2 && std::strcmp(argv[1], "open") == 0)
  {
    std::wstring path = argc >= 3 ? widen(argv[2]) : find_open_console();
    if (path.empty())
    {
      std::fputs("no OpenConsole.exe found: give its path (conpty_probe open C:\\path\\OpenConsole.exe)\n", stderr);
      return 2;
    }
    return parent(true, path);
  }
  std::fputs("usage: conpty_probe system | conpty_probe open [path to OpenConsole.exe]\n", stderr);
  return 2;
}
