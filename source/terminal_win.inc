// ***************************************************************************************
//  imterm : terminal_win.inc   The part of TERMINAL that is a Windows pseudo console (ConPTY), included by terminal.cpp.
//
//  Taken from vtmux's session_win.inc (GPL-3, same author), which is Windows 10 version 1809 or later:
//    - The program runs on a pseudo console.  The console is a terminal of its own in between: it turns what the program draws into
//      escape codes on a pipe, and keys go the other way on a second pipe.
//    - The built-in pseudo console DROPS the DCS and APC strings of the ImGui layer (and Sixel, ReGIS); Windows Terminal's newer one,
//      OpenConsole.exe, passes them on, both ways (tools/conpty_probe.cpp showed it).  So OpenConsole.exe is used when it can be
//      found, and the built-in one only when it cannot (then text works and the ImGui layer and pictures do not).
//    - The pipe does not end when the program does (the console is still there), so when the program has ended the console is closed,
//      which ends the pipe once the last of the screen has been read.
//    - The program and everything it starts are in a job, ended together.
//  The reader thread must never wait on a pipe: a helper thread reads it and queues what comes, and another writes what is typed
//  (a full pipe, a program that reads nothing, must not stop the screen, as on Unix where the pty is not blocking).
//  The program is not told the size of the terminal in pixels: a pseudo console only knows cells.
// ***************************************************************************************

#include <cstdio>
#include <condition_variable>
#include <cwchar>
#include <cwctype>
#include <deque>

