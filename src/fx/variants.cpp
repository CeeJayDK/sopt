#include "fx/variants.hpp"

#include "fx/platforms.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>

namespace sopt::fx {

namespace fs = std::filesystem;

namespace {

std::string indentOf(const std::string& line) {
  return line.substr(0, line.find_first_not_of(" \t") == std::string::npos
                            ? line.size()
                            : line.find_first_not_of(" \t"));
}

const char* budgetText(const Budget& b, char* buf, size_t n) {
  switch (b.kind) {
    case Budget::Kind::Exact: return "exact";
    case Budget::Kind::Color8:
    case Budget::Kind::Color10:
      std::snprintf(buf, n, "color%d, max code diff %d", b.codeBits(), b.maxCodeDiff);
      return buf;
    case Budget::Kind::Texcoord:
      std::snprintf(buf, n, "texcoord, %g px at %g wide", b.px, b.width);
      return buf;
    case Budget::Kind::Abs: std::snprintf(buf, n, "abs %g", b.eps); return buf;
    case Budget::Kind::Rel: std::snprintf(buf, n, "rel %g", b.eps); return buf;
  }
  return "?";
}

std::string escapeCell(std::string s) {
  std::string out;
  for (char c : s) {
    if (c == '|') out += "\\|";
    else if (c == '\n') out += ' ';
    else out += c;
  }
  return out;
}

}  // namespace

// A number as %g prints it (text around it is joined as strings: names and expressions have no length limit).
static std::string fmtG(double v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%g", v);
  return buf;
}

std::string budgetString(const Budget& b) {
  char buf[96];
  std::string s = budgetText(b, buf, sizeof(buf));
  for (const Budget& a : b.also) s += std::string(" and ") + budgetText(a, buf, sizeof(buf));
  return s;
}

namespace {
bool sameBudget(const Budget& a, const Budget& b) {
  return a.kind == b.kind && a.eps == b.eps && a.maxCodeDiff == b.maxCodeDiff && a.px == b.px && a.width == b.width &&
         a.vsExact == b.vsExact && a.errorScale == b.errorScale;
}
}  // namespace

bool mergeShared(RegionResult& kept, const Region& other, const std::vector<InputDecl>& otherHdr) {
  Region& r = kept.region;
  std::vector<InputDecl>& a = r.prog.inputs;
  const std::vector<InputDecl>& b = other.prog.inputs;
  if (a.size() != b.size() || r.facts.size() != other.facts.size() || r.prog.half != other.prog.half ||
      toString(r.prog.target, a) != toString(other.prog.target, b))
    return false;
  for (size_t k = 0; k < a.size(); ++k)
    if (a[k].type != b[k].type || a[k].compileTime != b[k].compileTime || a[k].value != b[k].value) return false;
  auto widen = [](std::vector<InputDecl>& x, const std::vector<InputDecl>& y) {
    for (size_t k = 0; k < x.size(); ++k) {
      if (x[k].lo != y[k].lo || x[k].hi != y[k].hi || x[k].grid != y[k].grid) x[k].grid = 0;
      x[k].lo = std::min(x[k].lo, y[k].lo);
      x[k].hi = std::max(x[k].hi, y[k].hi);
    }
  };
  if (!kept.hdrInputs.empty() || !otherHdr.empty()) {
    if (kept.hdrInputs.empty()) kept.hdrInputs = a;
    widen(kept.hdrInputs, otherHdr.empty() ? b : otherHdr);
  }
  widen(a, b);
  for (size_t k = 0; k < r.facts.size(); ++k) {
    Fact& f = r.facts[k];
    const Fact& g = other.facts[k];
    if (g.assumed && !f.assumed) f = g;
    else if (g.assumed && !g.likely) f.likely = false;
  }
  // Every effect's budget must hold (Budget::also). The main one is picked by the budgets alone, not by which effect
  // came first: an exact one alone (it holds for all), else relative ones first, the stricter switches and the
  // smaller limit first.
  std::vector<Budget> all = {r.prog.budget};
  for (const Budget& x : r.prog.budget.also) all.push_back(x);
  all[0].also.clear();
  bool known = false;
  for (const Budget& x : all) known = known || sameBudget(x, other.prog.budget);
  if (!known) {
    all.push_back(other.prog.budget);
    auto rank = [](const Budget& x) {
      return std::make_tuple(x.kind != Budget::Kind::Exact, x.kind != Budget::Kind::Rel, x.vsExact, x.errorScale,
                             static_cast<int>(x.kind), x.eps, x.maxCodeDiff);
    };
    std::stable_sort(all.begin(), all.end(), [&](const Budget& x, const Budget& y) { return rank(x) < rank(y); });
    if (all[0].kind == Budget::Kind::Exact) all.resize(1);
    r.prog.budget = all[0];
    r.prog.budget.also.assign(all.begin() + 1, all.end());
    // "back buffer" stays in the reason: sopt-fx checks such regions for the other back buffer formats.
    const bool backBuffer = (r.budgetReason + other.budgetReason).find("back buffer") != std::string::npos;
    r.budgetReason = std::string("the budget of every effect that reads it") + (backBuffer ? " (in one, a back buffer output)" : "");
  }
  return true;
}

uint32_t compiledCost(const Expr& e, const CostModel& m, const std::vector<InputDecl>& inputs, bool half, bool glsl) {
  const auto uses = (m.fusedAdd || hasFolds(m)) ? useCounts(e) : std::vector<uint32_t>();
  const auto ct = compileTimeNodes(e, inputs);
  const auto folded = foldedNodes(e, uses, m);
  const auto div = divCosts(e, m, ct);
  auto isArith = [&](uint32_t i) {
    const Op op = e.nodes[i].op;
    return op != Op::Input && op != Op::Const && op != Op::Swizzle && op != Op::Construct;
  };
  auto isConst = [&](uint32_t i, float v) {
    const Node& n = e.nodes[i];
    if (n.op != Op::Const) return false;
    for (unsigned k = 0; k < width(n.type); ++k)
      if (n.value[k] != v) return false;
    return true;
  };
  // (x << k) +- x is one integer multiply: the add pays it, the shift nothing unless something else reads it too.
  std::vector<bool> asMul(e.nodes.size(), false);
  std::vector<uint32_t> shiftReads(e.nodes.size(), 0);
  if (!glsl && (fuseBits(m) & kShlAddIsMul))
    for (uint32_t i = 0; i < e.nodes.size(); ++i) {
      const Node& n = e.nodes[i];
      if (n.op != Op::UAdd && n.op != Op::USub) continue;
      for (int k = 0; k < 2 && !asMul[i]; ++k) {
        const Node& s = e.nodes[n.args[k]];
        if (s.op != Op::UShl || s.args[0] != n.args[1 - k] || e.nodes[s.args[1]].op != Op::Const) continue;
        asMul[i] = true;
        ++shiftReads[n.args[k]];
      }
    }
  uint32_t cost = 0;
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    if (shiftReads[i] && shiftReads[i] == uses[i]) continue;
    if (n.op == Op::Swizzle || n.op == Op::Construct || ct[i]) continue;
    if (const int f = m.fusedAdd ? fusedArg(e, i, uses, m.divIsMul) : -1; f >= 0 && !ct[n.args[f]]) continue;
    // Merged into another instruction (omod, 3-operand min / max, NVIDIA scale, LOP3 / IADD3 / LEA ...).
    if (folded[i] && (!ct[n.args[0]] || e.nodes[n.args[0]].op == Op::Const) &&
        (!ct[n.args[1]] || e.nodes[n.args[1]].op == Op::Const))
      continue;
    // Source modifiers of the consuming instruction; bit casts are no instruction at all.
    if ((n.op == Op::Neg || n.op == Op::Abs) && i != e.root) continue;
    if (n.op == Op::AsUint || n.op == Op::AsFloat) continue;
    if (n.op == Op::Sqrt && div[i]) continue;  // only reciprocals read it: they are the rsqrt
    // Output modifier of the producing instruction (clamp(x, 0, 1) is saturate).
    const bool sat = n.op == Op::Saturate ||
                     (n.op == Op::Clamp && isConst(n.args[1], 0.0f) && isConst(n.args[2], 1.0f));
    if (sat && isArith(n.args[0])) continue;
    const bool reduce = info(n.op).shape == Shape::Reduce;
    const unsigned w = width(reduce ? e.nodes[n.args[0]].type : n.type);
    if (half && isFloat(n.type))  // a division keeps divCosts (one reciprocal per divisor), at the fp16 rate
      cost += div[i] ? (div[i] * halfCosts(m).mufuPct + 50) / 100 : halfOpCost(m, sat ? Op::Saturate : n.op, w);
    else cost += div[i] ? div[i] : m.opCost(sat ? Op::Saturate : asMul[i] ? Op::UMul : n.op, w);
  }
  return cost;
}

