#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "fx/classic.hpp"
#include "fx/frontend.hpp"
#include "verify/verify.hpp"

namespace sopt::fx {

struct Variant {
  Expr expr;
  std::string text;  // FX expression over the region's inputs
  uint32_t cost = 0;
  Klass klass = Klass::Within;
  Metrics worst;
  bool exhaustive = false;
  bool proven = false;          // V3 on the whole domain
  double provenFraction = 0.0;  // V3: share of the domain proven
  int amd = -1, nv = -1;  // measured ISA cost (fxstat + RGA, ptxas + nvdisasm), -1 = not measured
  int intel = -1;         // Intel driver's instruction count (ShaderInfo --batch, --driver-stats), -1 = n/a
  // Registers of the measured shader (AMD VGPRs / SGPRs, NVIDIA registers per thread), -1 =
  // not measured. Whole-shader counts (test scaffolding included): only differences matter.
  int amdVgprs = -1, amdSgprs = -1, nvRegs = -1;
  // Input values where it fails (describeProblems), e.g. "fails at F = 200 (NaN/inf at
  // some), fine on ..."; owner: kept and marked, the user decides; never picked by SOPT_AUTO.
  std::string problems;
  // Clearly more accurate than the original against exact math (accuracy variants, owner
  // 2026-09-26); fewer registers than the original on a measured vendor and more on none
  // (owner, 2026-10-04); notFaster: kept for one of those, not faster, at most one
  // instruction slower per measured vendor. Never picked by SOPT_AUTO.
  bool moreAccurate = false;
  bool fewerRegisters = false;
  bool notFaster = false;
  // Scheduling measures (owner, 2026-10-08; scheduleMetrics): the cost in the other mode
  // (performance mode, or without it when that is the main cost: perfFirst) and the tail after
  // the last texture fetch. perfFaster: not faster, but faster in the other mode (compiled
  // costs); betterScheduling: not faster, but a shorter tail. Both are notFaster variants.
  uint32_t otherCost = 0;
  uint32_t tail = 0;
  int amdOther = -1, nvOther = -1;  // measured in the other mode (uniforms as constants, or not)
  bool perfFirst = false;
  bool perfFaster = false;
  bool betterScheduling = false;
  // Backend normalization (--backends): instruction counts after the compilers' optimizers
  // (-1 = not measured) and whether the code is identical to the original's there.
  int spirv = -1, dxbc = -1;
  bool spirvSame = false, dxbcSame = false;
  // Back buffer formats (owner, 2026-09-30): a variant of a region that reads the back
  // buffer is checked for 10-bit (RGB10A2) and scRGB (FP16) back buffers too; where it
  // fails, it applies only under this preprocessor condition (e.g. "BUFFER_COLOR_SPACE <= 1"),
  // elsewhere the original is used.
  std::string formatGuard;
  // GPU families (owner, 2026-10-09; fx/platforms.hpp): compiled cost per platforms() entry and with the chosen
  // cost model; otherGpus: as fast as the original on the chosen model (or measured the same), faster on another
  // family; world: share-weighted change over the families in percent (negative = faster; worldChange).
  std::vector<int> platform;
  uint32_t compiled = 0;
  bool otherGpus = false;
  double world = 0.0;
};

struct RegionResult {
  Region region;
  std::string effect;  // the .fx it was found in
  uint32_t targetCost = 0;
  // Scheduling measures of the original (see Variant), for regions with uniforms or fetches.
  bool schedule = false;
  uint32_t targetOtherCost = 0;
  uint32_t targetTail = 0;
  int targetAmdOther = -1, targetNvOther = -1;  // see Variant
  std::vector<Variant> variants;  // cheapest first; less accurate ones after the others
  // Found, but some input range is assumed (not a fact): only in the report, unless
  // sopt-fx --assumed.
  std::vector<Variant> unwritten;
  bool limitHit = false;
  uint32_t onlyContraction = 0;  // cheaper only by explicit fma or free swizzles (dropped)
  int targetAmd = -1, targetNv = -1, targetIntel = -1;
  int targetAmdVgprs = -1, targetAmdSgprs = -1, targetNvRegs = -1;  // see Variant
  int targetSpirv = -1, targetDxbc = -1;  // backend normalization of the original
  std::vector<int> targetPlatform;  // the original's compiled cost per platforms() entry (see Variant)
  uint32_t targetCompiled = 0;      // ... and with the chosen cost model
  // The region's inputs with the back buffer as scRGB (FP16, [-0.5, 125]); empty when no
  // input range depends on the back buffer.
  std::vector<InputDecl> hdrInputs;
  double targetExactAbs = -1;    // the original's max error vs exact math (-1: not measured)
  uint32_t measuredNoGain = 0;   // dropped: not cheaper in the measured ISA
  uint32_t completedCost = 0;   // levels complete up to this (order-model units) ...
  uint32_t maxLevel = 0;        // ... of this many needed for an exhaustive search
  double sec = 0.0;
};

// The same statement of a shared header as another effect reads it (`other`, with its scRGB inputs or none): its
// variants serve both effects, so every input takes the widest range, and a range one of them does not know is not
// known; with another budget both must hold (Budget::also). False when the two read other math (the statement is then
// left alone).
bool mergeShared(RegionResult& kept, const Region& other, const std::vector<InputDecl>& otherHdr);

// Cost as the GPU compiler sees it: an add/sub over a single-use mul is contracted into
// an fma anyway (free here instead of the model's fusedAdd), and swizzles and
// constructors are free (register moves the compiler removes). Variants are kept only
// if this is lower than the original's, so that explicit mad() alone is no gain.
// Nodes computed only from constants and compile-time inputs are free too.
// "color8, max code diff 0", "rel 1e-06", ...
std::string budgetString(const Budget& b);

// half: computed in min16float (halfOpCost; a min16float region on GPUs with fp16 math).
// glsl: not compiled by fxc / DXC, which write (x << k) +- x as an integer multiply (kShlAddIsMul).
uint32_t compiledCost(const Expr& e, const CostModel& m, const std::vector<InputDecl>& inputs = {}, bool half = false,
                      bool glsl = false);

// Name of the preprocessor switch of a region: SOPT_<file stem>_<line>.
std::string switchName(const Region& r);

// SOPT_AUTO: the variant (1-based) with the lowest measured cost on the vendor (AMD, NVIDIA, or
// Intel from the driver's statistics), if lower than the original's; less accurate variants are
// never picked. 0 = none.
// dx: for DX9-DX12 (owner, 2026-09-27: pick per API too), where the driver gets fxc's DXBC:
// a variant fxc compiles to the original's code (dxbcSame), or to more DXBC instructions,
// is no gain there (--backends; without it the pick is the same for every API).
enum class Vendor { Amd, Nv, Intel };
int vendorPick(const RegionResult& rr, Vendor vendor, bool dx = false);

// The statement text that replaces the region's lines for one variant.
std::string variantStatement(const Region& r, const std::string& expr);

// Writes a copy of every source file that has regions with variants into outDir (by
// file name) with a switch per region:
//   #ifndef SOPT_File_12
//   #define SOPT_File_12 SOPT_GROUP   // 0 = original, 1..n = variants
//   #endif
//   #if SOPT_File_12 == 1 ... #else <original> #endif
// SOPT_GROUP (default 0) selects the first variant of every region at once. Returns the
// written paths.
// Classical rewrites (fx/classic.hpp) are written too, each under its switch; a region on their
// lines gives way.
// Easy mode (owner, 2026-10-08: "a ready file" for people who do not want to choose):
//   clean:  the picks written in directly, no SOPT_ switches (conditions that must stay, such as
//           __RENDERER__ or performance mode gates of classical rewrites, stay as #if);
//   allOn:  the usual variant file, every switch defaulting to its pick (SOPT_GROUP default 1, no
//           SOPT_AUTO block); meant for results reduced by easyPicks (one variant per region).
struct WriteOptions {
  bool clean = false;
  bool allOn = false;
  std::vector<std::filesystem::path> roots;  // the input folders (outputName); none: every file by its name
};
// Where a source file goes in the output folder: its path below the input folder it is in, so the output keeps the
// folders and can be copied over the Shaders folder (owner, 2026-10-21); else (outside them) its name.
std::filesystem::path outputName(const std::filesystem::path& file, const std::vector<std::filesystem::path>& roots);
std::vector<std::filesystem::path> writeVariants(const std::vector<RegionResult>& results,
                                                 const std::filesystem::path& outDir,
                                                 std::string& errors,
                                                 const std::vector<SourceRewrite>& rewrites = {},
                                                 const WriteOptions& wo = {});

// Easy mode picks (settings default to the safe choices). Per region the one variant we
// recommend, or none: faster (not an accuracy / register / scheduling only variant), bit-exact,
// within budget or (tooExact) closer to exact math, no problem inputs, no back buffer format guard,
// no #if guard; where measured (--isa / --sass) slower on no vendor and faster on one; the
// lowest measured (else static) cost wins. Classical rewrites: tables and vertex shader moves
// (Safe), also blend-stage ones (All), or none.
struct EasyOptions {
  bool tooExact = false;
  bool identicalOnly = false;  // only bit-exact and 8-bit identical variants (no "within budget"; owner, 2026-10-25)
  enum class Rewrites { None, Safe, All } rewrites = Rewrites::Safe;
};
void easyPicks(std::vector<RegionResult>& results, std::vector<SourceRewrite>& rewrites, const EasyOptions& eo);

struct ReportInfo {
  std::vector<std::string> effects;              // processed .fx files
  std::vector<std::pair<std::string, std::string>> failed;  // file, errors
  SkipCount skipped;
  std::string costModel;
  double seconds = 0.0;
  size_t checks = 0, checkFailures = 0;  // re-parses of the variant effects
  bool amd = false, nv = false;           // ISA measurements ran
  bool intel = false;                     // Intel driver statistics loaded (--driver-stats)
  bool spirv = false, dxbc = false;       // backend normalization ran
  bool schedule = false;                  // scheduling measures (some region has them)
  const std::vector<SourceRewrite>* rewrites = nullptr;  // classical source rewrites
  bool perfFirst = false;                 // the performance mode cost is the main cost
  std::vector<Hint> hints;                // advice on code sopt does not change (derivativeHints)
};

std::string markdownReport(const std::vector<RegionResult>& results, const ReportInfo& info);
// Every faster variant found (written or with assumed ranges; not the accuracy-only ones)
// as a rule in the rewrite library's format (search/library.hpp), one per distinct
// rewrite, with the region, costs and accuracy in a comment above it: material for the
// library (owner, 2026-09-29: people and AI look at them, generalize, then add them).
std::string foundRewrites(const std::vector<RegionResult>& results);

// The previous run's candidates (sopt-cache.txt in the output folder): per shape, one entry per key (ranges, budget,
// options). An entry cut off by a crash (no "end" line) is ignored.
struct CacheEntry {
  std::string key;
  std::vector<std::string> cands;
};
using RunCache = std::map<std::string, std::vector<CacheEntry>>;
RunCache loadRunCache(const std::filesystem::path& path);
void saveRunCache(const std::filesystem::path& path, const RunCache& cache);

// The change a parse error is in: the switch tested by the innermost #if around the error's line (parseError holds
// "file(line, column): error"). where has the switches as keys. Empty when no #if around it tests one.
std::string culpritSwitch(const std::string& parseError, const std::map<std::string, std::string>& where);

}  // namespace sopt::fx