namespace
{

std::wstring widen(const std::string &Text)
{
  if (Text.empty()) return std::wstring();
  const int n = MultiByteToWideChar(CP_UTF8, 0, Text.data(), (int)Text.size(), nullptr, 0);
  std::wstring wide((size_t)std::max(n, 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, Text.data(), (int)Text.size(), &wide[0], n);
  return wide;
}

std::string narrow(const std::wstring &Wide)
{
  if (Wide.empty()) return std::string();
  const int n = WideCharToMultiByte(CP_UTF8, 0, Wide.data(), (int)Wide.size(), nullptr, 0, nullptr, nullptr);
  std::string text((size_t)std::max(n, 0), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, Wide.data(), (int)Wide.size(), &text[0], n, nullptr, nullptr);
  return text;
}

// What went wrong, in Windows' words, after a call that failed.
std::string windows_error(const char *What, DWORD Code = GetLastError())
{
  wchar_t *text = nullptr;
  FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, Code, 0,
                 (LPWSTR)&text, 0, nullptr);
  std::string message = text ? narrow(text) : "error " + std::to_string(Code);
  if (text) LocalFree(text);
  while (!message.empty() && (message.back() == '\n' || message.back() == '\r' || message.back() == ' ' || message.back() == '.')) message.pop_back();
  return std::string(What) + ": " + message;
}

// Add one argument to a command line, quoted so that the C runtime and CommandLineToArgvW read it back as it was.
void append_argument(std::wstring &Line, const std::wstring &Arg)
{
  if (!Line.empty()) Line += L' ';
  if (!Arg.empty() && Arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
  {
    Line += Arg;
    return;
  }
  Line += L'"';
  for (size_t i = 0;; i++)
  {
    size_t backslashes = 0;
    while (i < Arg.size() && Arg[i] == L'\\')
    {
      i++;
      backslashes++;
    }
    if (i == Arg.size())
    {
      Line.append(backslashes * 2, L'\\');          // they come before the closing quote
      break;
    }
    if (Arg[i] == L'"')
    {
      Line.append(backslashes * 2 + 1, L'\\');
      Line += L'"';
    }
    else
    {
      Line.append(backslashes, L'\\');
      Line += Arg[i];
    }
  }
  Line += L'"';
}

// The program's environment: ours, with TERM, COLORTERM, IMTERM and IMTERM_IMGUI set and LINES and COLUMNS left out, as on Unix.
std::vector<wchar_t> environment_block()
{
  std::vector<std::wstring> vars;
  if (wchar_t *env = GetEnvironmentStringsW())
  {
    for (const wchar_t *p = env; *p; p += std::wcslen(p) + 1)
    {
      const std::wstring v = p;
      const size_t eq = v.find(L'=', 1);                   // (the names of the hidden "=C:" variables start with '=')
      std::wstring name = v.substr(0, eq);
      for (wchar_t &c : name) c = (wchar_t)std::towupper(c);
      if (name == L"TERM" || name == L"COLORTERM" || name == L"IMTERM" || name == L"IMTERM_IMGUI" || name == L"LINES" || name == L"COLUMNS") continue;
      vars.push_back(v);
    }
    FreeEnvironmentStringsW(env);
  }
  vars.push_back(L"TERM=xterm-256color");
  vars.push_back(L"COLORTERM=truecolor");
  vars.push_back(L"IMTERM=1");
  vars.push_back(L"IMTERM_IMGUI=1");
  std::sort(vars.begin(), vars.end(), [](const std::wstring &a, const std::wstring &b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
  std::vector<wchar_t> block;
  for (const std::wstring &v : vars)
  {
    block.insert(block.end(), v.begin(), v.end());
    block.push_back(L'\0');
  }
  block.push_back(L'\0');
  return block;
}

// The full path of a program on the PATH, or empty.
std::wstring find_program(const wchar_t *Name)
{
  wchar_t buffer[MAX_PATH];
  const DWORD n = SearchPathW(nullptr, Name, nullptr, MAX_PATH, buffer, nullptr);
  return n > 0 && n < MAX_PATH ? std::wstring(buffer, n) : std::wstring();
}

COORD console_size(int Rows, int Cols)
{
  COORD c;
  c.X = (SHORT)std::min(std::max(Cols, 1), 32767);
  c.Y = (SHORT)std::min(std::max(Rows, 1), 32767);
  return c;
}

// The program a console runs: %SHELL% if it names a program that can be found (set SHELL=bash, say), else PowerShell (pwsh, else
// Windows PowerShell), else %ComSpec% (cmd.exe).
std::string default_shell()
{
  wchar_t shell[MAX_PATH];
  const DWORD n_shell = GetEnvironmentVariableW(L"SHELL", shell, MAX_PATH);
  if (n_shell > 0 && n_shell < MAX_PATH)
  {
    if (GetFileAttributesW(shell) != INVALID_FILE_ATTRIBUTES && !(GetFileAttributesW(shell) & FILE_ATTRIBUTE_DIRECTORY))
    {
      return narrow(shell);
    }
    wchar_t buffer[MAX_PATH];
    const DWORD n = SearchPathW(nullptr, shell, L".exe", MAX_PATH, buffer, nullptr);
    if (n > 0 && n < MAX_PATH) return narrow(std::wstring(buffer, n));
  }
  for (const wchar_t *name : {L"pwsh.exe", L"powershell.exe"})
  {
    const std::wstring path = find_program(name);
    if (!path.empty()) return narrow(path);
  }
  wchar_t buffer[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"ComSpec", buffer, MAX_PATH);
  if (n > 0 && n < MAX_PATH) return narrow(std::wstring(buffer, n));
  return "cmd.exe";
}

// ---- Windows Terminal's pseudo console (OpenConsole.exe)
//
// Started the way Windows Terminal's own conpty.dll starts it (github.com/microsoft/terminal, src/winconpty, MIT licence), and vtmux:
// headless, given a console server handle and a pipe for signals, and the pipes for the screen and the keys as its standard handles.
// What it returns is the same three handles the system's HPCON points to, so CreateProcess takes it as a pseudo console.

struct OwnConsole                                // the layout of what an HPCON points to
{
  HANDLE signal = nullptr;                       // our end of the signal pipe (resize; closing it ends the console)
  HANDLE reference = nullptr;                    // a reference to the console server, which CreateProcess attaches the program to
  HANDLE process = nullptr;                      // OpenConsole itself
};

typedef LONG(NTAPI *NtOpenFileFn)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, ULONG, ULONG);

HANDLE open_console_driver(const wchar_t *Name, ACCESS_MASK Access, HANDLE Parent, bool Inherit, ULONG Options)
{
  static const NtOpenFileFn nt_open_file = (NtOpenFileFn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtOpenFile");
  if (!nt_open_file) return nullptr;
  UNICODE_STRING path;
  path.Buffer = const_cast<PWSTR>(Name);
  path.Length = (USHORT)(std::wcslen(Name) * sizeof(wchar_t));
  path.MaximumLength = (USHORT)(path.Length + sizeof(wchar_t));
  OBJECT_ATTRIBUTES attributes;
  InitializeObjectAttributes(&attributes, &path, OBJ_CASE_INSENSITIVE | (Inherit ? OBJ_INHERIT : 0), Parent, nullptr);
  IO_STATUS_BLOCK status{};
  HANDLE handle = nullptr;
  if (nt_open_file(&handle, Access, &attributes, &status, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, Options) < 0) return nullptr;
  return handle;
}

bool is_file(const std::wstring &Path)
{
  const DWORD a = GetFileAttributesW(Path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring dir_of(const std::wstring &Path)
{
  const size_t s = Path.find_last_of(L"\\/");
  return s == std::wstring::npos ? std::wstring() : Path.substr(0, s + 1);
}

// The newest <Folder>\<version>\OpenConsole.exe, or empty (the version folders are named so that a later one sorts after).
std::wstring newest_open_console_in(const std::wstring &Folder)
{
  WIN32_FIND_DATAW found;
  HANDLE search = FindFirstFileW((Folder + L"*").c_str(), &found);
  std::wstring best;
  if (search != INVALID_HANDLE_VALUE)
  {
    do
    {
      if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.cFileName[0] != L'.')
      {
        const std::wstring candidate = Folder + found.cFileName + L"\\OpenConsole.exe";
        if (is_file(candidate) && candidate > best) best = candidate;
      }
    } while (FindNextFileW(search, &found));
    FindClose(search);
  }
  return best;
}

// OpenConsole.exe to use, or empty for the system's pseudo console.  In this order: %IMTERM_OPENCONSOLE% (a path; "system" or "0" for
// the system's), one next to imterm.exe, a copy kept in %LOCALAPPDATA%\imterm\openconsole\<version>\, the one vtmux has copied to
// %LOCALAPPDATA%\vtmux\openconsole\<version>\, and (a copy of) the one beside the Windows Terminal that imterm runs in.  Found once.
std::wstring find_open_console()
{
  static const std::wstring found = []
  {
    wchar_t buffer[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"IMTERM_OPENCONSOLE", buffer, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
    {
      const std::wstring v(buffer, n);
      if (v == L"system" || v == L"0") return std::wstring();
      return is_file(v) ? v : std::wstring();
    }
    if (GetModuleFileNameW(nullptr, buffer, MAX_PATH))
    {
      const std::wstring mine = dir_of(buffer) + L"OpenConsole.exe";
      if (is_file(mine)) return mine;
    }
    wchar_t local[MAX_PATH];
    const DWORD m = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    const std::wstring app_data = (m > 0 && m < MAX_PATH) ? std::wstring(local, m) : std::wstring();
    if (!app_data.empty())
    {
      std::wstring copy = newest_open_console_in(app_data + L"\\imterm\\openconsole\\");
      if (!copy.empty()) return copy;
      copy = newest_open_console_in(app_data + L"\\vtmux\\openconsole\\");
      if (!copy.empty()) return copy;
    }

    // up the chain of parents, looking for Windows Terminal
    if (app_data.empty()) return std::wstring();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return std::wstring();
    std::vector<std::pair<DWORD, DWORD>> parents;           // (process, parent)
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snapshot, &e); ok; ok = Process32NextW(snapshot, &e)) parents.push_back({e.th32ProcessID, e.th32ParentProcessID});
    CloseHandle(snapshot);
    DWORD pid = GetCurrentProcessId();
    for (int depth = 0; depth < 16; depth++)
    {
      DWORD parent = 0;
      for (const auto &p : parents)
      {
        if (p.first == pid)
        {
          parent = p.second;
          break;
        }
      }
      if (!parent || parent == pid) break;
      pid = parent;
      HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
      if (!h) continue;
      DWORD size = MAX_PATH;
      const BOOL got = QueryFullProcessImageNameW(h, 0, buffer, &size);
      CloseHandle(h);
      if (!got) continue;
      const std::wstring image(buffer, size);
      const std::wstring name = image.substr(dir_of(image).size());
      if (_wcsicmp(name.c_str(), L"WindowsTerminal.exe") == 0)
      {
        // A program outside the Windows Terminal package may read OpenConsole.exe but not start it where it is (WindowsApps): it is
        // copied once to %LOCALAPPDATA%\imterm\openconsole\<Windows Terminal's folder>\, so a new version gets its own.
        const std::wstring theirs = dir_of(image) + L"OpenConsole.exe";
        if (!is_file(theirs)) return std::wstring();
        std::wstring folder = dir_of(image);
        folder.pop_back();
        const std::wstring version = folder.substr(dir_of(folder).size());
        std::wstring dir = app_data + L"\\imterm";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\openconsole";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\" + version;
        CreateDirectoryW(dir.c_str(), nullptr);
        const std::wstring copy = dir + L"\\OpenConsole.exe";
        if (is_file(copy)) return copy;
        const std::wstring part = copy + L"." + std::to_wstring(GetCurrentProcessId()) + L".part";     // (another imterm may copy too)
        if (!CopyFileW(theirs.c_str(), part.c_str(), FALSE)) return std::wstring();
        if (!MoveFileExW(part.c_str(), copy.c_str(), 0)) DeleteFileW(part.c_str());
        return is_file(copy) ? copy : std::wstring();
      }
    }
    return std::wstring();
  }();
  return found;
}

void close_own_console(OwnConsole *Console)
{
  if (!Console) return;
  if (Console->reference) CloseHandle(Console->reference);
  if (Console->signal) CloseHandle(Console->signal);          // OpenConsole ends when its signal pipe does
  if (Console->process)
  {
    if (WaitForSingleObject(Console->process, 2000) != WAIT_OBJECT_0) TerminateProcess(Console->process, 1);
    CloseHandle(Console->process);
  }
  delete Console;
}

// Start OpenConsole headless on the two pipe ends.  Null if it cannot be started (the caller then uses the system's pseudo console).
OwnConsole *create_own_console(const std::wstring &Exe, COORD Size, HANDLE In, HANDLE Out)
{
  HANDLE server = open_console_driver(L"\\Device\\ConDrv\\Server", GENERIC_ALL, nullptr, true, 0);
  if (!server) return nullptr;
  SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
  HANDLE signal_theirs = nullptr;
  HANDLE signal_ours = nullptr;
  if (!CreatePipe(&signal_theirs, &signal_ours, &inherit, 0))
  {
    CloseHandle(server);
    return nullptr;
  }
  SetHandleInformation(signal_ours, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(In, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
  SetHandleInformation(Out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

  wchar_t arguments[160];
  swprintf(arguments, 160, L" --headless --width %hu --height %hu --signal 0x%x --server 0x%x", (unsigned short)Size.X, (unsigned short)Size.Y,
           (unsigned)(uintptr_t)signal_theirs, (unsigned)(uintptr_t)server);
  std::wstring line;
  append_argument(line, Exe);
  line += arguments;
  std::vector<wchar_t> command_line(line.begin(), line.end());
  command_line.push_back(L'\0');

  HANDLE handles[4] = {server, In, Out, signal_theirs};          // only these are inherited
  SIZE_T attribute_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_size);
  std::vector<unsigned char> attribute_buffer(attribute_size);
  LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_buffer.data());
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = In;
  startup.StartupInfo.hStdOutput = Out;
  startup.StartupInfo.hStdError = Out;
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
  SetHandleInformation(In, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(Out, HANDLE_FLAG_INHERIT, 0);
  CloseHandle(signal_theirs);
  if (!ok)
  {
    CloseHandle(signal_ours);
    CloseHandle(server);
    return nullptr;
  }
  CloseHandle(process.hThread);
  HANDLE reference = open_console_driver(L"\\Reference", GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, server, false, FILE_SYNCHRONOUS_IO_NONALERT);
  CloseHandle(server);
  OwnConsole *console = new OwnConsole;
  console->signal = signal_ours;
  console->reference = reference;
  console->process = process.hProcess;
  if (!reference)
  {
    close_own_console(console);
    return nullptr;
  }
  return console;
}

void resize_own_console(OwnConsole *Console, COORD Size)
{
  if (!Console || !Console->signal) return;
  const unsigned short message[3] = {8, (unsigned short)Size.X, (unsigned short)Size.Y};      // PTY_SIGNAL_RESIZE_WINDOW, width, height
  DWORD n = 0;
  WriteFile(Console->signal, message, sizeof message, &n, nullptr);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------------

struct TERMINAL::OS_DATA
{
  HANDLE IN_WRITE = nullptr;                    // our end of the pipe the console reads the keys from
  HANDLE OUT_READ = nullptr;                    // our end of the pipe the console writes the screen to
  HANDLE PROCESS = nullptr;                     // the shell (a process handle)
  HANDLE JOB = nullptr;                         // the shell and all it starts: ended together
  void *CONSOLE = nullptr;                      // the pseudo console (HPCON), or an OwnConsole when OWN
  bool OWN = false;                             // it is OpenConsole.exe, started here
  std::mutex CONSOLE_MUTEX;                     // guards CONSOLE

  // What the console wrote, read by a thread of its own and taken by the reader thread.
  std::thread PIPE_THREAD;
  std::mutex QUEUE_MUTEX;
  std::condition_variable QUEUE_ROOM;           // the pipe thread waits here while the queue is full
  std::string QUEUE;
  std::atomic<bool> EOF_SEEN {false};
  HANDLE DATA_EVENT = nullptr;                  // set when the queue has something, or the pipe has ended
  HANDLE STOP_EVENT = nullptr;                  // set when the reader thread is to stop
  std::atomic<bool> STOPPING {false};

  // What is typed, written by a thread of its own (a pipe that is full blocks a write, and the screen must not wait).
  std::thread WRITE_THREAD;
  std::mutex WRITE_MUTEX;
  std::condition_variable WRITE_WAKE;
  std::string TO_WRITE;

  bool ENDED_HANDLED = false;                   // the shell has ended and its console is being closed
  std::thread CLOSER;

  static constexpr size_t MAX_QUEUE = 16u << 20;      // what may wait to be read (the pipe thread waits beyond this)
  static constexpr size_t MAX_TO_WRITE = 4u << 20;    // what may wait to be written (more than this is dropped)

  // End every program of the console: the job, or (without one) the shell itself.
  void end_programs()
  {
    if (JOB) TerminateJobObject(JOB, 1);
    else if (PROCESS) TerminateProcess(PROCESS, 1);
  }

  // Close the pseudo console (once; from any thread).  It blocks until the console has gone, which needs the pipe thread to keep
  // reading, so it is never called from the reader thread's own way of reading.
  void close_console()
  {
    void *console = nullptr;
    {
      std::lock_guard<std::mutex> lock(CONSOLE_MUTEX);
      console = CONSOLE;
      CONSOLE = nullptr;
    }
    if (!console) return;
    if (OWN) close_own_console((OwnConsole *)console);
    else ClosePseudoConsole((HPCON)console);
  }

  void pipe_loop()
  {
    std::vector<char> buffer(65536);
    for (;;)
    {
      DWORD got = 0;
      if (!ReadFile(OUT_READ, buffer.data(), (DWORD)buffer.size(), &got, nullptr) || got == 0) break;     // the console closed
      std::unique_lock<std::mutex> lock(QUEUE_MUTEX);
      QUEUE_ROOM.wait(lock, [this] { return QUEUE.size() < MAX_QUEUE || STOPPING.load(); });
      if (STOPPING.load()) continue;                        // (nobody reads any more: read on, so that the console can close)
      QUEUE.append(buffer.data(), got);
      lock.unlock();
      SetEvent(DATA_EVENT);
    }
    EOF_SEEN = true;
    SetEvent(DATA_EVENT);
  }

  void write_loop()
  {
    std::string chunk;
    for (;;)
    {
      {
        std::unique_lock<std::mutex> lock(WRITE_MUTEX);
        WRITE_WAKE.wait(lock, [this] { return !TO_WRITE.empty() || STOPPING.load(); });
        if (STOPPING.load()) return;
        chunk.swap(TO_WRITE);
      }
      size_t at = 0;
      while (at < chunk.size())
      {
        DWORD wrote = 0;
        if (!WriteFile(IN_WRITE, chunk.data() + at, (DWORD)std::min<size_t>(chunk.size() - at, 1u << 16), &wrote, nullptr) || wrote == 0)
        {
          if (STOPPING.load()) return;
          break;                                            // the console has gone: what is left is dropped
        }
        at += wrote;
      }
      chunk.clear();
    }
  }
};

bool TERMINAL::os_has_terminal() const
{
  return OS != nullptr && OS->IN_WRITE != nullptr;
}

void TERMINAL::os_set_size(int Cols, int Rows, int, int)
{
  if (OS == nullptr) return;
  std::lock_guard<std::mutex> lock(OS->CONSOLE_MUTEX);
  if (!OS->CONSOLE) return;
  if (OS->OWN) resize_own_console((OwnConsole *)OS->CONSOLE, console_size(Rows, Cols));
  else ResizePseudoConsole((HPCON)OS->CONSOLE, console_size(Rows, Cols));
}

void TERMINAL::os_start(int Cols, int Rows, int, int)
{
  OS = new OS_DATA;
  auto failed = [&](const std::string &Why)
  {
    {
      std::lock_guard<std::mutex> lock(BUF_MUTEX);
      const std::string message = "imterm: " + Why + "\r\n";
      EMU.feed(message.data(), message.size());
    }
    std::cerr << "imterm: " << Why << std::endl;
    SHELL_EXITED = true;
  };

  HANDLE in_read = nullptr;
  HANDLE in_write = nullptr;
  HANDLE out_read = nullptr;
  HANDLE out_write = nullptr;
  if (!CreatePipe(&in_read, &in_write, nullptr, 65536))
  {
    failed(windows_error("CreatePipe"));
    return;
  }
  if (!CreatePipe(&out_read, &out_write, nullptr, 65536))
  {
    const std::string why = windows_error("CreatePipe");
    CloseHandle(in_read);
    CloseHandle(in_write);
    failed(why);
    return;
  }

  void *console = nullptr;
  const std::wstring open_console = find_open_console();
  if (!open_console.empty())                                   // Windows Terminal's, which passes the ImGui layer's strings on
  {
    console = create_own_console(open_console, console_size(Rows, Cols), in_read, out_write);
    OS->OWN = console != nullptr;
  }
  {
    // (said once, in imterm.log: which pseudo console the consoles run on)
    static bool said = false;
    if (said == false)
    {
      said = true;
      if (console != nullptr) std::fprintf(stderr, "imterm: consoles run on OpenConsole: %s\n", narrow(open_console).c_str());
      else if (open_console.empty()) std::fprintf(stderr, "imterm: no OpenConsole.exe found: the built-in pseudo console is used (no ImGui layer or pictures)\n");
      else std::fprintf(stderr, "imterm: OpenConsole did not start (%s): the built-in pseudo console is used\n", narrow(open_console).c_str());
      std::fflush(stderr);
    }
  }
  if (!console)                                                // the system's
  {
    HPCON system_console = nullptr;
    const HRESULT hr = CreatePseudoConsole(console_size(Rows, Cols), in_read, out_write, 0, &system_console);
    if (FAILED(hr))
    {
      const std::string why = windows_error("CreatePseudoConsole (Windows 10 1809 or later is needed)", (DWORD)hr);
      CloseHandle(in_read);
      CloseHandle(out_write);
      CloseHandle(in_write);
      CloseHandle(out_read);
      failed(why);
      return;
    }
    console = system_console;
  }
  CloseHandle(in_read);                                        // the console has its own copies of its ends
  CloseHandle(out_write);
  OS->CONSOLE = console;
  OS->IN_WRITE = in_write;
  OS->OUT_READ = out_read;
  OS->DATA_EVENT = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  OS->STOP_EVENT = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  OS->PIPE_THREAD = std::thread([this] { OS->pipe_loop(); });  // read from the start: the console must never wait to write
  OS->WRITE_THREAD = std::thread([this] { OS->write_loop(); });

  // the shell, on the console
  std::wstring line;
  if (COMMAND.empty())
  {
    append_argument(line, widen(default_shell()));
  }
  else
  {
    for (const std::string &argument : COMMAND)       // a program given on the command line runs instead of the shell
    {
      append_argument(line, widen(argument));
    }
  }
  std::vector<wchar_t> command_line(line.begin(), line.end());
  command_line.push_back(L'\0');
  std::vector<wchar_t> environment = environment_block();

  SIZE_T attribute_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_size);
  std::vector<unsigned char> attribute_buffer(attribute_size);
  LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_buffer.data());
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;          // no standard handles of ours: the program's are the console's
  PROCESS_INFORMATION process{};
  BOOL ok = InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_size);
  if (ok)
  {
    ok = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console, sizeof(HPCON), nullptr, nullptr);
    startup.lpAttributeList = attributes;
    if (ok)
    {
      ok = CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, FALSE,
                          EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, environment.data(), nullptr,
                          &startup.StartupInfo, &process);
    }
    DeleteProcThreadAttributeList(attributes);
  }
  if (!ok)
  {
    failed(windows_error(COMMAND.empty() ? "could not run the shell" : ("could not run " + COMMAND.front()).c_str()));
    return;                                                    // (os_release closes what is open)
  }

  // The shell and everything it starts go in a job, the Windows counterpart of the terminal's process group: hanging up ends them
  //  all, and so does imterm ending in any way (the job goes with its last handle).
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job)
  {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) || !AssignProcessToJobObject(job, process.hProcess))
    {
      CloseHandle(job);
      job = nullptr;
    }
  }
  OS->JOB = job;                                               // (without a job, hanging up still ends the shell itself)
  ResumeThread(process.hThread);
  CloseHandle(process.hThread);
  OS->PROCESS = process.hProcess;
  PID = (pid_t)process.dwProcessId;
}

