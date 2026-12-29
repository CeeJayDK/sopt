// The crash report must come out even when the heap is unusable (sopt-crash-test, run by ctest with a time limit): every
// allocation after the crash crashes again. Until 2026-12-29 that ended in a hang without a word.
#include <cstdio>
#include <cstdlib>
#include <new>

#include "cli/crash.hpp"

static volatile bool broken = false;
static int* volatile nowhere = nullptr;

void* operator new(std::size_t n) {
  if (broken) *nowhere = 1;
  if (void* p = std::malloc(n)) return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main() {
  sopt::crash::install("sopt-crash-test.txt", "a command line too long for the small string buffer of std::string");
  const sopt::crash::Doing doing("reading a file with a name too long for the small string buffer.fx");
  broken = true;
  *nowhere = 1;
}