std::string switchName(const Region& r) {
  std::string stem = pathFrom(r.file).stem().string();
  for (auto& c : stem)
    if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
  std::string name = "SOPT_" + stem + "_";
  if (!r.removed.empty()) name += std::to_string(r.removed.front().first) + "_";
  return name + std::to_string(r.line);
}

// Class text of a variant: "within budget", "too exact, more accurate (not faster)",
// "bit-exact, fewer registers (not faster)", ...
std::string variantClass(const Variant& v, int codeBits) {
  std::string s = klassName(v.klass, codeBits);
  if (v.moreAccurate) s += ", more accurate";
  if (v.fewerRegisters && v.notFaster) s += ", fewer registers";
  if (v.perfFaster) s += v.perfFirst ? ", faster without performance mode" : ", faster in performance mode";
  if (v.betterScheduling) s += ", better scheduling";
  if (v.otherGpus) s += ", faster on other GPUs (same on the chosen one)";
  if (v.notFaster) s += " (not faster)";
  return s;
}

int vendorPick(const RegionResult& rr, Vendor vendor, bool dx) {
  if (rr.region.hlsl) return 0;  // plain HLSL has no __VENDOR__ / __RENDERER__
  auto cost = [&](const Variant& v) { return vendor == Vendor::Amd ? v.amd : vendor == Vendor::Nv ? v.nv : v.intel; };
  const int target = vendor == Vendor::Amd ? rr.targetAmd : vendor == Vendor::Nv ? rr.targetNv : rr.targetIntel;
  if (target < 0) return 0;
  int best = 0, bestCost = target;
  for (size_t k = 0; k < rr.variants.size(); ++k) {
    const Variant& v = rr.variants[k];
    const int c = cost(v);
    if (v.klass == Klass::LessAccurate || v.klass == Klass::Accurate || !v.problems.empty() || v.notFaster || c < 0 || c >= bestCost) continue;
    if (dx && (v.dxbcSame || (v.dxbc >= 0 && rr.targetDxbc >= 0 && v.dxbc > rr.targetDxbc))) continue;
    best = static_cast<int>(k + 1);
    bestCost = c;
  }
  return best;
}

std::string variantStatement(const Region& r, const std::string& expr) {
  return r.prefix + r.lhs + " " + expr + r.rhs + r.tail;
}

void easyPicks(std::vector<RegionResult>& results, std::vector<SourceRewrite>& rewrites, const EasyOptions& eo) {
  for (RegionResult& rr : results) {
    // Likely ranges are guesses: never an easy pick; expert mode offers them behind switches. Cleared, not skipped: easy
    // files have no switches, so every variant left here was written in one after another (SuperDepth3D.fx: "float2 TC"
    // declared twice, 2026-10-24).
    if (std::any_of(rr.region.facts.begin(), rr.region.facts.end(), [](const Fact& f) { return f.likely; })) {
      rr.variants.clear();
      continue;
    }
    int best = -1;
    long bestKey = 0;
    for (size_t k = 0; k < rr.variants.size(); ++k) {
      const Variant& v = rr.variants[k];
      const bool klassOk = v.klass == Klass::BitExact || v.klass == Klass::Identical8 ||
                           (!eo.identicalOnly && (v.klass == Klass::Within || (eo.tooExact && v.klass == Klass::Accurate)));
      if (!klassOk || v.notFaster || !v.problems.empty() || !v.formatGuard.empty() || !rr.region.guard.empty())
        continue;
      // fxc compiles it to the original's code: only the code's look changes (an effect's author, 2026-10-25).
      if (v.dxbcSame) continue;
      const bool amd = v.amd >= 0 && rr.targetAmd >= 0, nv = v.nv >= 0 && rr.targetNv >= 0;
      if ((amd && v.amd > rr.targetAmd) || (nv && v.nv > rr.targetNv)) continue;
      if (!v.otherGpus && (amd || nv) && !((amd && v.amd < rr.targetAmd) || (nv && v.nv < rr.targetNv))) continue;
      // As fast on the chosen card, faster on some families, maybe slower on others (owner, 2026-10-09): taken only
      // when it helps more Steam users than it slows down (share-weighted change below 0); without survey data,
      // only when no family gets slower.
      if (v.otherGpus) {
        bool anySlower = false;
        for (size_t f = 0; f < v.platform.size() && f < rr.targetPlatform.size(); ++f)
          anySlower = anySlower || v.platform[f] > rr.targetPlatform[f];
        if (shareSurvey().empty() ? anySlower : v.world >= 0.0) continue;
      }
      const long key = amd || nv ? (amd ? v.amd : 0) + (nv ? v.nv : 0) : static_cast<long>(v.cost);
      // Equal on the chosen card: the one that helps the world most (share-weighted).
      if (best < 0 || key < bestKey || (key == bestKey && v.world < rr.variants[best].world))
        best = static_cast<int>(k), bestKey = key;
    }
    if (best < 0) {
      rr.variants.clear();
    } else {
      Variant v = rr.variants[best];
      rr.variants = {v};
    }
  }
  rewrites.erase(std::remove_if(rewrites.begin(), rewrites.end(),
                                [&](const SourceRewrite& rw) {
                                  if (eo.rewrites == EasyOptions::Rewrites::None) return true;
                                  return eo.rewrites == EasyOptions::Rewrites::Safe && rw.tag == "B";
                                }),
                 rewrites.end());
}