void TERMINAL::os_hang_up()
{
  if (OS == nullptr) return;
  OS->STOPPING = true;
  if (OS->STOP_EVENT) SetEvent(OS->STOP_EVENT);                // wake the reader thread
  OS->QUEUE_ROOM.notify_all();
  OS->WRITE_WAKE.notify_all();
  OS->end_programs();                                          // ended first, all of them, and then the console is closed (a program
                                                               //  that is still starting when its console goes fails, with an error box)
  if (OS->PROCESS) WaitForSingleObject(OS->PROCESS, 1000);
}

void TERMINAL::os_release()
{
  if (OS == nullptr) return;
  OS->STOPPING = true;
  OS->QUEUE_ROOM.notify_all();
  OS->WRITE_WAKE.notify_all();

  // The console is closed on a thread of its own (it waits for the console to go, which needs the pipe thread to go on reading).
  std::thread closer([this] { OS->close_console(); });
  closer.join();
  if (OS->CLOSER.joinable()) OS->CLOSER.join();

  if (OS->PIPE_THREAD.joinable())
  {
    for (int i = 0; i < 200 && !OS->EOF_SEEN.load(); i++) Sleep(10);
    while (!OS->EOF_SEEN.load())                               // the console has gone but the pipe has not ended: stop the read
    {
      CancelSynchronousIo((HANDLE)OS->PIPE_THREAD.native_handle());
      Sleep(10);
    }
    OS->PIPE_THREAD.join();
  }
  if (OS->WRITE_THREAD.joinable())
  {
    for (int i = 0; i < 100; i++)
    {
      CancelSynchronousIo((HANDLE)OS->WRITE_THREAD.native_handle());
      OS->WRITE_WAKE.notify_all();
      Sleep(5);
    }
    OS->WRITE_THREAD.join();
  }

  if (OS->PROCESS) CloseHandle(OS->PROCESS);
  if (OS->JOB) CloseHandle(OS->JOB);
  if (OS->IN_WRITE) CloseHandle(OS->IN_WRITE);
  if (OS->OUT_READ) CloseHandle(OS->OUT_READ);
  if (OS->DATA_EVENT) CloseHandle(OS->DATA_EVENT);
  if (OS->STOP_EVENT) CloseHandle(OS->STOP_EVENT);
  delete OS;
  OS = nullptr;
  PID = -1;
}

