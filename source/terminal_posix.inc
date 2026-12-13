// ***************************************************************************************
//  imterm : terminal_posix.inc   The part of TERMINAL that is a Unix pseudo-terminal (included by terminal.cpp).
//  (What was in terminal.cpp before it was split: forkpty, poll, waitpid.)
// ***************************************************************************************

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

// ---------------------------------------------------------------------------------------
// Helpers

static void set_cloexec(int Fd)
{
  const int flags = fcntl(Fd, F_GETFD);
  if (flags >= 0)
  {
    fcntl(Fd, F_SETFD, flags | FD_CLOEXEC);
  }
}

// In the child: close every descriptor above 2.  Whatever the launcher left open is nothing the shell should hold on to.
static void close_inherited_descriptors()
{
#ifdef SYS_close_range
  if (syscall(SYS_close_range, 3u, ~0u, 0u) == 0)
  {
    return;
  }
#endif
  long limit = sysconf(_SC_OPEN_MAX);
  if (limit < 0 || limit > 65536)
  {
    limit = 65536;
  }
  for (int fd = 3; fd < limit; fd++)
  {
    ::close(fd);
  }
}

// ---------------------------------------------------------------------------------------

bool TERMINAL::os_has_terminal() const
{
  return MASTER_FD >= 0;
}

void TERMINAL::os_set_size(int Cols, int Rows, int Cell_W, int Cell_H)
{
  struct winsize ws;
  std::memset(&ws, 0, sizeof(ws));
  ws.ws_row = (unsigned short)Rows;
  ws.ws_col = (unsigned short)Cols;
  ws.ws_xpixel = (unsigned short)std::min(65535, Cols * Cell_W);
  ws.ws_ypixel = (unsigned short)std::min(65535, Rows * Cell_H);
  ioctl(MASTER_FD, TIOCSWINSZ, &ws);      // The shell gets SIGWINCH.
}

void TERMINAL::os_start(int Cols, int Rows, int Cell_W, int Cell_H)
{
  struct winsize ws;
  std::memset(&ws, 0, sizeof(ws));
  ws.ws_row = (unsigned short)Rows;
  ws.ws_col = (unsigned short)Cols;
  ws.ws_xpixel = (unsigned short)std::min(65535, Cols * Cell_W);
  ws.ws_ypixel = (unsigned short)std::min(65535, Rows * Cell_H);

  if (pipe(WAKE_FD) != 0)
  {
    std::cerr << "imterm: pipe failed: " << std::strerror(errno) << std::endl;
    SHELL_EXITED = true;
    return;
  }
  set_cloexec(WAKE_FD[0]);
  set_cloexec(WAKE_FD[1]);

  // The shell's environment is made here, before the fork: between fork() and exec() a child of a program with several threads must
  //  not call things that take locks, setenv() among them.
  std::vector<std::string> environment;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; entry++)
  {
    const std::string_view line = *entry;
    const std::string_view name = line.substr(0, line.find('='));
    if (name != "TERM" && name != "COLORTERM" && name != "IMTERM" && name != "IMTERM_IMGUI" && name != "LINES" && name != "COLUMNS")
    {
      environment.emplace_back(line);
    }
  }
  environment.emplace_back("TERM=xterm-256color");
  environment.emplace_back("COLORTERM=truecolor");
  environment.emplace_back("IMTERM=1");
  environment.emplace_back("IMTERM_IMGUI=1");       // (an ImGui app may draw in this console: see imterm_remote)
  std::vector<char*> envp;
  for (std::string &line : environment)
  {
    envp.push_back(line.data());
  }
  envp.push_back(nullptr);

  const char *shell = std::getenv("SHELL");
  if (shell == nullptr || *shell == '\0')
  {
    shell = "/bin/bash";
  }
  std::string shell_path = shell;
  std::string shell_name = shell_path;
  std::vector<std::string> arguments = COMMAND;            // (a program given on the command line runs instead of the shell)
  if (arguments.empty())
  {
    arguments.push_back(shell_name);
  }
  else
  {
    shell_path = arguments.front();
  }
  std::vector<char*> argv;
  for (std::string &argument : arguments)
  {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);

  const pid_t forked = forkpty(&MASTER_FD, nullptr, nullptr, &ws);
  PID = forked;

  if (forked < 0)
  {
    std::cerr << "imterm: forkpty failed: " << std::strerror(errno) << std::endl;
    SHELL_EXITED = true;
    return;
  }

  if (forked == 0)
  {
    // The shell.
    close_inherited_descriptors();
    // Signals back to normal: a program started in the background has Ctrl+C and Ctrl+\ ignored, which the shell and everything
    //  it runs would inherit.
    for (int number : {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGTSTP, SIGTTIN, SIGTTOU, SIGCHLD})
    {
      signal(number, SIG_DFL);
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);

    execvpe(shell_path.c_str(), argv.data(), envp.data());

    const std::string message = "imterm: could not run " + shell_path + "\r\n";
    if (::write(STDERR_FILENO, message.data(), message.size()) < 0) {}
    _exit(127);
  }

  set_cloexec(MASTER_FD);
  // Not blocking: a program that does not read what is typed must not stop the whole program (see write_all).
  const int flags = fcntl(MASTER_FD, F_GETFL);
  if (flags >= 0)
  {
    fcntl(MASTER_FD, F_SETFL, flags | O_NONBLOCK);
  }
}