fs::path outputName(const fs::path& file, const std::vector<fs::path>& roots) {
  std::error_code ec;
  const fs::path f = fs::weakly_canonical(file, ec);
  for (const fs::path& r : roots) {
    const fs::path rel = f.lexically_relative(fs::weakly_canonical(r, ec));
    if (!rel.empty() && *rel.begin() != "..") return rel;
  }
  return f.filename();
}

std::vector<fs::path> writeVariants(const std::vector<RegionResult>& results,
                                    const fs::path& outDir, std::string& errors,
                                    const std::vector<SourceRewrite>& rewrites, const WriteOptions& wo) {
  std::map<std::string, std::vector<const RegionResult*>> byFile;
  for (const auto& r : results)
    if (!r.variants.empty()) byFile[r.region.file].push_back(&r);
  std::map<std::string, std::vector<const SourceRewrite*>> rewritesByFile;
  for (const auto& r : rewrites) {
    rewritesByFile[r.file].push_back(&r);
    byFile[r.file];  // a file with rewrites only is written too
  }
  std::vector<fs::path> written;
  std::error_code ec;
  fs::create_directories(outDir, ec);
  std::map<std::string, std::string> names;  // output name -> source
  for (auto& [file, regs] : byFile) {
    const std::vector<std::string>* lines = sourceLines(file);
    if (!lines) {
      errors += "cannot read " + file + "\n";
      continue;
    }
    const std::string name = outputName(pathFrom(file), wo.roots).generic_string();
    if (names.count(name)) {
      errors += "two sources named " + name + ": " + names[name] + " and " + file + " (skipped)\n";
      continue;
    }
    names[name] = file;
    if (fs::equivalent(outDir / name, pathFrom(file), ec)) {
      errors += "not overwriting the source " + file + " (output folder is its folder)\n";
      continue;
    }
    // Regions (single statements and windows) may share lines: keep the largest gains.
    std::sort(regs.begin(), regs.end(), [](const RegionResult* a, const RegionResult* b) {
      const int ga = int(a->targetCost) - int(a->variants[0].cost), gb = int(b->targetCost) - int(b->variants[0].cost);
      if (ga != gb) return ga > gb;
      return a->region.removed.size() > b->region.removed.size();
    });
    struct Piece {
      uint32_t first, last;
      const RegionResult* rr;
      bool root;
      const SourceRewrite* rw = nullptr;  // a classical rewrite's edit instead of a region
      const LineEdit* edit = nullptr;
    };
    std::vector<Piece> pieces;
    auto overlaps = [&](uint32_t a, uint32_t b) {
      for (const auto& p : pieces)
        if (a <= p.last && p.first <= b) return true;
      return false;
    };
    // Classical rewrites first: a region on their lines gives way.
    std::vector<const SourceRewrite*> fileRewrites;
    for (const SourceRewrite* rw : rewritesByFile[file]) {
      bool clash = false;
      for (const LineEdit& e : rw->edits) clash = clash || overlaps(e.first, e.last) || e.last > lines->size();
      if (clash) continue;
      fileRewrites.push_back(rw);
      for (const LineEdit& e : rw->edits) pieces.push_back({e.first, e.last, nullptr, false, rw, &e});
    }
    for (const RegionResult* rr : regs) {
      const Region& r = rr->region;
      bool clash = overlaps(r.line, r.lastLine) || r.lastLine > lines->size();
      for (const auto& [a, b] : r.removed) clash = clash || overlaps(a, b) || b >= r.line;
      if (clash) continue;
      for (const auto& [a, b] : r.removed) pieces.push_back({a, b, rr, false});
      pieces.push_back({r.line, r.lastLine, rr, true});
    }
    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.first < b.first; });
    std::string out =
        wo.clean ? std::string("// Optimized by SweetOpt (sopt-fx, easy mode): the changes marked \"// sopt:\" below are\n"
                               "// verified to give the same picture (or one within the stated accuracy) and to be faster.\n")
        : wo.allOn ? std::string("// Optimized by SweetOpt (sopt-fx, easy mode). Each SOPT_<file>_<line> switch is set to the\n"
                                 "// recommended change (1); set it, or SOPT_GROUP, to 0 for the original code.\n"
                                 "#ifndef SOPT_GROUP\n#define SOPT_GROUP 1\n#endif\n")
                   : std::string("// Variants generated by sopt (shader superoptimizer). Each SOPT_<file>_<line>\n"
                                 "// switch selects the original (0) or a verified alternative (1..n) of one\n"
                                 "// statement or window; SOPT_GROUP = k selects alternative k everywhere (the last\n"
                                 "// one where a region has fewer).\n"
                                 "#ifndef SOPT_GROUP\n#define SOPT_GROUP 0\n#endif\n");
    if (pieces.empty()) continue;
    bool anyPick = false;
    for (const Piece& p : wo.clean || wo.allOn ? std::vector<Piece>{} : pieces)
      anyPick = anyPick || (p.rr && (vendorPick(*p.rr, Vendor::Amd) || vendorPick(*p.rr, Vendor::Nv) || vendorPick(*p.rr, Vendor::Intel)));
    bool anyTooExact = false;
    for (const Piece& p : pieces)
      if (p.rr)
        for (const Variant& v : p.rr->variants) anyTooExact = anyTooExact || v.klass == Klass::Accurate;
    if (anyTooExact && !wo.clean)
      out += "// SOPT_TOO_EXACT = 0 turns off the \"too exact\" variants: closer to exact math than the\n"
             "// float32 original, so they differ from it where it rounds (fine or better for most\n"
             "// effects; wrong where the effect relies on the rounding).\n"
             "#ifndef SOPT_TOO_EXACT\n#define SOPT_TOO_EXACT 1\n#endif\n";
    if (anyPick)
      out += "// SOPT_AUTO = 1: switches not set otherwise take the variant measured fastest on\n"
             "// the GPU's vendor (__VENDOR__: AMD 0x1002, NVIDIA 0x10DE, Intel 0x8086; others: original) and\n"
             "// API (__RENDERER__ < 0x10000: DX9-DX12, where fxc's DXBC reaches the driver).\n"
             "#ifndef SOPT_AUTO\n#define SOPT_AUTO 0\n#endif\n";
    // Switches up front, outside any #if of the source.
    for (const SourceRewrite* rw : wo.clean ? std::vector<const SourceRewrite*>{} : fileRewrites) {
      const std::string sw = rewriteSwitch(*rw);
      out += "#ifndef " + sw + "\n#define " + sw + " SOPT_GROUP // 0 = original, 1 = " + rw->description + "\n#endif\n";
    }
    std::set<const RegionResult*> declared;
    for (const Piece& p : pieces) {
      if (wo.clean || !p.rr || !declared.insert(p.rr).second) continue;
      const std::string sw = switchName(p.rr->region);
      const std::string n = std::to_string(p.rr->variants.size());
      const std::string note = " // 0 = original, 1.." + n + " = variants (larger = " + n + ")\n";
      const int amd = vendorPick(*p.rr, Vendor::Amd), nv = vendorPick(*p.rr, Vendor::Nv);
      const int amdDx = vendorPick(*p.rr, Vendor::Amd, true), nvDx = vendorPick(*p.rr, Vendor::Nv, true);
      const int intel = vendorPick(*p.rr, Vendor::Intel), intelDx = vendorPick(*p.rr, Vendor::Intel, true);
      if ((!amd && !nv && !intel) || wo.allOn) {
        out += "#ifndef " + sw + "\n#define " + sw + " SOPT_GROUP" + note + "#endif\n";
        continue;
      }
      out += "#ifndef " + sw + "\n";
      std::string kw = "#if";
      // Per vendor; a DX9-DX12 line first where fxc makes the pick differ (0 = original).
      auto vendor = [&](const char* id, int pick, int pickDx) {
        if (pickDx != pick) {
          out += kw + " SOPT_AUTO && __VENDOR__ == " + id + " && __RENDERER__ < 0x10000\n#define " + sw + " " +
                 std::to_string(pickDx) + "\n";
          kw = "#elif";
        }
        if (pick) out += kw + " SOPT_AUTO && __VENDOR__ == " + id + "\n#define " + sw + " " + std::to_string(pick) + "\n", kw = "#elif";
      };
      vendor("0x1002", amd, amdDx);
      vendor("0x10DE", nv, nvDx);
      vendor("0x8086", intel, intelDx);
      out += "#else\n#define " + sw + " SOPT_GROUP" + note + "#endif\n#endif\n";
    }
    uint32_t next = 1;  // next source line to copy
    // GLSL: #version (and #extension) must come before anything but comments, so the header
    // goes after them.
    bool glslFile = false;
    for (const Piece& p : pieces) glslFile = glslFile || (p.rr && p.rr->region.glsl);
    if (glslFile) {
      uint32_t after = 0;
      for (uint32_t i = 1; i <= lines->size() && i < pieces.front().first; ++i) {
        const std::string& l = (*lines)[i - 1];
        const size_t b = l.find_first_not_of(" \t");
        if (b != std::string::npos && (l.compare(b, 8, "#version") == 0 || l.compare(b, 10, "#extension") == 0)) after = i;
      }
      std::string head;
      for (; next <= after; ++next) head += (*lines)[next - 1] + "\n";
      out = head + out;
    }
    for (const Piece& p : pieces) {
      if (p.rw && wo.clean) {
        // The rewrite itself; conditions that must stay (renderer, performance mode) as #if.
        for (; next < p.first; ++next) out += (*lines)[next - 1] + "\n";
        const std::string& x = p.edit->extra;
        const std::string cond = x.rfind(" && ", 0) == 0 ? x.substr(4) : x;
        if (cond.empty()) {
          out += "// sopt: " + p.rw->description + "\n";
          for (const auto& l : p.edit->lines) out += l + "\n";
          next = p.last + 1;
          continue;
        }
        if (p.edit->lines.empty()) {
          out += "#if !(" + cond + ") // sopt: " + p.rw->description + "\n";
        } else {
          out += "#if " + cond + " // sopt: " + p.rw->description + "\n";
          for (const auto& l : p.edit->lines) out += l + "\n";
          out += "#else\n";
        }
        for (; next <= p.last; ++next) out += (*lines)[next - 1] + "\n";
        out += "#endif\n";
        continue;
      }
      if (p.rw) {
        for (; next < p.first; ++next) out += (*lines)[next - 1] + "\n";
        const std::string sw = rewriteSwitch(*p.rw);
        const std::string on = sw + " >= 1" + p.edit->extra;
        if (p.edit->lines.empty()) {
          out += "#if !(" + on + ") // sopt: " + p.rw->description + "\n";
        } else {
          out += "#if " + on + " // sopt: " + p.rw->description + "\n";
          for (const auto& l : p.edit->lines) out += l + "\n";
          out += "#else\n";
        }
        for (; next <= p.last; ++next) out += (*lines)[next - 1] + "\n";
        out += "#endif\n";
        continue;
      }
      const RegionResult* rr = p.rr;
      const Region& r = rr->region;
      for (; next < p.first; ++next) out += (*lines)[next - 1] + "\n";
      const std::string sw = switchName(r);
      // A window across #if lines applies only while they compile as when it was found.
      // Its terms are parenthesized: "(A) && !defined(B)".
      const std::string guard = r.guard.empty() ? std::string() : " && " + r.guard;
      // Condition under which variant k is used (a back buffer format guard included).
      // A too-exact variant applies only while SOPT_TOO_EXACT is set.
      bool anyFormat = false;
      for (const Variant& v : rr->variants)
        anyFormat = anyFormat || !v.formatGuard.empty() || v.klass == Klass::Accurate;
      auto cond = [&](size_t k) {
        const bool last = k + 1 == rr->variants.size();
        const std::string& fg = rr->variants[k].formatGuard;
        return sw + (last ? " >= " : " == ") + std::to_string(k + 1) + guard + (fg.empty() ? "" : " && (" + fg + ")") +
               (rr->variants[k].klass == Klass::Accurate ? " && SOPT_TOO_EXACT" : "");
      };
      if (!p.root && wo.clean) {
        // Inlined into the picked variant (easy picks have no guards or format conditions).
        next = p.last + 1;
        continue;
      }
      if (!p.root) {
        // A statement inlined into the variants: only the original needs it.
        if (anyFormat) {
          std::string any;
          for (size_t k = 0; k < rr->variants.size(); ++k) any += (k ? " || (" : "(") + cond(k) + ")";
          out += "#if !(" + any + ")\n";
        } else {
          out += "#if " + sw + " < 1" + (r.guard.empty() ? std::string() : " || !(" + r.guard + ")") + "\n";
        }
        for (; next <= p.last; ++next) out += (*lines)[next - 1] + "\n";
        out += "#endif\n";
        continue;
      }
      const std::string ind = indentOf((*lines)[r.line - 1]);
      for (size_t k = 0; k < rr->variants.size(); ++k) {
        const Variant& v = rr->variants[k];
        // The last variant also takes larger values, so SOPT_GROUP = k works for regions
        // with fewer than k variants.
        if (!wo.clean) out += std::string(k == 0 ? "#if " : "#elif ") + cond(k) + "\n";
        char note[640];
        int len = std::snprintf(note, sizeof(note), " // sopt: %s, cost %u -> %u",
                                variantClass(v, r.prog.budget.codeBits()).c_str(), rr->targetCost, v.cost);
        if ((v.klass == Klass::Accurate || v.klass == Klass::LessAccurate) && rr->targetExactAbs >= 0 && len > 0)
          len += std::snprintf(note + len, sizeof(note) - len, ", max err vs exact %.2g (original %.2g)",
                               v.worst.exactAbs, rr->targetExactAbs);
        if (rr->schedule && len > 0 && len < 500 && (v.otherCost != v.cost || rr->targetOtherCost != rr->targetCost))
          len += std::snprintf(note + len, sizeof(note) - len, ", %s %u -> %u",
                               v.perfFirst ? "without performance mode" : "performance mode", rr->targetOtherCost,
                               v.otherCost);
        if (rr->schedule && len > 0 && len < 500 && v.amdOther >= 0 && rr->targetAmdOther >= 0)
          len += std::snprintf(note + len, sizeof(note) - len, " (amd %d -> %d)", rr->targetAmdOther, v.amdOther);
        if (rr->schedule && len > 0 && len < 500 && v.nvOther >= 0 && rr->targetNvOther >= 0)
          len += std::snprintf(note + len, sizeof(note) - len, " (nv %d -> %d)", rr->targetNvOther, v.nvOther);
        if (rr->schedule && len > 0 && len < 500 && v.tail != rr->targetTail)
          len += std::snprintf(note + len, sizeof(note) - len, ", tail %u -> %u", rr->targetTail, v.tail);
        if (v.amd >= 0 && rr->targetAmd >= 0 && len > 0 && len < 500)
          len += std::snprintf(note + len, sizeof(note) - len, ", amd %d -> %d", rr->targetAmd, v.amd);
        if (v.nv >= 0 && rr->targetNv >= 0 && len > 0 && len < 500)
          len += std::snprintf(note + len, sizeof(note) - len, ", nv %d -> %d", rr->targetNv, v.nv);
        if (v.intel >= 0 && rr->targetIntel >= 0 && len > 0 && len < 500)
          len += std::snprintf(note + len, sizeof(note) - len, ", intel %d -> %d", rr->targetIntel, v.intel);
        std::string back;
        for (const Fact& f : rr->region.facts)
          if (f.likely) {
            back += "; likely range: " + f.input + " in [" + fmtG(f.suggestLo) + ", " + fmtG(f.suggestHi) + "] (" +
                    f.suggestWhy + ")";
          }
        // Register counts only where they change (register pressure).
        if (v.amdVgprs >= 0 && rr->targetAmdVgprs >= 0 && v.amdVgprs != rr->targetAmdVgprs)
          back += ", vgpr " + std::to_string(rr->targetAmdVgprs) + " -> " + std::to_string(v.amdVgprs);
        if (v.nvRegs >= 0 && rr->targetNvRegs >= 0 && v.nvRegs != rr->targetNvRegs)
          back += ", nv regs " + std::to_string(rr->targetNvRegs) + " -> " + std::to_string(v.nvRegs);
        if (v.spirv >= 0 && rr->targetSpirv >= 0)
          back += v.spirvSame ? ", spirv: same code as original"
                              : ", spirv " + std::to_string(rr->targetSpirv) + " -> " + std::to_string(v.spirv);
        if (v.dxbc >= 0 && rr->targetDxbc >= 0)
          back += v.dxbcSame ? ", dxbc: same code as original"
                             : ", dxbc " + std::to_string(rr->targetDxbc) + " -> " + std::to_string(v.dxbc);
        if (!v.formatGuard.empty()) back += "; only where " + v.formatGuard;
        std::string text = v.text;
        // BUFFER_WIDTH / BUFFER_HEIGHT are int literals: BUFFER_WIDTH / BUFFER_HEIGHT in the
        // code would be an integer division, so the code converts them.
        bool intInputs = false;
        std::vector<InputDecl> codeInputs = r.prog.inputs;
        for (auto& d : codeInputs)
          if (d.compileTime && isBufferSizeMacro(d.name)) {
            d.name = "float(" + d.name + ")";
            intInputs = true;
          }
        if (intInputs) text = toString(v.expr, codeInputs);
        out += ind + variantStatement(r, text) + note + back + (v.problems.empty() ? "" : "; " + v.problems) + "\n";
      }
      if (wo.clean) {
        next = p.last + 1;
        continue;
      }
      out += "#else\n";
      for (; next <= p.last; ++next) out += (*lines)[next - 1] + "\n";
      out += "#endif\n";
    }
    for (; next <= lines->size(); ++next) out += (*lines)[next - 1] + "\n";
    // A UTF-8 byte order mark must stay the first bytes of the file (DisplayDepth.fx has
    // one): ahead of the generated header, not after it.
    const std::string bom = "\xEF\xBB\xBF";
    if (const size_t pos = out.find(bom); pos != std::string::npos) out = bom + out.erase(pos, bom.size());
    const fs::path dst = outDir / name;
    fs::create_directories(dst.parent_path(), ec);
    std::ofstream f(dst, std::ios::binary);
    f << out;
    if (!f) {
      errors += "cannot write " + dst.string() + "\n";
      continue;
    }
    written.push_back(dst);
  }
  return written;
}