void TERMINAL::write_all(const char *Data, size_t Size)
{
  if (OS == nullptr || OS->IN_WRITE == nullptr || Size == 0) return;
  {
    std::lock_guard<std::mutex> lock(OS->WRITE_MUTEX);
    if (OS->TO_WRITE.size() + Size > OS_DATA::MAX_TO_WRITE) return;      // a program that reads nothing: the rest is dropped
    OS->TO_WRITE.append(Data, Size);
  }
  OS->WRITE_WAKE.notify_one();
}

bool TERMINAL::send_event(const std::string &Data)
{
  if (OS == nullptr || OS->IN_WRITE == nullptr) return false;
  {
    std::lock_guard<std::mutex> lock(OS->WRITE_MUTEX);
    if (OS->TO_WRITE.size() + Data.size() > (64u << 10)) return false;   // (as on Unix, an event that does not fit is lost)
    OS->TO_WRITE.append(Data);
  }
  OS->WRITE_WAKE.notify_one();
  return true;
}

TERMINAL::OS_WAIT TERMINAL::os_wait(int Timeout_Ms)
{
  if (OS == nullptr) return OS_WAIT::FAILED;
  {
    std::lock_guard<std::mutex> lock(OS->QUEUE_MUTEX);
    if (!OS->QUEUE.empty() || OS->EOF_SEEN.load()) return OS_WAIT::READABLE;
  }
  HANDLE events[2] = {OS->STOP_EVENT, OS->DATA_EVENT};
  const DWORD result = WaitForMultipleObjects(2, events, FALSE, (DWORD)Timeout_Ms);
  if (result == WAIT_OBJECT_0) return OS_WAIT::STOP;
  if (result == WAIT_OBJECT_0 + 1) return OS_WAIT::READABLE;
  if (result == WAIT_TIMEOUT) return OS_WAIT::NOTHING;
  return OS_WAIT::FAILED;
}

