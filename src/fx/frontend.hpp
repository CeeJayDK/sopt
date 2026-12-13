#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "fx/codegen.hpp"
#include "ir/expr.hpp"

namespace sopt::fx {

// scRGB back buffer (FP16) range for the HDR check: -0.5 is scRGB's lower bound (colors
// outside the sRGB gamut are negative), 125 is 10000 nits.
inline constexpr double kScRgbLo = -0.5, kScRgbHi = 125.0;

struct LoadOptions {
  std::vector<std::filesystem::path> includePaths;
  std::vector<std::pair<std::string, std::string>> macros;  // extra definitions
  unsigned width = 1920, height = 1080;                      // BUFFER_WIDTH / BUFFER_HEIGHT
  // Preprocessor definitions kept symbolic in code (see symbolicMacros()).
  std::set<std::string> symbolic;
  // BUFFER_WIDTH / BUFFER_HEIGHT kept symbolic too (int compile-time inputs), except on
  // the source lines in symbolicExclude ("file\nline") where a constant is needed.
  bool bufferSymbolic = false;
  std::set<std::string> symbolicExclude;
  // With bufferSymbolic: global static consts computed from the sizes (ReShade::PixelSize)
  // stay expressions of them (the parser's sopt_named_expressions).
  bool namedExpressions = false;
  // Plain HLSL (SM5 pixel shader) instead of ReShade FX: the parser's sopt_hlsl mode, no
  // ReShade macros, `entry` is the pixel shader entry point.
  bool hlsl = false;
  // GLSL fragment shader (the parser's sopt_glsl mode; implies hlsl's "plain source": no
  // ReShade macros or auto picks). Regions keep the GLSL text, variants are printed as GLSL.
  bool glsl = false;
  std::string entry = "main";
};

// One parse of an effect: the recorded dataflow graph plus the preprocessed text of
// every source line (to see which lines contain macro expansions).
struct Effect {
  std::filesystem::path path;
  std::unique_ptr<Codegen> cg;
  std::map<std::pair<std::string, uint32_t>, std::string> ppLines;  // (file, line) -> text
  std::vector<std::string> sourceFiles;  // the effect and its includes
  // Preprocessor definitions the effect tests with #ifdef/#ifndef (the ones ReShade lets
  // the user change), name -> value.
  std::map<std::string, std::string> userMacros;
  std::set<std::string> symbolic;  // of those, the ones kept symbolic in this parse
  unsigned width = 1920, height = 1080;  // BUFFER_WIDTH / BUFFER_HEIGHT of this parse
  bool bufferSymbolic = false;           // they are symbolic (see LoadOptions)
  bool hlsl = false;                     // plain HLSL or GLSL (see LoadOptions)
  bool glsl = false;                     // GLSL (see LoadOptions)
  // Plain HLSL: resources read as Name[index] (textures, buffers, RW textures / buffers), and
  // which of them are buffers.
  std::set<std::string> hlslFetchNames, hlslBuffers;
  std::map<std::string, unsigned> hlslArrays;  // resource arrays (bindless) -> brackets before the element's method
  std::vector<std::tuple<std::string, uint32_t, uint32_t>> templateSpans;  // HLSL template functions (no variants)
  // Object-like macros' replacement lists (for source lines that use BUFFER_SCREEN_SIZE etc.).
  std::map<std::string, std::string> objectMacros;
  // Function-like macros: parameters and replacement list (parameters by name; none with # or ##).
  std::map<std::string, std::pair<std::vector<std::string>, std::string>> functionMacros;
};

// The second parse that finds resolution-dependent regions: a 32:9 super ultrawide
// size, so a region that depends only on the aspect ratio differs from 1920x1080 too.
inline constexpr unsigned kAltWidth = 5120, kAltHeight = 1440;

// The back buffer size macros that bufferSymbolic keeps symbolic.
inline bool isBufferSizeMacro(const std::string& name) {
  return name == "BUFFER_WIDTH" || name == "BUFFER_HEIGHT";
}

// Loads an effect with BUFFER_WIDTH / BUFFER_HEIGHT symbolic: lines that fail to parse that
// way (texture sizes, array sizes, static const initializers) go to opt.symbolicExclude
// and the parse is retried. Returns null when it does not converge.
std::unique_ptr<Effect> loadEffectBufferSymbolic(const std::filesystem::path& path, LoadOptions& opt,
                                                 std::string& errors);

// Prefix of a symbolic preprocessor definition's identifier in the parsed code.
inline constexpr const char* kSymbolicPrefix = "__sopt_";

// The user-changeable numeric preprocessor definitions of an effect that can stay
// symbolic: its code still parses with each of them (and all together) replaced by a
// uniform. They become compile-time inputs of regions instead of baked-in numbers.
std::set<std::string> symbolicMacros(const std::filesystem::path& path, const LoadOptions& opt,
                                     const Effect& plain);

// Include folders loadEffect adds for a file: the folders above it and, inside reshade-shaders/Shaders, every folder
// below Shaders (as ReShade's Shaders/** search path).
std::vector<std::filesystem::path> folderIncludePaths(const std::filesystem::path& file);

// Preprocesses and parses one .fx file. Returns null and sets errors on failure.
std::unique_ptr<Effect> loadEffect(const std::filesystem::path& path, const LoadOptions& opt,
                                   std::string& errors);

// Where a region's input range comes from.
struct Fact {
  std::string input;
  bool fetch = false;  // the input is a texture fetch (its FX call text)
  std::string source;  // "ui_min/ui_max", "TEXCOORD", "BackBuffer (8-bit)", "assumed", ...
  bool assumed = false;
  // A likely range (owner, 2026-10-19: ranges as easy as possible): an input without facts whose suggestion has a
  // reason (a texture read, a color-like name, a uniform's default ...) is searched on that range. Its variants are
  // written behind their switches and marked, never put in easy mode's ready files.
  bool likely = false;
  // Key for a user-given range (see UserRanges): "<file name> <function> <variable>".
  std::string key;
  // For assumed ranges: a suggestion for the user and why.
  double suggestLo = 0, suggestHi = 0;
  std::string suggestWhy;
  int order = 3;  // asking order: uniforms, parameters, fetches, other variables
};

// Ranges the user supplied for inputs without facts, by Fact::key. File format, one per
// line ('#' starts a comment):
//   CRT.fx corner coord = [0, 0.1]
using UserRanges = std::map<std::string, std::pair<double, double>>;
// Reads a facts file into `out`; returns false and sets `error` on a malformed line.
bool readUserRanges(const std::filesystem::path& file, UserRanges& out, std::string& error);
// Parses "[lo, hi]", "lo hi" or "lo, hi".
bool parseRange(const std::string& text, double& lo, double& hi);

// One statement of a pixel shader whose value is pure arithmetic over variables:
//   Init:   float3 x = <rhs>;
//   Store:  x.rgb = <rhs>;   (also x *= <rhs>, then the region is x * (<rhs>))
//   Return: return <rhs>;
//   Write:  tex2Dstore(s, coord, <rhs>);   (a compute shader's store into a resource)
// Budgets from the output (design plan, step 4): the share of an output's tolerance one region may use, so several
// variants on at once stay below half a step: an eighth of a code (8 / 10 bits), 2^-13 relative for 16F.
inline double outputTolerance(int bits, double y) {
  return bits == 8 ? 0.125 / 255.0 : bits == 10 ? 0.125 / 1023.0 : std::ldexp(std::max(std::fabs(y), 6.1e-5), -13);
}

// The program's inputs are the variables it reads (named by their FX text, e.g.
// "color.rgb"), so a candidate printed with toString() is valid FX in place.
struct Region {
  enum class Kind { Init, Store, Return, Write } kind = Kind::Store;
  std::string file;          // source file path as the preprocessor names it
  uint32_t line = 0;         // first line of the statement (1-based)
  uint32_t lastLine = 0;     // line with the terminating ';'
  std::string function;      // enclosing function
  std::string lhs;           // statement text before the value: "float3 x =", "x.rgb =", "return"
  std::string rhs;           // ... and after it (Write: ")")
  // Other code on the statement's lines (owner, 2026-10-26: "{ return a * b; }", "a = x; b = y;", "float s = sin(x),
  // c = cos(x);"): the text before it on its first line, and its terminator with the text after it on its last line.
  std::string prefix, tail = ";";
  bool sharesLines() const { return !prefix.empty() || tail != ";"; }
  std::string original;      // original statement text (joined lines; windows: all statements)
  std::string text;          // the (root) statement without comments, on one line
  // Window: declarations of single-use temporaries inlined into this statement
  // (line ranges in the same file, before `line`); a variant removes them.
  std::vector<std::pair<uint32_t, uint32_t>> removed;
  // Window across #if/#else/#endif lines: the preprocessor condition under which its
  // statements compile as in this parse (variants apply only then). Empty otherwise.
  std::string guard;
  Program prog;
  bool hlsl = false;         // from a plain HLSL / GLSL file (no __VENDOR__ / __RENDERER__ auto picks)
  bool glsl = false;         // from a GLSL file (variants printed with toGlsl)
  std::vector<Fact> facts;   // one per input
  std::string budgetReason;  // how the budget was derived
};

struct RegionOptions {
  uint32_t minOps = 2;        // skip statements with fewer IR operations
  uint32_t maxOps = 32;       // ... or more (24 -> 32: corpus +5% saved, +15% time; owner, 2026-10-27)
  uint32_t maxStatements = 4; // statements per window (1 = single statements only)
  uint32_t maxInputs = 8;     // skip statements reading more distinct variables (corpus 2026-10-25: 4 / 8 -> 8 / 16
  uint32_t maxSlots = 16;     // ... or more input components                 +3.4% saved, +20% time)
  // Budgets from the output (owner, 2026-10-27): a value that reaches its pixel shader's 8-bit / 10-bit / 16F output
  // through math alone gets the largest error that keeps the output within a quarter of the format's step.
  bool outputBudgets = true;
  double defaultLo = -1000.0, defaultHi = 1000.0;  // range when nothing is known
  bool likelyRanges = true;   // use a reasoned suggestion as the range (Fact::likely); --no-likely: off
  double relEps = 1e-6;       // budget for values with a general use
  double texcoordPx = 0.01;   // budget for values only used as texture coordinates, in
                              // pixels on a target maxWidth wide
  double maxWidth = 7680;     // largest target width: SV_Position range [0, maxWidth] and
                              // the texcoord budget (8K; hardware limit 16384)
  const UserRanges* userRanges = nullptr;  // ranges for inputs without facts
  // The back buffer as scRGB (FP16: [-0.5, 125], 125 = 10000 nits) instead of 8-bit SDR
  // (sopt-fx extracts once more with this to check variants for HDR back buffers).
  bool hdrBackBuffer = false;
};

struct SkipCount {
  std::map<std::string, uint32_t> reasons;  // reason -> statements
  std::vector<std::string> details;         // "file:line: reason" when keepDetails
  bool keepDetails = false;
  void add(const std::string& r) { ++reasons[r]; }
  void add(const std::string& r, const std::string& file, uint32_t line) {
    add(r);
    if (keepDetails) details.push_back(file + ":" + std::to_string(line) + ": " + r);
  }
};

// Regions of all functions reachable from pixel shader entry points. `alt` is the same
// effect parsed at another resolution: statements whose value differs between the two
// depend on BUFFER_WIDTH/HEIGHT (through a static const) and are skipped.
// User range key for every read of a texture: "<effect file name> texture <name>".
std::string textureFactKey(const Effect& fx, const std::string& texture);
// Textures whose format gives no range (float or unknown formats, every texture in plain HLSL).
std::vector<std::string> unrangedTextures(const Effect& fx);
// User range key for every read of a groupshared variable (compute): "<file> groupshared <name>".
std::string groupsharedFactKey(const Effect& fx, const std::string& name);
// The float groupshared variables of an effect (by source name).
std::vector<std::string> groupsharedVariables(const Effect& fx);

// Hints for the report (owner, 2026-11-11): code sopt cannot change itself, with measured advice for its author.
struct Hint {
  std::string file;
  uint32_t line = 0;
  std::string text;
};
// ddx / ddy / ddx_coarse / ddy_coarse: what their _fine forms cost (StageBench, pixel shaders).
std::vector<Hint> derivativeHints(const Effect& fx);

std::vector<Region> extractRegions(const Effect& fx, const Effect* alt, const RegionOptions& opt,
                                   SkipCount& skipped);

// Paths the effect's settings switch on (owner, 2026-10-26): the values #if / #elif lines test its user-changeable
// definitions for (MODE == 2, QUALITY > 1, a bare FLAG), other than the current ones, as (name, value) pairs.
std::vector<std::pair<std::string, std::string>> settingValues(const Effect& fx);
// Whether lines [first, last] of `file` are inside an #if group (or the groups cannot be told).
bool underCondition(const Effect& fx, const std::string& file, uint32_t first, uint32_t last);
// Regions of `cfg` (a parse with one setting changed) on lines `def` (the default parse) leaves out, each guarded by
// the #if conditions it is under in cfg (variants apply only with that setting).
std::vector<Region> settingRegions(const Effect& def, const Effect& cfg, const Effect* alt, const RegionOptions& opt);

// One integer / or % of an effect (the --skips count, the int-to-uint rewrite in classic.hpp).
struct IntDivision {
  std::string file;
  uint32_t line = 0;
  uint32_t seq = 0;             // emission order
  bool isFloat = false;         // a float division: only its place among the line's divisions (intDivRewrites)
  bool mod = false, isSigned = false;
  unsigned rows = 1;            // vector size; 0 = a matrix
  unsigned leftRows = 1, rightRows = 1;  // operands as written (a scalar the parser promoted to the vector's size stays 1)
  const char* divisor = "";     // "variable", "constant power of 2", "constant"
  bool compileTime = false;     // nothing at run time (the compiler folds it)
  bool proven = false;          // dividend >= 0 and divisor >= 1, both from known ranges (none assumed)
};
std::vector<IntDivision> intDivisions(const Effect& fx, const RegionOptions& opt);

// UTF-8 path strings, as the preprocessor writes them into #line directives.
std::string pathString(const std::filesystem::path& p);
std::filesystem::path pathFrom(const std::string& s);

// Source text cache (lines without terminators).
const std::vector<std::string>* sourceLines(const std::string& file);

}  // namespace sopt::fx