// Where each variant helps and harms (owner, 2026-10-09): the static cost on every GPU family as the change against
// the original, and the Steam-user-weighted change ("world").
static std::string gpuFamilyTable(const RegionResult& rr) {
  const auto& ps = platforms();
  if (rr.targetPlatform.size() != ps.size()) return "";
  bool any = false;
  for (const auto& v : rr.variants) any = any || v.platform.size() == ps.size();
  if (!any) return "";
  const bool shares = !shareSurvey().empty();
  char buf[64];
  std::string s = "\nGPU families (static cost models; change against the original, - = faster):\n\n| # |";
  for (const auto& p : ps) {
    s += std::string(" ") + p.vendor + " " + p.label;
    if (shares) {
      std::snprintf(buf, sizeof(buf), " (%.1f%%)", p.share);
      s += buf;
    }
    s += " |";
  }
  s += shares ? " Steam users |\n|---|" : "\n|---|";
  for (size_t k = 0; k < ps.size(); ++k) s += "---|";
  s += shares ? "---|\n| 0 |" : "\n| 0 |";
  for (int c : rr.targetPlatform) s += " " + std::to_string(c) + " |";
  s += shares ? " |\n" : "\n";
  for (size_t k = 0; k < rr.variants.size(); ++k) {
    const Variant& v = rr.variants[k];
    if (v.platform.size() != ps.size()) continue;
    s += "| " + std::to_string(k + 1) + " |";
    for (size_t f = 0; f < ps.size(); ++f) {
      const int t = rr.targetPlatform[f], c = v.platform[f];
      if (c == t) s += " = |";
      else {
        std::snprintf(buf, sizeof(buf), " %s%+.0f%% |", c < t ? "**" : "", t > 0 ? 100.0 * (c - t) / t : 0.0);
        s += buf;
        if (c < t) s.insert(s.size() - 2, "**");
      }
    }
    if (shares) {
      std::snprintf(buf, sizeof(buf), " %+.1f%% |", v.world);
      s += buf;
    }
    s += "\n";
  }
  if (shares) s += "\nShares: Steam Hardware & Software Survey, " + shareSurvey() + " (cards without a model of their own left out).\n";
  return s;
}