TERMINAL::OS_READ TERMINAL::os_read(char *Buffer, size_t Size, size_t &Got)
{
  Got = 0;
  if (OS == nullptr) return OS_READ::END;
  std::unique_lock<std::mutex> lock(OS->QUEUE_MUTEX);
  if (OS->QUEUE.empty())
  {
    return OS->EOF_SEEN.load() ? OS_READ::END : OS_READ::AGAIN;
  }
  Got = std::min(Size, OS->QUEUE.size());
  std::memcpy(Buffer, OS->QUEUE.data(), Got);
  OS->QUEUE.erase(0, Got);
  lock.unlock();
  OS->QUEUE_ROOM.notify_all();
  return OS_READ::DATA;
}

bool TERMINAL::os_shell_ended()
{
  if (OS == nullptr || OS->PROCESS == nullptr) return false;
  if (WaitForSingleObject(OS->PROCESS, 0) != WAIT_OBJECT_0) return false;
  if (!OS->ENDED_HANDLED)
  {
    // What it left running goes with it, and the console is closed: the rest of the screen is sent, then the pipe ends.
    OS->ENDED_HANDLED = true;
    OS->end_programs();
    OS->CLOSER = std::thread([this] { OS->close_console(); });
  }
  for (int i = 0; i < 100 && !OS->EOF_SEEN.load(); i++) Sleep(20);   // let the last of the screen reach the queue
  return true;
}

void TERMINAL::os_collect()
{
  DWORD code = 0;
  if (OS != nullptr && OS->PROCESS != nullptr && GetExitCodeProcess(OS->PROCESS, &code) && code != STILL_ACTIVE)
  {
    EXIT_CODE = (int)code;
  }
  PID = -1;                                   // (nothing to collect: Windows has no zombies)
}