void TERMINAL::os_hang_up()
{
  // Wake the reader thread, then hang the shell up.
  if (WAKE_FD[1] >= 0)
  {
    const char wake = 1;
    if (::write(WAKE_FD[1], &wake, 1) < 0) {}
  }
  // (One read for the test and the use: the reader thread sets PID to -1 when it collects the shell, and kill(-1) would signal every
  //  process the user owns.)
  const pid_t hang_up = PID.load();
  if (hang_up > 0)
  {
    kill(hang_up, SIGHUP);
  }
}

void TERMINAL::os_release()
{
  const pid_t child = PID.load();             // (The reader thread has ended: nothing changes it now.)
  if (child > 0)
  {
    int status = 0;
    bool gone = false;
    for (int i = 0; i < 40 && gone == false; i++)       // Up to 200 ms to leave on its own.
    {
      const pid_t r = ::waitpid(child, &status, WNOHANG);
      gone = (r == child || (r < 0 && errno != EINTR));
      if (gone == false)
      {
        ::usleep(5000);
      }
    }
    if (gone == false)
    {
      kill(child, SIGKILL);
      ::waitpid(child, &status, 0);
    }
  }

  if (MASTER_FD >= 0)
  {
    ::close(MASTER_FD);
  }
  if (WAKE_FD[0] >= 0)
  {
    ::close(WAKE_FD[0]);
  }
  if (WAKE_FD[1] >= 0)
  {
    ::close(WAKE_FD[1]);
  }
}

void TERMINAL::write_all(const char *Data, size_t Size)
{
  if (MASTER_FD < 0)
  {
    return;
  }

  // If the program reads nothing for this long, the rest is dropped.
  int stalls_left = 2;                        // of 50 ms each

  while (Size > 0)
  {
    const ssize_t n = ::write(MASTER_FD, Data, Size);
    if (n < 0)
    {
      if (errno == EINTR)
      {
        continue;
      }
      if (errno == EAGAIN && stalls_left-- > 0)
      {
        pollfd p {MASTER_FD, POLLOUT, 0};
        ::poll(&p, 1, 50);
        continue;
      }
      return;
    }
    Data += n;
    Size -= (size_t)n;
    stalls_left = 2;                          // (it is reading: a long paste fills the buffer many times)
  }
}

bool TERMINAL::send_event(const std::string& Data)
{
  if (MASTER_FD < 0)
  {
    return false;
  }
  // One write, never waited for: an app that reads nothing (it hangs) must not hold up the screen.  What does not fit is lost.
  for (int tries = 0; tries < 3; tries++)
  {
    const ssize_t n = ::write(MASTER_FD, Data.data(), Data.size());
    if (n < 0 && errno == EINTR)
    {
      continue;
    }
    return n == (ssize_t)Data.size();
  }
  return false;
}

TERMINAL::OS_WAIT TERMINAL::os_wait(int Timeout_Ms)
{
  for (;;)
  {
    pollfd fds[2] = {{MASTER_FD, POLLIN, 0}, {WAKE_FD[0], POLLIN, 0}};
    const int n = ::poll(fds, 2, Timeout_Ms);

    if (n < 0)
    {
      if (errno == EINTR)
      {
        continue;
      }
      return OS_WAIT::FAILED;
    }
    if (fds[1].revents & POLLIN)
    {
      return OS_WAIT::STOP;                   // Told to stop.
    }
    if (fds[0].revents & (POLLIN | POLLHUP | POLLERR))
    {
      return OS_WAIT::READABLE;
    }
    return OS_WAIT::NOTHING;
  }
}

TERMINAL::OS_READ TERMINAL::os_read(char *Buffer, size_t Size, size_t &Got)
{
  Got = 0;
  const ssize_t got = ::read(MASTER_FD, Buffer, Size);
  if (got < 0 && (errno == EINTR || errno == EAGAIN))
  {
    return OS_READ::AGAIN;
  }
  if (got <= 0)
  {
    return OS_READ::END;                      // EOF or EIO: the shell closed its terminal (it ended).
  }
  Got = (size_t)got;
  return OS_READ::DATA;
}

bool TERMINAL::os_shell_ended()
{
  // The shell may end while something it started in the background still holds the terminal: no end of file comes then.
  siginfo_t info {};
  const pid_t child = PID.load();
  // (WNOWAIT: only look.  It is collected in os_collect, as when the terminal closes.)
  return child > 0 && ::waitid(P_PID, (id_t)child, &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == child;
}

void TERMINAL::os_collect()
{
  int status = 0;
  for (int i = 0; i < 200; i++)             // (It may take a moment to be a zombie.)
  {
    const pid_t child = PID.load();
    const pid_t r = ::waitpid(child, &status, WNOHANG);
    if (r == child || (r < 0 && errno != EINTR))
    {
      if (r == child)
      {
        EXIT_CODE = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 0);
      }
      PID = -1;
      break;
    }
    ::usleep(5000);
  }
}