std::string markdownReport(const std::vector<RegionResult>& results, const ReportInfo& info) {
  std::string s = "# sopt report\n\n";
  size_t withVariants = 0;
  for (const auto& r : results) withVariants += !r.variants.empty();
  char buf[512];
  std::snprintf(buf, sizeof(buf),
                "- Effects: %zu parsed, %zu failed\n- Regions searched: %zu, with cheaper "
                "variants: %zu\n- Cost model: %s\n- Variant effects re-parsed: %zu, failed: %zu\n"
                "- Time: %.1f s\n\n",
                info.effects.size(), info.failed.size(), results.size(), withVariants,
                info.costModel.c_str(), info.checks, info.checkFailures, info.seconds);
  s += buf;
  s += "Costs are the static cost model's (quarter-VALU units for rdna3); amd / nv are "
       "measured instructions (fxstat + RGA, ptxas + nvdisasm), with the change against the "
       "original (row 0); amd vgpr / nv regs: registers of the measured shader (whole-shader "
       "counts with the test scaffolding, so only the change against row 0 matters: more "
       "registers can mean fewer waves in flight). Classes: bit-exact; 8-bit identical; within budget; too exact "
       "(outside the budget only where at least as close to exact math as the original); "
       "less accurate (listed for you to judge by its error); \"more accurate\": at most a "
       "quarter of the original's error against exact math, \"(not faster)\": kept for its "
       "accuracy at up to one instruction more. spirv / dxbc (--backends): instructions after "
       "the compilers' optimizers (SPIR-V: fxstat's spirv-opt passes; DXBC: Microsoft's fxc "
       "-O3, what DX9-DX11 games get), \"same\" = identical code to the original's there, "
       "i.e. the compiler already does it on that backend. \"vs exact\" is the max error "
       "against exact math. \"auto\" marks what SOPT_AUTO = 1 selects on that vendor. Ranges "
       "marked *assumed* are defaults, not facts: check them before using a variant.\n\n";
  if (info.schedule)
    s += std::string("Scheduling (regions with uniforms or texture fetches): ") +
         (info.perfFirst ? "cost is the performance mode cost (uniforms are constants there), \"without perf. mode\" "
                           "the normal one"
                         : "\"perf. mode\" is the cost with ReShade's performance mode on (uniforms are constants "
                           "there)") +
         "; tail: the cost of the work that waits for the last texture fetch (shorter lets the GPU "
         "do more while the samples arrive). \"faster in performance mode\" / \"better "
         "scheduling\" variants are not faster otherwise (at most one instruction slower where "
         "measured); like the other \"(not faster)\" ones, SOPT_AUTO never picks them.\n\n";
  if (info.rewrites && !info.rewrites->empty()) {
    s += "## Classical rewrites\n\nSource changes before the superoptimizer, each under its own switch (0 = original, "
         "1 = rewritten; SOPT_GROUP sets it like the variants). amd: the effect's pixel / compute shaders measured "
         "(RGA) with the switch off and on, scratch: spilled registers in memory, reads: texture / memory reads.\n\n"
         "| switch | where | rewrite | amd | scratch | reads | amd, performance mode |\n|---|---|---|---|---|---|---|\n";
    for (const auto& rw : *info.rewrites) {
      auto pair = [](int a, int b) { return a < 0 || b < 0 ? std::string("-") : std::to_string(a) + " -> " + std::to_string(b); };
      s += "| `" + rewriteSwitch(rw) + "` | " + pathFrom(rw.file).filename().string() + ":" + std::to_string(rw.line) +
           " (" + rw.function + ") | " + escapeCell(rw.description) + " | " + pair(rw.amdBefore, rw.amdAfter) + " | " +
           pair(rw.scratchBefore, rw.scratchAfter) + " | " + pair(rw.vmemBefore, rw.vmemAfter) + " | " +
           pair(rw.amdPerfBefore, rw.amdPerfAfter) + " |\n";
    }
    s += "\n";
  }
  if (!info.hints.empty()) {
    s += "## Hints\n\nCode SweetOpt does not change itself, with what the alternative costs on the cards measured "
         "(GPU Blueprint).\n\n";
    for (const auto& h : info.hints)
      s += "- " + pathFrom(h.file).filename().string() + ":" + std::to_string(h.line) + " " + h.text + "\n";
    s += "\n";
  }
  if (!info.failed.empty()) {
    s += "## Effects that failed to parse\n\n";
    for (const auto& [f, e] : info.failed) s += "- `" + f + "`: " + escapeCell(e.substr(0, 300)) + "\n";
    s += "\n";
  }
  s += "## Regions with variants\n\n";
  for (const auto& rr : results) {
    if (rr.variants.empty()) continue;
    const Region& r = rr.region;
    s += "### `" + switchName(r) + "` — " + pathFrom(r.file).filename().string() + ":" +
         (r.removed.empty() ? "" : std::to_string(r.removed.front().first) + "-") + std::to_string(r.line) +
         " (" + r.function + ")\n\n";
    s += (r.glsl ? "```glsl\n" : "```hlsl\n") + r.original + "\n```\n\n";
    if (!r.guard.empty()) s += "Applies only while `" + r.guard + "` (preprocessor).\n\n";
    s += "Inputs:\n";
    for (size_t k = 0; k < r.prog.inputs.size(); ++k) {
      const auto& d = r.prog.inputs[k];
      s += "- `" + d.name + "` in [" + fmtG(d.lo) + ", " + fmtG(d.hi) + "]" +
           (d.grid ? " grid " + std::to_string(d.grid) : std::string()) + " — " + r.facts[k].source +
           (r.facts[k].assumed ? " (*assumed*)" : "") + "\n";
    }
    s += std::string("\nBudget: ") + budgetString(r.prog.budget) + " (" +
         r.budgetReason + "). Original cost " + std::to_string(rr.targetCost);
    if (info.amd) {
      s += ", amd " + std::to_string(rr.targetAmd);
      if (rr.targetAmdVgprs >= 0)
        s += " (" + std::to_string(rr.targetAmdVgprs) + " vgpr, " + std::to_string(rr.targetAmdSgprs) + " sgpr)";
    }
    if (info.nv) {
      s += ", nv " + std::to_string(rr.targetNv);
      if (rr.targetNvRegs >= 0) s += " (" + std::to_string(rr.targetNvRegs) + " regs)";
    }
    if (info.intel) s += ", intel " + std::to_string(rr.targetIntel);
    s += ".";
    const bool exact = rr.targetExactAbs >= 0;
    if (exact) {
      std::snprintf(buf, sizeof(buf), " Original's max error vs exact math: %.3g.", rr.targetExactAbs);
      s += buf;
    }
    // Row 0 is the original; costs with the gain against it; "auto" marks what
    // SOPT_AUTO = 1 picks per vendor.
    const int pickAmd = vendorPick(rr, Vendor::Amd), pickNv = vendorPick(rr, Vendor::Nv);
    const int pickAmdDx = vendorPick(rr, Vendor::Amd, true), pickNvDx = vendorPick(rr, Vendor::Nv, true);
    const int pickIntel = vendorPick(rr, Vendor::Intel), pickIntelDx = vendorPick(rr, Vendor::Intel, true);
    const bool autoCol = pickAmd || pickNv || pickIntel;
    auto withGain = [&](int c, int t) {
      if (c < 0) return std::string("?");
      std::string cell = std::to_string(c);
      if (t > 0 && c != t) {
        std::snprintf(buf, sizeof(buf), " (%+.0f%%)", 100.0 * (c - t) / t);
        cell += buf;
      }
      return cell;
    };
    auto regsCell = [&](int c, int t) {
      if (c < 0) return std::string("?");
      std::string cell = std::to_string(c);
      if (t >= 0 && c != t) {
        std::snprintf(buf, sizeof(buf), " (%+d)", c - t);
        cell += buf;
      }
      return cell;
    };
    s += "\n\n| # | code | cost |";
    const bool sched = info.schedule && rr.schedule;
    if (sched) s += info.perfFirst ? " without perf. mode | tail |" : " perf. mode | tail |";
    if (info.amd) s += " amd | amd vgpr |";
    if (info.nv) s += " nv | nv regs |";
    if (info.intel) s += " intel |";
    if (info.spirv) s += " spirv |";
    if (info.dxbc) s += " dxbc |";
    s += std::string(" class | max abs err |") + (exact ? " vs exact |" : "") + " verified |" +
         (autoCol ? " auto |" : "") + "\n|---|---|---|";
    if (sched) s += "---|---|";
    if (info.amd) s += "---|---|";
    if (info.nv) s += "---|---|";
    if (info.intel) s += "---|";
    if (info.spirv) s += "---|";
    if (info.dxbc) s += "---|";
    s += std::string(exact ? "---|---|---|---|" : "---|---|---|") + (autoCol ? "---|" : "") + "\n";
    s += "| 0 | `" + escapeCell((r.glsl ? toGlsl : toString)(r.prog.target, r.prog.inputs)) + "` | " + std::to_string(rr.targetCost) + " |";
    if (sched) s += " " + std::to_string(rr.targetOtherCost) + " | " + std::to_string(rr.targetTail) + " |";
    if (info.amd) s += " " + withGain(rr.targetAmd, -1) + " | " + regsCell(rr.targetAmdVgprs, -1) + " |";
    if (info.nv) s += " " + withGain(rr.targetNv, -1) + " | " + regsCell(rr.targetNvRegs, -1) + " |";
    if (info.intel) s += " " + withGain(rr.targetIntel, -1) + " |";
    if (info.spirv) s += " " + withGain(rr.targetSpirv, -1) + " |";
    if (info.dxbc) s += " " + withGain(rr.targetDxbc, -1) + " |";
    s += " original | 0 |";
    if (exact) {
      std::snprintf(buf, sizeof(buf), " %.3g |", rr.targetExactAbs);
      s += buf;
    }
    s += std::string(" |") + (autoCol ? " |" : "") + "\n";
    for (size_t k = 0; k < rr.variants.size(); ++k) {
      const Variant& v = rr.variants[k];
      s += "| " + std::to_string(k + 1) + " | `" + escapeCell(v.text) + "` | " +
           withGain(static_cast<int>(v.cost), static_cast<int>(rr.targetCost)) + " |";
      if (sched)
        s += " " + withGain(static_cast<int>(v.otherCost), static_cast<int>(rr.targetOtherCost)) + " | " +
             withGain(static_cast<int>(v.tail), static_cast<int>(rr.targetTail)) + " |";
      if (info.amd) s += " " + withGain(v.amd, rr.targetAmd) + " | " + regsCell(v.amdVgprs, rr.targetAmdVgprs) + " |";
      if (info.nv) s += " " + withGain(v.nv, rr.targetNv) + " | " + regsCell(v.nvRegs, rr.targetNvRegs) + " |";
      if (info.intel) s += " " + withGain(v.intel, rr.targetIntel) + " |";
      if (info.spirv) s += " " + (v.spirvSame ? std::string("same") : withGain(v.spirv, rr.targetSpirv)) + " |";
      if (info.dxbc) s += " " + (v.dxbcSame ? std::string("same") : withGain(v.dxbc, rr.targetDxbc)) + " |";
      std::string cls = variantClass(v, r.prog.budget.codeBits());
      if (!v.formatGuard.empty()) cls += "; only where `" + v.formatGuard + "`";
      std::snprintf(buf, sizeof(buf), " %s | %.3g |", cls.c_str(), v.worst.maxAbs);
      s += buf;
      if (exact) {
        std::snprintf(buf, sizeof(buf), " %.3g |", v.worst.exactAbs);
        s += buf;
      }
      if (v.exhaustive) s += " all points |";
      else if (v.proven) s += " proven |";
      else if (v.provenFraction > 0.0) {
        const double pc = 100.0 * v.provenFraction;
        if (pc >= 99.99) std::snprintf(buf, sizeof(buf), " sampled, proven on >99.99%% |");
        else std::snprintf(buf, sizeof(buf), " sampled, proven on %.4g%% |", pc);
        s += buf;
      } else s += " sampled |";
      if (autoCol) {
        std::string a;
        const int idx = static_cast<int>(k + 1);
        // "AMD", "NVIDIA (Vulkan/GL)", "AMD (DX)": the API only where the picks differ.
        auto mark = [&](const char* name, int pick, int pickDx) {
          std::string m;
          if (pick == idx && pickDx == idx) m = name;
          else if (pick == idx) m = std::string(name) + " (Vulkan/GL)";
          else if (pickDx == idx) m = std::string(name) + " (DX)";
          if (!m.empty()) a += (a.empty() ? "" : ", ") + m;
        };
        mark("AMD", pickAmd, pickAmdDx);
        mark("NVIDIA", pickNv, pickNvDx);
        mark("Intel", pickIntel, pickIntelDx);
        s += " " + a + " |";
      }
      s += "\n";
    }
    s += gpuFamilyTable(rr);
    for (size_t k = 0; k < rr.variants.size(); ++k)
      if (!rr.variants[k].problems.empty())
        s += "\n**Variant " + std::to_string(k + 1) + "** " + rr.variants[k].problems +
             ". Not used by SOPT_AUTO; limiting the input to the fine range avoids the problem.\n";
    s += "\n";
  }
  s += "## Regions that need value ranges\n\n"
       "Some input has no known range. A check on made-up ranges proves nothing, so no variant is shown. Give the\n"
       "ranges in sopt-facts.txt (--facts) or with --ask, or add ui_min/ui_max, and run again.\n\n";
  for (const auto& rr : results) {
    if (rr.unwritten.empty()) continue;
    const Region& r = rr.region;
    std::string assumed;
    for (const auto& f : r.facts)
      if (f.assumed) assumed += (assumed.empty() ? "" : ", ") + ("`" + f.input + "`");
    s += "- " + pathFrom(r.file).filename().string() + ":" + std::to_string(r.line) + " (needs: " + assumed + "): `" +
         escapeCell((r.glsl ? toGlsl : toString)(r.prog.target, r.prog.inputs)) + "`\n";
  }
  s += "\n## Regions without cheaper variants\n\n";
  for (const auto& rr : results) {
    if (!rr.variants.empty() || !rr.unwritten.empty()) continue;
    const Region& r = rr.region;
    std::string why = rr.limitHit ? ", search limit hit (levels complete to " + std::to_string(rr.completedCost) +
                                        " of " + std::to_string(rr.maxLevel) + ")"
                                  : "";
    if (rr.onlyContraction) why += ", only explicit fma/modifiers";
    if (rr.measuredNoGain) why += ", no measured gain";
    // As strings: a long expression was cut at 511 characters, without its line end (2 lines in the 2026-11-17 corpus).
    s += "- " + pathFrom(r.file).filename().string() + ":" + std::to_string(r.line) + " (cost " +
         std::to_string(rr.targetCost) + why + "): `" +
         escapeCell((r.glsl ? toGlsl : toString)(r.prog.target, r.prog.inputs)) + "`\n";
  }
  s += "\n## Skipped statements\n\n| reason | count |\n|---|---|\n";
  std::vector<std::pair<uint32_t, std::string>> sk;
  for (const auto& [k, v] : info.skipped.reasons) sk.emplace_back(v, k);
  std::sort(sk.rbegin(), sk.rend());
  for (const auto& [v, k] : sk) s += "| " + escapeCell(k) + " | " + std::to_string(v) + " |\n";
  return s;
}

