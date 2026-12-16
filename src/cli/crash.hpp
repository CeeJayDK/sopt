#pragma once
#include <filesystem>
#include <string>

// Crash report for sopt-fx (owner, 2026-12-14: a crash printed nothing). Each thread says what it is doing; on a crash
// (access violation, uncaught exception, abort) the reason and every thread's last activity go to the console and to
// sopt-crash.txt in the output folder, for the user to send in.
namespace sopt::crash {

// Installs the handlers; `report` is the file written on a crash, `command` the command line (both shown in it).
void install(const std::filesystem::path& report, const std::string& command);

// This thread's current activity ("searching Bloom.fx:120"), until the next call or the end of the scope.
class Doing {
 public:
  explicit Doing(const std::string& what);
  ~Doing();
  Doing(const Doing&) = delete;
  Doing& operator=(const Doing&) = delete;

 private:
  int slot_;
  std::string previous_;
};

}  // namespace sopt::crash
