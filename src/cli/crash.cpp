#include "cli/crash.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace sopt::crash {
namespace {

// One slot per thread that ever said what it does; read without locks when crashing (best effort).
constexpr int kSlots = 256;
struct Slot {
  std::atomic<bool> used{false};
  char text[240] = {};
};
Slot slots[kSlots];
thread_local int mySlot = -1;
std::string reportPath, commandLine;
std::atomic<bool> reporting{false};

void onTerminate();

int slotOfThisThread() {
  if (mySlot >= 0) return mySlot;
  std::set_terminate(onTerminate);  // per thread on Windows
  for (int i = 0; i < kSlots; ++i) {
    bool expected = false;
    if (slots[i].used.compare_exchange_strong(expected, true)) {
#ifdef _WIN32
      ULONG guarantee = 64 * 1024;  // stack left for the report after a stack overflow
      SetThreadStackGuarantee(&guarantee);
#endif
      return mySlot = i;
    }
  }
  return -1;
}

void setText(int slot, const char* s) {
  if (slot < 0) return;
  std::strncpy(slots[slot].text, s, sizeof(slots[slot].text) - 1);
  slots[slot].text[sizeof(slots[slot].text) - 1] = 0;
}

// The memory of the report itself: after a crash the heap may be broken or locked.
char message[kSlots * 256 + 1024];
size_t messageSize = 0;

void append(const char* s) {
  const size_t n = std::min(std::strlen(s), sizeof(message) - 1 - messageSize);
  std::memcpy(message + messageSize, s, n);
  messageSize += n;
}

void put(int fd, const char* s, size_t n) {
#ifdef _WIN32
  (void)!_write(fd, s, static_cast<unsigned>(n));
#else
  (void)!write(fd, s, n);
#endif
}

int openReport() {
#ifdef _WIN32
  return _open(reportPath.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_TEXT, _S_IREAD | _S_IWRITE);
#else
  return open(reportPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
#endif
}

void report(const char* reason) {
  thread_local bool mine = false;
  if (reporting.exchange(true)) {
    if (mine) std::_Exit(3);  // the report itself crashed: what it wrote so far is all there is
    for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));  // another thread reports and ends the process
  }
  mine = true;
  append("\nsopt-fx " SOPT_VERSION " stopped: ");
  append(reason);
  append("\nWhat it was doing:\n");
  bool any = false;
  for (const Slot& s : slots)
    if (s.used && s.text[0]) append("  "), append(s.text), append("\n"), any = true;
  if (!any) append("  (starting up)\n");
  put(2, message, messageSize);
  int fd = openReport();
  if (fd < 0) {  // the output folder may not exist yet (this one does use the heap)
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(reportPath).parent_path(), ec);
    fd = openReport();
  }
  if (fd < 0) return;
  put(fd, message + 1, messageSize - 1);
  put(fd, "\nCommand: ", 10);
  put(fd, commandLine.c_str(), commandLine.size());
  put(fd, "\n", 1);
  messageSize = 0;
  append("This was saved to ");
  append(reportPath.c_str());
  append(": please send that file and your shader to\nhttps://github.com/CeeJayDK/sopt/issues\n");
  put(2, message, messageSize);
}

void onTerminate() {
  std::string reason = "an internal error";
  if (const std::exception_ptr e = std::current_exception()) {
    try {
      std::rethrow_exception(e);
    } catch (const std::bad_alloc&) {
      reason = "out of memory";
    } catch (const std::exception& x) {
      reason = std::string("internal error: ") + x.what();
    } catch (...) {
      reason = "an unknown internal error";
    }
  }
  report(reason.c_str());
  std::_Exit(3);
}

void onSignal(int sig) {
  report(sig == SIGSEGV ? "crash (invalid memory access)"
         : sig == SIGFPE ? "crash (arithmetic error)"
         : sig == SIGILL ? "crash (illegal instruction)"
                         : "crash (aborted)");
  std::_Exit(3);
}

#ifdef _WIN32
LONG WINAPI onException(EXCEPTION_POINTERS* info) {
  const DWORD code = info->ExceptionRecord->ExceptionCode;
  char reason[96];
  std::snprintf(reason, sizeof(reason), "crash (%s, code 0x%08lX)",
                code == EXCEPTION_ACCESS_VIOLATION ? "invalid memory access"
                : code == EXCEPTION_STACK_OVERFLOW ? "stack overflow"
                : code == EXCEPTION_INT_DIVIDE_BY_ZERO ? "division by zero"
                                                       : "exception",
                static_cast<unsigned long>(code));
  report(reason);
  std::_Exit(3);
}
#endif

}  // namespace

void install(const std::filesystem::path& file, const std::string& command) {
  reportPath = file.string();
  commandLine = command;
  std::error_code ec;
  std::filesystem::remove(file, ec);  // an earlier run's report
  slotOfThisThread();
  for (int sig : {SIGSEGV, SIGFPE, SIGILL, SIGABRT}) std::signal(sig, onSignal);
#ifdef _WIN32
  SetUnhandledExceptionFilter(onException);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);  // no dialog: the report says it
#endif
}

Doing::Doing(const std::string& what) : slot_(slotOfThisThread()) {
  if (slot_ >= 0) previous_ = slots[slot_].text;
  setText(slot_, what.c_str());
}

Doing::~Doing() { setText(slot_, previous_.c_str()); }

}  // namespace sopt::crash