std::string foundRewrites(const std::vector<RegionResult>& results) {
  // Markdown, for people (owner, 2026-11-22, from a shader author's feedback: real input names instead of in1, in2, inputs on
  // lines of their own, markdown like the rest). Library rules are generalized from these by hand.
  std::string s =
      "# sopt: faster forms found\n\n"
      "Every faster form sopt-fx found, next to the original. Inputs are as the shader reads them; their ranges are\n"
      "what sopt-fx knew. Before a form goes into SweetOpt's rewrite library (library/rewrites.txt), generalize it\n"
      "and check it there with `sopt --check-library`.\n";
  std::set<std::string> seen;
  char buf[256];
  auto typeName = [](Type t) {
    return t == Type::Bool ? std::string("bool") : t == Type::Uint ? std::string("uint")
           : width(t) == 1 ? std::string("float") : "float" + std::to_string(width(t));
  };
  for (const auto& rr : results) {
    const Region& r = rr.region;
    auto print = [&](const Expr& e) { return (r.glsl ? toGlsl : toString)(e, r.prog.inputs); };
    const std::string fence = std::string("```") + (r.glsl ? "glsl" : "hlsl") + "\n";
    const std::string original = print(r.prog.target);
    std::string inputs;
    if (!r.prog.inputs.empty()) {
      inputs = "| input | type | range |\n|---|---|---|\n";
      for (const auto& d : r.prog.inputs) {
        std::snprintf(buf, sizeof(buf), "[%.9g, %.9g]", d.lo, d.hi);
        inputs += "| `" + escapeCell(d.name) + "` | " + typeName(d.type) + " | " + buf + " |\n";
      }
    }
    // Not ones that are not faster, nor ones fxc compiles to the same code.
    for (const auto& v : rr.variants) {
      if (v.notFaster || v.dxbcSame) continue;
      const std::string faster = print(v.expr);
      if (!seen.insert(original + "\n" + faster + "\n" + inputs).second) continue;
      s += "\n## " + pathFrom(r.file).filename().string() + ":" +
           (r.removed.empty() ? "" : std::to_string(r.removed.front().first) + "-") + std::to_string(r.line) + " (" +
           r.function + "): cost " + std::to_string(rr.targetCost) + " → " + std::to_string(v.cost) + ", " +
           variantClass(v, r.prog.budget.codeBits()) + "\n\n";
      s += fence + original + "\n```\n\n→\n\n" + fence + faster + "\n```\n\n" + inputs;
      std::vector<std::string> more;
      if (rr.targetAmd >= 0 && v.amd >= 0) more.push_back("AMD " + std::to_string(rr.targetAmd) + " → " + std::to_string(v.amd));
      if (rr.targetNv >= 0 && v.nv >= 0) more.push_back("NVIDIA " + std::to_string(rr.targetNv) + " → " + std::to_string(v.nv));
      if (rr.targetIntel >= 0 && v.intel >= 0)
        more.push_back("Intel " + std::to_string(rr.targetIntel) + " → " + std::to_string(v.intel));
      if (rr.targetDxbc >= 0 && v.dxbc >= 0) more.push_back("DXBC " + std::to_string(rr.targetDxbc) + " → " + std::to_string(v.dxbc));
      std::snprintf(buf, sizeof(buf), "max abs error %.3g", v.worst.maxAbs);
      more.push_back(buf);
      if (rr.targetExactAbs >= 0) {
        std::snprintf(buf, sizeof(buf), "vs exact %.3g (original %.3g)", v.worst.exactAbs, rr.targetExactAbs);
        more.push_back(buf);
      }
      if (v.proven) more.push_back("proven (V3)");
      if (!v.problems.empty()) more.push_back(v.problems);
      std::string line;
      for (const auto& m : more) line += (line.empty() ? "" : " · ") + m;
      s += (inputs.empty() ? "" : "\n") + line + "\n";
    }
  }
  return s;
}

RunCache loadRunCache(const fs::path& path) {
  RunCache cache;
  std::ifstream f(path, std::ios::binary);
  std::string line, shape;
  CacheEntry e;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("shape ", 0) == 0) shape = line.substr(6), e = CacheEntry{};
    else if (line.rfind("key ", 0) == 0) e.key = line.substr(4);
    else if (line.rfind("cand ", 0) == 0) e.cands.push_back(line.substr(5));
    else if (line == "end" && !shape.empty()) cache[shape].push_back(e), shape.clear();
  }
  return cache;
}

void saveRunCache(const fs::path& path, const RunCache& cache) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  std::ofstream f(path, std::ios::binary);
  f << "# SweetOpt cache: every searched region's verified candidates, read by the next run in this output folder\n"
       "# (unchanged regions are only verified again, changed ones start from these). Delete it or use --no-cache\n"
       "# to search everything from scratch.\n";
  for (const auto& [shape, list] : cache)
    for (const auto& e : list) {
      f << "shape " << shape << "\nkey " << e.key << "\n";
      for (const auto& c : e.cands) f << "cand " << c << "\n";
      f << "end\n";
    }
}

std::string culpritSwitch(const std::string& parseError, const std::map<std::string, std::string>& where) {
  // ReShade's file(line, col): error, or DXC's file:line:col: error
  static const std::regex at(R"((\S+\.[A-Za-z]+)(?:\((\d+), \d+\)|:(\d+):\d+): (?:fatal )?error)");
  std::smatch m;
  if (!std::regex_search(parseError, m, at)) return "";
  std::ifstream in(pathFrom(m[1].str()));
  const int n = std::stoi(m[m[2].matched ? 2 : 3].str());
  std::vector<std::string> open;  // per open #if: its #if / #elif lines
  std::string line;
  for (int l = 1; l <= n && std::getline(in, line); ++l) {
    if (!line.empty() && line.back() == '\r') line.pop_back();  // or "#endif" would not close its #if on Linux
    const size_t h = line.find_first_not_of(" \t");
    if (h == std::string::npos || line[h] != '#') continue;
    const size_t d = line.find_first_not_of(" \t", h + 1);
    const std::string w = d == std::string::npos ? "" : line.substr(d, line.find_first_of(" \t", d) - d);
    if (w.rfind("if", 0) == 0) open.push_back(line);
    else if (w == "elif" && !open.empty()) open.back() += "\n" + line;
    else if (w == "endif" && !open.empty()) open.pop_back();
  }
  for (auto o = open.rbegin(); o != open.rend(); ++o)
    for (const auto& [sw, unusedAt] : where)
      for (size_t p = o->find(sw); p != std::string::npos; p = o->find(sw, p + 1))
        if (p + sw.size() == o->size() ||
            !(std::isalnum(static_cast<unsigned char>((*o)[p + sw.size()])) || (*o)[p + sw.size()] == '_'))
          return sw;
  return "";
}

}  // namespace sopt::fx
