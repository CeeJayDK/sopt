#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "ir/parser.hpp"
#include "fx/blend.hpp"
#include "fx/guard.hpp"
#include "fx/frontend.hpp"
#include "fx/hoist.hpp"
#include "fx/variants.hpp"
#include "fx/platforms.hpp"
#include "measure/driverstats.hpp"
#include "measure/tools.hpp"
#include "search/driver.hpp"
#include "test.hpp"

using namespace sopt;
namespace fs = std::filesystem;

namespace {

const fs::path kEffect = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_test.fx";

// Facts and suggestions as they are without likely ranges (fx_likely_ranges tests those).
fx::RegionOptions noLikely() {
  fx::RegionOptions r;
  r.likelyRanges = false;
  return r;
}

struct Loaded {
  std::vector<fx::Region> regions;
  fx::SkipCount skipped;
};

Loaded load() {
  Loaded l;
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(kEffect, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return l;
  }
  lo.width = fx::kAltWidth;
  lo.height = fx::kAltHeight;
  auto alt = fx::loadEffect(kEffect, lo, err);
  l.skipped.keepDetails = true;
  l.regions = fx::extractRegions(*e, alt.get(), noLikely(), l.skipped);
  return l;
}

const fx::Region* at(const Loaded& l, uint32_t line) {
  for (const auto& r : l.regions)
    if (r.line == line && fs::path(r.file).filename() == "sopt_test.fx") return &r;
  return nullptr;
}

bool skippedAt(const Loaded& l, uint32_t line, const std::string& reason) {
  const std::string key = "sopt_test.fx:" + std::to_string(line) + ": " + reason;
  for (const auto& d : l.skipped.details)
    if (d.size() >= key.size() && d.compare(d.size() - key.size(), key.size(), key) == 0) return true;
  return false;
}

}  // namespace

TEST(fx_regions_and_facts) {
  const Loaded l = load();
  // float luma = color.r * 0.25 + ...: color comes from the back buffer.
  const fx::Region* luma = at(l, 23);
  CHECK(luma != nullptr);
  if (luma) {
    CHECK(luma->kind == fx::Region::Kind::Init);
    CHECK(luma->lhs == "float luma =");
    CHECK(luma->prog.inputs.size() == 1);
    CHECK(luma->prog.inputs[0].name == "color");
    CHECK(luma->prog.inputs[0].type == Type::Float3);
    CHECK(luma->prog.inputs[0].lo == 0.0 && luma->prog.inputs[0].hi == 1.0);
    CHECK(luma->prog.inputs[0].grid == 255);
    CHECK(!luma->facts[0].assumed);
  }
  // float gate = luma * Strength + Plain: ui range, derived range, assumed default.
  const fx::Region* gate = at(l, 26);
  CHECK(gate != nullptr);
  if (gate) {
    CHECK(gate->prog.budget.kind == Budget::Kind::Exact);  // compared with 0.5
    bool strength = false, plain = false, lumaIn = false;
    for (size_t k = 0; k < gate->prog.inputs.size(); ++k) {
      const auto& d = gate->prog.inputs[k];
      if (d.name == "Strength") strength = d.lo == 0.0 && d.hi == 2.0 && gate->facts[k].source == "ui_min/ui_max";
      if (d.name == "Plain") plain = gate->facts[k].assumed;
      if (d.name == "luma") lumaIn = d.lo >= 0.0 && d.hi <= 1.0 && !gate->facts[k].assumed;
    }
    CHECK(strength);
    CHECK(plain);
    CHECK(lumaIn);
  }
  // uv is only used as a texture coordinate.
  const fx::Region* uv = at(l, 24);
  CHECK(uv != nullptr);
  if (uv) {
    CHECK(uv->prog.budget.kind == Budget::Kind::Texcoord);
    CHECK(uv->prog.inputs.size() == 1 && uv->prog.inputs[0].name == "texcoord");
    CHECK(uv->facts[0].source.rfind("TEXCOORD", 0) == 0);
  }
  // The pixel shader's result goes to the 8-bit back buffer without blending.
  const fx::Region* ret = at(l, 33);
  CHECK(ret != nullptr);
  if (ret) {
    CHECK(ret->kind == fx::Region::Kind::Return);
    CHECK(ret->prog.budget.kind == Budget::Kind::Color8);
    CHECK(ret->prog.budget.maxCodeDiff == 0);
  }
  // A texture fetch is an input named by its call text (macros inside it are fine).
  const fx::Region* fetch = at(l, 32);
  CHECK(fetch != nullptr);
  if (fetch) {
    bool found = false;
    for (size_t k = 0; k < fetch->prog.inputs.size(); ++k)
      if (fetch->facts[k].fetch)
        found = fetch->prog.inputs[k].name == "tex2D(BackBuffer, texcoord + BUFFER_RCP_WIDTH).xyz" &&
                fetch->prog.inputs[k].grid == 255;
    CHECK(found);
  }
  // Statements that cannot be regions, and why.
  CHECK(at(l, 29) != nullptr);  // SCALE: one value for every user, spelled out (2026-10-26; was "uses a macro")
  CHECK(skippedAt(l, 30, "depends on BUFFER_WIDTH/HEIGHT"));
  // A call of a small helper is seen through (2026-10-26; was "function call").
  bool call = false;
  for (const auto& r : l.regions)
    call = call || (r.line == 28 && toString(r.prog.target, r.prog.inputs) == "color * 0.5 + color * 0.5");
  CHECK(call);
  // Header function reached from the pixel shader, parameter range from its call site.
  bool helper = false;
  for (const auto& r : l.regions)
    if (fs::path(r.file).filename() == "sopt_test.fxh" && r.line == 4)
      helper = r.prog.inputs.size() == 1 && r.prog.inputs[0].hi == 1.0 && !r.facts[0].assumed;
  CHECK(helper);
}

TEST(fx_search_and_variants) {
  const Loaded l = load();
  const fx::Region* helper = nullptr;
  for (const auto& r : l.regions)
    if (fs::path(r.file).filename() == "sopt_test.fxh" && r.line == 4) helper = &r;
  CHECK(helper != nullptr);
  if (!helper) return;
  // c * 0.5 + c * 0.5 == c exactly.
  Options opt;
  opt.search.timeLimitSec = 5;
  opt.v1Points = 1u << 14;
  const RunResult res = optimize(helper->prog, opt);
  fx::RegionResult rr;
  rr.region = *helper;
  rr.targetCost = res.targetCost;
  for (const auto& a : res.accepted) {
    if (fx::compiledCost(a.expr, *opt.search.model) >= fx::compiledCost(helper->prog.target, *opt.search.model))
      continue;
    fx::Variant v;
    v.expr = a.expr;
    v.text = a.text;
    v.cost = a.cost;
    v.klass = a.klass;
    rr.variants.push_back(v);
  }
  CHECK(!rr.variants.empty());
  if (rr.variants.empty()) return;
  CHECK(rr.variants[0].text == "c");
  CHECK(rr.variants[0].klass == Klass::BitExact);

  const fs::path out = fs::temp_directory_path() / "sopt_test_fx_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  const auto files = fx::writeVariants({rr}, out, errors);
  CHECK(errors.empty());
  CHECK(files.size() == 1);
  std::ifstream f(out / "sopt_test.fxh");
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  CHECK(text.find("#ifndef SOPT_sopt_test_4\n#define SOPT_sopt_test_4 SOPT_GROUP") != std::string::npos);
  CHECK(text.find("#if SOPT_sopt_test_4 >= 1\n\tfloat3 r = c; // sopt: bit-exact") != std::string::npos);
  CHECK(text.find("#else\n\tfloat3 r = c * 0.5 + c * 0.5;\n#endif") != std::string::npos);
  // The effect, copied next to the changed header, parses with either switch value.
  fs::copy_file(kEffect, out / "sopt_test.fx", fs::copy_options::overwrite_existing, ec);
  for (const char* all : {"0", "1", "3"}) {
    fx::LoadOptions lo;
    lo.macros.emplace_back("SOPT_GROUP", all);
    std::string err;
    auto e = fx::loadEffect(out / "sopt_test.fx", lo, err);
    CHECK(e != nullptr);
    bool usesCopy = false;
    if (e)
      for (const auto& s : e->sourceFiles) usesCopy = usesCopy || fs::path(s).parent_path() == out;
    CHECK(usesCopy);
  }
  fs::remove_all(out, ec);
}

// The short list keeps the cheapest form for every GPU family still in use, with as few extra forms as possible.
TEST(fx_keep_family_best) {
  const auto& ps = fx::platforms();
  auto at = [&](const char* m) {
    size_t k = 0;
    while (k < ps.size() && std::string(ps[k].model) != m) ++k;
    return k;
  };
  const size_t amd = at("amd-rdna2"), nv = at("nvidia-ampere"), fermi = at("nvidia-fermi");
  CHECK(amd < ps.size() && nv < ps.size() && fermi < ps.size());
  const std::vector<int> target(ps.size(), 20);
  std::vector<std::vector<int>> costs(5, std::vector<int>(ps.size(), 12));
  costs[0][nv] = 8;                     // the chosen card's best, kept
  costs[1][amd] = 9;                    // better on AMD, not the best
  costs[2][amd] = costs[3][amd] = 8;    // the best on AMD, twice: one is enough
  costs[4][fermi] = 8;                  // only on a family nobody in the survey uses
  std::vector<bool> keep = {true, false, false, false, false};
  fx::keepFamilyBest(costs, target, keep);
  CHECK(keep[0] && !keep[1] && keep[2] && !keep[3]);
  CHECK(keep[4] == fx::shareSurvey().empty());
  // Dearer than the original there: not kept for it.
  keep = {true};
  fx::keepFamilyBest({costs[0]}, target, keep);
  std::vector<bool> none = {false};
  fx::keepFamilyBest({std::vector<int>(ps.size(), 21)}, target, none);
  CHECK(keep[0] && !none[0]);
}

TEST(fx_compiled_cost) {
  // Explicit mad is no gain over a * b + c (the compiler contracts it), nor are
  // modifiers and constructors.
  auto cost = [](const char* src) {
    ExprBuilder b;
    const uint32_t x = b.input(0), y = b.input(1), z = b.input(2);
    uint32_t r = 0;
    if (!std::strcmp(src, "x*y+z")) r = b.op(Op::Add, b.op(Op::Mul, x, y), z);
    if (!std::strcmp(src, "mad")) r = b.op(Op::Mad, x, y, z);
    if (!std::strcmp(src, "-x*y+z")) r = b.op(Op::Add, b.op(Op::Mul, b.op(Op::Neg, x), y), z);
    if (!std::strcmp(src, "clamp01")) r = b.op(Op::Clamp, b.op(Op::Mul, x, y), b.constant(0.0f), b.constant(1.0f));
    if (!std::strcmp(src, "mul")) r = b.op(Op::Mul, x, y);
    return fx::compiledCost(b.finish(r), defaultCostModel());
  };
  CHECK(cost("x*y+z") == cost("mad"));
  CHECK(cost("-x*y+z") == cost("mad"));
  CHECK(cost("clamp01") == cost("mul"));
}

// fxc and DXC write (x << k) +- x as imul; GCN 4's driver keeps the quarter-rate multiply (RX 580: 8.3 against 4.15).
TEST(fx_compiled_cost_shift_add) {
  auto cost = [](Op last, int other, int width, const char* model, bool glsl) {
    ExprBuilder b;
    const uint32_t x = b.input(0, Type::Uint), y = b.input(1, Type::Uint);
    const uint32_t s = b.op(Op::UShl, x, b.constantU(2));
    uint32_t r = b.op(last, s, other == 1 ? y : x);
    if (width == 2) r = b.op(Op::UXor, r, s);  // the shift is read twice
    return fx::compiledCost(b.finish(r), *costModelByName(model), {}, false, glsl);
  };
  const CostModel& g4 = costAmdGcn4();
  CHECK(cost(Op::UAdd, 0, 1, "amd-gcn4", false) == g4[Op::UMul]);
  CHECK(cost(Op::USub, 0, 1, "amd-gcn4", false) == g4[Op::UMul]);
  CHECK(cost(Op::UAdd, 0, 1, "amd-gcn4", true) == g4[Op::UShl] + g4[Op::UAdd]);   // GLSL keeps the shift
  CHECK(cost(Op::UAdd, 1, 1, "amd-gcn4", false) == g4[Op::UShl] + g4[Op::UAdd]);  // another value added
  CHECK(cost(Op::UAdd, 0, 2, "amd-gcn4", false) == g4[Op::UShl] + g4[Op::UMul] + g4[Op::UXor]);
  CHECK(cost(Op::UAdd, 0, 1, "amd-gcn5", false) < g4[Op::UMul]);  // v_lshl_add_u32
}

TEST(fx_user_ranges) {
  double lo = 0, hi = 0;
  CHECK(fx::parseRange("[0, 0.5]", lo, hi) && lo == 0.0 && hi == 0.5);
  CHECK(fx::parseRange("2 -1", lo, hi) && lo == -1.0 && hi == 2.0);
  CHECK(!fx::parseRange("[0, x]", lo, hi));

  const fs::path file = fs::temp_directory_path() / "sopt_test_facts.txt";
  {
    std::ofstream f(file);
    f << "# comment\nsopt_test.fx global Plain = [0.25, 0.75]  # user\n\n";
  }
  fx::UserRanges user;
  std::string err;
  CHECK(fx::readUserRanges(file, user, err));
  CHECK(user.count("sopt_test.fx global Plain") == 1);
  fs::remove(file);

  // gate = luma * Strength + Plain: Plain had no fact, now the user's range.
  fx::LoadOptions lo2;
  auto e = fx::loadEffect(kEffect, lo2, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  ro.userRanges = &user;
  fx::SkipCount sk;
  bool found = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, ro, sk))
    if (r.line == 26 && fs::path(r.file).filename() == "sopt_test.fx")
      for (size_t k = 0; k < r.prog.inputs.size(); ++k)
        if (r.prog.inputs[k].name == "Plain")
          found = r.prog.inputs[k].lo == 0.25 && r.prog.inputs[k].hi == 0.75 && !r.facts[k].assumed &&
                  r.facts[k].key == "sopt_test.fx global Plain";
  CHECK(found);
}

TEST(fx_semantic_ranges) {
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_semantics.fx", lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  fx::SkipCount sk;
  auto input = [&](uint32_t line, const std::string& name) -> std::pair<InputDecl, fx::Fact> {
    for (const auto& r : fx::extractRegions(*e, nullptr, noLikely(), sk))
      if (r.line == line)
        for (size_t k = 0; k < r.prog.inputs.size(); ++k)
          if (r.prog.inputs[k].name == name) return {r.prog.inputs[k], r.facts[k]};
    return {};
  };
  // Struct member with TEXCOORD0: the convention, [0, 1].
  auto [a, fa] = input(23, "i.uv");
  CHECK(a.lo == 0.0 && a.hi == 1.0 && !fa.assumed && fa.source == "TEXCOORD semantic (convention)");
  // COLOR0: no fact, but [0, 1] is suggested.
  auto [t, ft] = input(24, "i.tint.xyz");
  CHECK(ft.assumed && ft.suggestLo == 0.0 && ft.suggestHi == 1.0);
  CHECK(ft.suggestWhy.find("COLOR") != std::string::npos);
  // The vertex shader adds a uniform without a range: its output is unknown, and no convention
  // applies to a value computed from a uniform (2026-11-13); SV_Position is in pixels.
  auto [b, fb] = input(36, "uv");
  CHECK(fb.assumed && fb.source != "TEXCOORD semantic (convention)");
  auto [p, fp] = input(37, "vpos.x");
  CHECK(p.lo == 0.0 && p.hi == 7680.0 && !fp.assumed);
}

TEST(fx_macro_inputs) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_macros.fx";
  fx::LoadOptions lo;
  std::string err;
  auto plain = fx::loadEffect(path, lo, err);
  CHECK(plain != nullptr);
  if (!plain) return;
  // Both definitions are user-changeable (#ifndef) and numeric; FIXED is not.
  const auto sym = fx::symbolicMacros(path, lo, *plain);
  CHECK(sym.count("TEST_FAR") == 1 && sym.count("TEST_MODE") == 1 && sym.count("FIXED") == 0);
  lo.symbolic = sym;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  sk.keepDetails = true;
  bool found = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (r.line != 23) continue;
    for (size_t k = 0; k < r.prog.inputs.size(); ++k)
      if (r.prog.inputs[k].name == "TEST_FAR")
        found = r.prog.inputs[k].compileTime && r.facts[k].key == "macro global TEST_FAR" &&
                r.facts[k].suggestHi == 2000.0;
    // TEST_FAR - 1.0 is folded by the compiler: only the fma (mul + sub) and div cost.
    const CostModel& m = defaultCostModel();
    CHECK(dagCost(r.prog.target, m, r.prog.inputs) == uint32_t(m[Op::Mul] + m.fusedAdd + m[Op::Div]));
  }
  CHECK(found);
  // #if still uses the value (the region exists); FIXED has one value for every user: spelled out (2026-10-26).
  bool fixed = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk))
    fixed = fixed || (r.line == 25 && toString(r.prog.target, r.prog.inputs) == "d * 3.0 + 1.0");
  CHECK(fixed);
  // A macro defined inside #if depends on a setting: spelled out under the definition's condition; the include guard
  // does not count. Function-like macros are expanded, one that is a texture fetch is an input (2026-10-26).
  auto f = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_fixedmacro.fx", fx::LoadOptions(), err);
  CHECK(f != nullptr);
  if (!f) return;
  fx::SkipCount sf;
  sf.keepDetails = true;
  // A macro followed by .x, and a statement with a // comment inside it (2026-10-27).
  bool lit = false, cond = false, fn = false, condFn = false, fetch = false, win = false, member = false, comment = false,
       redefined = false, chain = false;
  for (const auto& r : fx::extractRegions(*f, nullptr, fx::RegionOptions(), sf)) {
    win = win || (r.line == 22 && !r.removed.empty() && r.guard == "(SETTING)");  // b inlined: COND's condition
    if (!r.removed.empty()) continue;
    const std::string t = toString(r.prog.target, r.prog.inputs);
    lit = lit || (r.line == 20 && t.find("0.75") != std::string::npos && r.guard.empty());
    cond = cond || (r.line == 21 && t.find("0.5") != std::string::npos && r.guard == "(SETTING)");
    fn = fn || (r.line == 34 && t.find("max(") != std::string::npos && r.guard.empty());
    condFn = condFn || (r.line == 35 && t.find("0.5") != std::string::npos && r.guard == "(SETTING)");
    for (const auto& d : r.prog.inputs) fetch = fetch || (r.line == 36 && d.name == "getColor(p.yx).y");
    member = member || (r.line == 43 && t.find("0.25") != std::string::npos);
    comment = comment || (r.line == 44 && t.find("0.75") != std::string::npos);
    // Defined outside #if and again inside one with other text: spelled out where the other is not in effect; a
    // macro that is a fetch macro is a fetch (SMAA, 2026-10-27).
    if (r.line == 60) {
      redefined = t.find("3.0") != std::string::npos && r.guard == "!((defined(FM_ALT)))";
      for (const auto& d : r.prog.inputs) chain = chain || d.name == "FETCH2(FmSamp, p.yx).y";
    }
  }
  CHECK(lit && cond && fn && condFn && fetch);
  CHECK(member && comment);
  CHECK(redefined && chain);
  CHECK(win);
  for (const auto& d : sf.details)
    if (d.find("uses a macro") != std::string::npos) std::printf("  %s\n", d.c_str());
}

TEST(fx_buffer_inputs) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_buffer.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffectBufferSymbolic(path, lo, err);
  CHECK(e != nullptr && e->bufferSymbolic);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  // The texture size line needs constants: it keeps the numbers. The static consts become
  // named expressions (each use parses the initializer again).
  CHECK(lo.symbolicExclude.size() == 1 && lo.namedExpressions);
  lo.width = fx::kAltWidth;
  lo.height = fx::kAltHeight;
  auto alt = fx::loadEffect(path, lo, err);
  CHECK(alt != nullptr);
  fx::SkipCount sk;
  sk.keepDetails = true;
  const auto regions = fx::extractRegions(*e, alt.get(), fx::RegionOptions(), sk);
  auto region = [&](uint32_t line) -> const fx::Region* {
    for (const auto& r : regions)
      if (r.line == line && r.removed.empty()) return &r;
    return nullptr;
  };
  auto skipped = [&](uint32_t line, const std::string& why) {
    const std::string key = "sopt_buffer.fx:" + std::to_string(line) + ": " + why;
    for (const auto& d : sk.details)
      if (d.find(key) != std::string::npos) return true;
    return false;
  };
  // SCREEN_SIZE and PIXEL_SIZE expand to the symbolic sizes, kPixel and kAspect are named
  // expressions of them: compile-time inputs with a fact.
  for (uint32_t line : {17u, 18u, 20u, 21u}) {
    const fx::Region* r = region(line);
    CHECK(r != nullptr);
    if (!r) continue;
    int sizes = 0;
    for (size_t k = 0; k < r->prog.inputs.size(); ++k) {
      const auto& d = r->prog.inputs[k];
      if (d.name != "BUFFER_WIDTH" && d.name != "BUFFER_HEIGHT") continue;
      ++sizes;
      CHECK(d.compileTime && d.lo == 1.0 && d.hi == 7680.0 && !r->facts[k].assumed);
      CHECK(d.value == (d.name == "BUFFER_WIDTH" ? 1920.0 : 1080.0));
    }
    CHECK(sizes == 2);
  }
  // BUFFER_WIDTH / 3 is an integer division: not float arithmetic, skipped.
  CHECK(region(19) == nullptr && skipped(19, "non-float arithmetic"));
  // Baked sizes: kAspect = H / W is 0.5625 at 1920x1080 and at 2560x1440; the 32:9 second
  // parse sees that the region depends on the aspect ratio.
  fx::LoadOptions plain;
  auto p1 = fx::loadEffect(path, plain, err);
  plain.width = fx::kAltWidth;
  plain.height = fx::kAltHeight;
  auto p2 = fx::loadEffect(path, plain, err);
  CHECK(p1 != nullptr && p2 != nullptr);
  if (!p1 || !p2) return;
  fx::SkipCount sk2;
  sk2.keepDetails = true;
  bool aspectRegion = false;
  for (const auto& r : fx::extractRegions(*p1, p2.get(), fx::RegionOptions(), sk2))
    aspectRegion = aspectRegion || (r.line == 21 && r.removed.empty());
  bool aspectSkipped = false;
  for (const auto& d : sk2.details)
    aspectSkipped = aspectSkipped || d.find("sopt_buffer.fx:21: depends on BUFFER_WIDTH/HEIGHT") != std::string::npos;
  CHECK(!aspectRegion && aspectSkipped);
}

TEST(fx_chain_windows) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_chain.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  auto window = [&](uint32_t line, std::vector<uint32_t> removed) -> const fx::Region* {
    for (const auto& r : regions) {
      if (r.line != line || r.removed.size() != removed.size()) continue;
      bool same = true;
      for (size_t k = 0; k < removed.size(); ++k) same = same && r.removed[k].first == removed[k];
      if (same) return &r;
    }
    return nullptr;
  };
  // d = d * 2.0 + 1.0 with d = 1.0 - d (inside #if TEST_REV) inlined.
  const fx::Region* rev = window(27, {25});
  CHECK(rev != nullptr);
  if (rev) {
    CHECK(rev->guard == "(TEST_REV)");
    CHECK(toString(rev->prog.target, rev->prog.inputs) == "1.0 + (1.0 - d) * 2.0");
  }
  // ... and the definition from the fetch: the untaken #if TEST_LOG is in between.
  const fx::Region* full = window(27, {20, 25});
  CHECK(full != nullptr);
  if (full) {
    CHECK(full->guard == "!(TEST_LOG) && (TEST_REV)");
    CHECK(full->lhs == "float d =");  // from the declaration: the variant declares d
  }
  if (rev) CHECK(rev->lhs == "d =");
  // y reads the intermediate d: no chain into d = d * d.
  CHECK(window(29, {27}) == nullptr);
  // Plain chain without directives, up to 3 statements before the root.
  const fx::Region* e3 = window(33, {30, 31, 32});
  CHECK(e3 != nullptr);
  if (e3) {
    CHECK(e3->guard.empty());
    CHECK(e3->lhs == "float e =");
    CHECK(toString(e3->prog.target, e3->prog.inputs) == "(uv.y * 0.5 + 0.25) * (uv.y * 0.5 + 0.25)");
  }
  if (!rev || !e3) return;

  // Variants apply only under the guard; the effect parses with either TEST_REV.
  fx::RegionResult rr;
  rr.region = *rev;
  rr.targetCost = 10;
  fx::Variant v;
  v.text = "3.0 - 2.0 * d";
  v.cost = 5;
  rr.variants.push_back(v);
  fx::RegionResult re;  // chain from a declaration
  re.region = *e3;
  re.targetCost = 10;
  v.text = "uv.y * uv.y";
  re.variants.push_back(v);
  const fs::path out = fs::temp_directory_path() / "sopt_test_fx_chain";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  const auto files = fx::writeVariants({rr, re}, out, errors);
  CHECK(errors.empty() && files.size() == 1);
  std::ifstream f(out / "sopt_chain.fx");
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  CHECK(text.find("#if SOPT_sopt_chain_25_27 < 1 || !((TEST_REV))\n\td = 1.0 - d;\n#endif") != std::string::npos);
  CHECK(text.find("#if SOPT_sopt_chain_25_27 >= 1 && (TEST_REV)\n\td = 3.0 - 2.0 * d;") != std::string::npos);
  CHECK(text.find("\tfloat e = uv.y * uv.y;") != std::string::npos);
  for (const char* rev : {"0", "1"}) {
    fx::LoadOptions o;
    o.macros = {{"SOPT_GROUP", "1"}, {"TEST_REV", rev}};
    std::string err2;
    CHECK(fx::loadEffect(out / "sopt_chain.fx", o, err2) != nullptr);
  }
  fs::remove_all(out, ec);
}

TEST(fx_vendor_auto) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_chain.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const fx::Region* reg = nullptr;
  auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  for (const auto& r : regions)
    if (r.line == 27 && r.removed.empty()) reg = &r;
  CHECK(reg != nullptr);
  if (!reg) return;
  // Variant 1 is fastest on NVIDIA, variant 2 on AMD, variant 3 is less accurate.
  fx::RegionResult rr;
  rr.region = *reg;
  rr.targetCost = 10;
  rr.targetAmd = 3;
  rr.targetNv = 4;
  const char* texts[] = {"mad(d, 2.0, 1.0)", "d + d + 1.0", "d * 2.0"};
  const int amd[] = {3, 2, 1}, nv[] = {2, 4, 1};
  for (int k = 0; k < 3; ++k) {
    fx::Variant v;
    v.text = texts[k];
    v.cost = 5;
    v.amd = amd[k];
    v.nv = nv[k];
    v.klass = k == 2 ? Klass::LessAccurate : Klass::Within;
    rr.variants.push_back(v);
  }
  CHECK(fx::vendorPick(rr, fx::Vendor::Amd) == 2 && fx::vendorPick(rr, fx::Vendor::Nv) == 1);
  {
    // A variant with problem inputs is never picked.
    fx::RegionResult marked = rr;
    marked.variants[1].problems = "fails at d = 0.5 (NaN/inf at some)";
    CHECK(fx::vendorPick(marked, fx::Vendor::Amd) == 0 && fx::vendorPick(marked, fx::Vendor::Nv) == 1);
  }
  const fs::path out = fs::temp_directory_path() / "sopt_test_fx_vendor";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  CHECK(fx::writeVariants({rr}, out, errors).size() == 1);
  std::ifstream f(out / "sopt_chain.fx");
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  CHECK(text.find("#if SOPT_AUTO && __VENDOR__ == 0x1002\n#define SOPT_sopt_chain_27 2\n"
                  "#elif SOPT_AUTO && __VENDOR__ == 0x10DE\n#define SOPT_sopt_chain_27 1\n#else\n"
                  "#define SOPT_sopt_chain_27 SOPT_GROUP") != std::string::npos);
  for (const char* vendor : {"0x1002", "0x10DE", "0x8086"})
    for (const char* autoOn : {"0", "1"}) {
      fx::LoadOptions o;
      o.macros = {{"__VENDOR__", vendor}, {"SOPT_AUTO", autoOn}};
      std::string err2;
      CHECK(fx::loadEffect(out / "sopt_chain.fx", o, err2) != nullptr);
    }
  fs::remove_all(out, ec);

  // Per API: fxc already compiles variant 2 to the original's code, so on DX9-DX12 AMD
  // gets the original, on Vulkan/OpenGL variant 2.
  rr.targetDxbc = 5;
  rr.variants[1].dxbc = 5;
  rr.variants[1].dxbcSame = true;
  CHECK(fx::vendorPick(rr, fx::Vendor::Amd, true) == 0 && fx::vendorPick(rr, fx::Vendor::Amd, false) == 2);
  CHECK(fx::writeVariants({rr}, out, errors).size() == 1);
  std::ifstream f2(out / "sopt_chain.fx");
  std::stringstream ss2;
  ss2 << f2.rdbuf();
  CHECK(ss2.str().find("#if SOPT_AUTO && __VENDOR__ == 0x1002 && __RENDERER__ < 0x10000\n#define SOPT_sopt_chain_27 0\n"
                       "#elif SOPT_AUTO && __VENDOR__ == 0x1002\n#define SOPT_sopt_chain_27 2\n") != std::string::npos);
  for (const char* renderer : {"0xb000", "0x20000"}) {
    fx::LoadOptions o;
    o.macros = {{"__VENDOR__", "0x1002"}, {"__RENDERER__", renderer}, {"SOPT_AUTO", "1"}};
    std::string err2;
    CHECK(fx::loadEffect(out / "sopt_chain.fx", o, err2) != nullptr);
  }
  fs::remove_all(out, ec);
}

TEST(fx_constant_array_range) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_array.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool found = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (r.line != 12) continue;
    for (const auto& d : r.prog.inputs)
      if (d.name == "uv.x") {
        found = true;
        CHECK(d.lo <= 0.0 && d.hi >= 1.0);  // all four corners, not only corners[0]
      }
  }
  CHECK(found);
}

TEST(fx_modern_fetch_syntax) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_fetch.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  fx::SkipCount sk;
  std::vector<std::string> names;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk))
    for (size_t k = 0; k < r.prog.inputs.size(); ++k)
      if (r.facts[k].fetch) names.push_back(r.prog.inputs[k].name);
  auto has = [&](const std::string& n) { return std::find(names.begin(), names.end(), n) != names.end(); };
  CHECK(has("tex2D(BackBuffer, uv, int2(1, 0)).x"));
  CHECK(has("tex2Dlod(BackBuffer, float4(uv, 0, 0), int2(0, 1)).x"));
  CHECK(has("tex2DgatherG(BackBuffer, uv).xy"));
  for (const auto& n : names) CHECK(n.find("offset") == std::string::npos && n.find("gather(") == std::string::npos);
}

TEST(fx_windows_include_names) {
  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_backslash.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(path, lo, err);
  CHECK(e != nullptr);
  if (!e) std::printf("  %s\n", err.c_str());
}

// Back buffer formats (owner, 2026-09-30): an scRGB extraction gives back buffer inputs
// [-0.5, 125] (derived values follow), and a variant with a format guard applies only
// under it, the statements it inlines coming back where the original is used.
TEST(fx_back_buffer_formats) {
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(kEffect, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  fx::RegionOptions hdr;
  hdr.hdrBackBuffer = true;
  const auto regions = fx::extractRegions(*e, nullptr, hdr, sk);
  bool fetchHdr = false, derivedHdr = false, ret = false;
  for (const auto& r : regions) {
    if (fs::path(r.file).filename() != "sopt_test.fx") continue;
    for (size_t k = 0; k < r.prog.inputs.size(); ++k) {
      const auto& d = r.prog.inputs[k];
      if (r.line == 32 && r.facts[k].fetch) fetchHdr = d.lo == fx::kScRgbLo && d.hi == fx::kScRgbHi && d.grid == 0;
      if (r.line == 23 && d.name == "color") derivedHdr = d.lo == fx::kScRgbLo && d.hi == fx::kScRgbHi;
    }
    if (r.kind == fx::Region::Kind::Return) ret = r.budgetReason.find("back buffer") != std::string::npos;
  }
  CHECK(fetchHdr);
  CHECK(derivedHdr);
  CHECK(ret);  // the pixel shader writes the back buffer

  const fs::path path = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_chain.fx";
  auto c = fx::loadEffect(path, lo, err);
  CHECK(c != nullptr);
  if (!c) return;
  const auto chain = fx::extractRegions(*c, nullptr, fx::RegionOptions(), sk);
  const fx::Region* e3 = nullptr;
  for (const auto& r : chain)
    if (r.line == 33 && r.removed.size() == 3) e3 = &r;
  CHECK(e3 != nullptr);
  if (!e3) return;
  fx::RegionResult rr;
  rr.region = *e3;
  rr.targetCost = 10;
  fx::Variant v;
  v.text = "uv.y * uv.y";
  v.cost = 5;
  v.formatGuard = "BUFFER_COLOR_SPACE <= 1";
  rr.variants.push_back(v);
  const fs::path out = fs::temp_directory_path() / "sopt_test_fx_formats";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  CHECK(fx::writeVariants({rr}, out, errors).size() == 1);
  std::ifstream f(out / "sopt_chain.fx");
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  CHECK(text.find("#if SOPT_sopt_chain_30_33 >= 1 && (BUFFER_COLOR_SPACE <= 1)\n") != std::string::npos);
  CHECK(text.find("#if !((SOPT_sopt_chain_30_33 >= 1 && (BUFFER_COLOR_SPACE <= 1)))\n") != std::string::npos);
  for (const char* space : {"1", "2"}) {
    fx::LoadOptions o;
    o.macros = {{"SOPT_GROUP", "1"}, {"BUFFER_COLOR_SPACE", space}};
    std::string err2;
    CHECK(fx::loadEffect(out / "sopt_chain.fx", o, err2) != nullptr);
  }
  fs::remove_all(out, ec);
}

TEST(fx_hlsl) {
  // Plain HLSL: cbuffer members are uniforms, texture methods are fetches (leaves in
  // their own syntax), facts for a texture apply to every read of it.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_hlsl.hlsl";
  fx::LoadOptions lo;
  lo.hlsl = true;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  CHECK(e->hlsl);
  CHECK((fx::unrangedTextures(*e) == std::vector<std::string>{"gColor", "gDepth"}));
  auto regionAt = [](const std::vector<fx::Region>& rs, uint32_t line) -> const fx::Region* {
    for (const auto& r : rs)
      if (r.line == line && r.removed.empty()) return &r;
    return nullptr;
  };
  auto inputIndex = [](const fx::Region& r, const std::string& name) {
    for (size_t k = 0; k < r.prog.inputs.size(); ++k)
      if (r.prog.inputs[k].name == name) return int(k);
    return -1;
  };
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, noLikely(), sk);
  const fx::Region* c = regionAt(regions, 15);
  CHECK(c != nullptr);
  if (c) {
    CHECK(c->hlsl);
    const int k = inputIndex(*c, "gColor.Sample(gLinear, uv).xyz");
    CHECK(k >= 0);
    if (k >= 0) {
      CHECK(c->facts[k].fetch && c->facts[k].assumed);
      CHECK(c->facts[k].key == "sopt_hlsl.hlsl texture gColor");
    }
  }
  const fx::Region* w = regionAt(regions, 19);
  CHECK(w != nullptr);
  if (w) {
    const int k = inputIndex(*w, "gContrast");
    CHECK(k >= 0 && w->facts[k].key == "sopt_hlsl.hlsl global gContrast");
  }

  // The texture's range reaches s = gColor.Sample(...).rgb.
  fx::UserRanges user;
  user["sopt_hlsl.hlsl texture gColor"] = {0.0, 1.0};
  fx::RegionOptions ro;
  ro.userRanges = &user;
  fx::SkipCount sk2;
  const auto ranged = fx::extractRegions(*e, nullptr, ro, sk2);
  const fx::Region* w2 = regionAt(ranged, 19);
  CHECK(w2 != nullptr);
  if (w2) {
    const int k = inputIndex(*w2, "s");
    CHECK(k >= 0 && w2->prog.inputs[k].lo == 0.0 && w2->prog.inputs[k].hi == 1.0 && !w2->facts[k].assumed);
  }

  // A variant file of the HLSL source parses as HLSL with either switch value.
  const fx::Region* r = regionAt(ranged, 20);
  CHECK(r != nullptr);
  if (!r) return;
  fx::RegionResult rr;
  rr.region = *r;
  ExprBuilder b;
  fx::Variant v;
  v.expr = b.finish(b.input(0));
  v.text = "n";
  v.cost = 0;
  v.klass = Klass::BitExact;
  rr.variants.push_back(v);
  const fs::path out = fs::temp_directory_path() / "sopt_test_hlsl_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  const auto files = fx::writeVariants({rr}, out, errors);
  CHECK(errors.empty() && files.size() == 1);
  std::ifstream f(out / "sopt_hlsl.hlsl");
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(ss.str().find("float3 r = n; // sopt: bit-exact") != std::string::npos);
  CHECK(ss.str().find("__VENDOR__") == std::string::npos);
  for (const char* all : {"0", "1"}) {
    fx::LoadOptions lv = lo;
    lv.macros.emplace_back("SOPT_GROUP", all);
    CHECK(fx::loadEffect(out / "sopt_hlsl.hlsl", lv, err) != nullptr);
  }
  fs::remove_all(out, ec);
}

namespace {

const fx::Region* regionOn(const std::vector<fx::Region>& rs, uint32_t line, bool window = false) {
  for (const auto& r : rs)
    if (r.line == line && r.removed.empty() != window) return &r;
  return nullptr;
}

int inputNamed(const fx::Region& r, const std::string& name) {
  for (size_t k = 0; k < r.prog.inputs.size(); ++k)
    if (r.prog.inputs[k].name == name) return int(k);
  return -1;
}

// Writes one variant (the region's own value) for each region and checks that the
// variant file loads with SOPT_GROUP 0 and 1.
void checkVariantFile(const std::vector<const fx::Region*>& regions, const fs::path& file, const fx::LoadOptions& lo,
                      const std::string& expect) {
  std::vector<fx::RegionResult> results;
  for (const fx::Region* r : regions) {
    fx::RegionResult rr;
    rr.region = *r;
    fx::Variant v;
    v.expr = r->prog.target;
    v.text = toString(r->prog.target, r->prog.inputs);
    v.cost = 1;
    v.klass = Klass::BitExact;
    rr.variants.push_back(v);
    results.push_back(rr);
  }
  const fs::path out = fs::temp_directory_path() / "sopt_test_compute_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  const auto files = fx::writeVariants(results, out, errors);
  CHECK(errors.empty() && files.size() == 1);
  std::ifstream f(out / file.filename());
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(ss.str().find(expect) != std::string::npos);
  for (const char* all : {"0", "1"}) {
    fx::LoadOptions lv = lo;
    lv.macros.emplace_back("SOPT_GROUP", all);
    std::string err;
    CHECK(fx::loadEffect(out / file.filename(), lv, err) != nullptr);
  }
  fs::remove_all(out, ec);
}

}  // namespace

TEST(fx_compute) {
  // ReShade FX compute shaders: thread IDs are float inputs (converted from uint) with ranges
  // from their semantic and the pass's group size, tex2Dstore's value is a region with the
  // storage texture's budget, groupshared reads take a user range by variable.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_compute.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  CHECK((fx::groupsharedVariables(*e) == std::vector<std::string>{"tile"}));
  fx::UserRanges user;
  user["sopt_compute.fx groupshared tile"] = {0.0, 1.0};
  fx::RegionOptions ro;
  ro.userRanges = &user;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const fx::Region* uv = regionOn(regions, 16);
  CHECK(uv != nullptr);
  if (uv) {
    const int k = inputNamed(*uv, "float2(id.xy)");
    CHECK(k >= 0 && uv->prog.inputs[k].lo == 0.0 && uv->prog.inputs[k].hi == 7680.0 && uv->prog.inputs[k].grid == 1);
  }
  const fx::Region* g = regionOn(regions, 17);
  CHECK(g != nullptr);
  if (g) {
    const int k = inputNamed(*g, "float2(tid.xy)");
    CHECK(k >= 0 && g->prog.inputs[k].hi == 7.0);  // CSMain<8, 8>
  }
  const fx::Region* w = regionOn(regions, 23);
  CHECK(w != nullptr);
  if (w) {
    CHECK(w->kind == fx::Region::Kind::Write && w->lhs == "tex2Dstore(StOut, id.xy," && w->rhs == ")");
    CHECK(w->prog.budget.kind == Budget::Kind::Color8);  // RGBA8 storage
  }
  const fx::Region* f = regionOn(regions, 24);
  CHECK(f != nullptr);
  if (f) {
    CHECK(f->prog.budget.kind == Budget::Kind::Rel);  // RGBA16F storage
    const int k = inputNamed(*f, "n");
    CHECK(k >= 0 && f->prog.inputs[k].lo == 0.0 && f->prog.inputs[k].hi == 1.0 && !f->facts[k].assumed);
  }
  if (uv && w) checkVariantFile({uv, w}, file, lo, "tex2Dstore(StOut, id.xy, float4(");
}

TEST(fx_hlsl_compute) {
  // Plain HLSL compute shader: [numthreads] makes the entry a compute shader; RW texture
  // writes are regions (a float2 element's value without the parser's widening), compound
  // writes read the element first; Name[index] reads are fetch inputs keyed by the resource.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_compute.hlsl";
  fx::LoadOptions lo;
  lo.hlsl = true;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  CHECK((fx::unrangedTextures(*e) ==
         std::vector<std::string>{"Depth", "Input", "Motion", "Offsets", "Output", "Sums", "Weights"}));
  CHECK(fx::textureFactKey(*e, "Weights") == "sopt_compute.hlsl buffer Weights");
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* in = regionOn(regions, 40);
  CHECK(in != nullptr);
  if (in) {
    const int k = inputNamed(*in, "Input[id.xy]");
    CHECK(k >= 0 && in->facts[k].fetch && in->facts[k].key == "sopt_compute.hlsl texture Input");
  }
  const fx::Region* m = regionOn(regions, 41);
  CHECK(m != nullptr);
  if (m) {
    const int k = inputNamed(*m, "Weights[gi].xy");
    CHECK(k >= 0 && m->facts[k].key == "sopt_compute.hlsl buffer Weights");
  }
  const fx::Region* o = regionOn(regions, 51);
  CHECK(o != nullptr && o->kind == fx::Region::Kind::Write && o->lhs == "Output[id.xy] =" && o->rhs.empty());
  const fx::Region* mo = regionOn(regions, 52);
  CHECK(mo != nullptr);
  if (mo) CHECK(toString(mo->prog.target, mo->prog.inputs) == "off * 2.0 + off * d");
  const fx::Region* c = regionOn(regions, 56, true);
  CHECK(c != nullptr);
  if (c) CHECK(inputNamed(*c, "Output[id.xy]") >= 0 && inputNamed(*c, "float(gid.x)") >= 0);
  // old = Motion[id.xy] is not inlined past the write to Motion.
  CHECK(regionOn(regions, 59) != nullptr && regionOn(regions, 59, true) == nullptr);
  if (o && mo && c) checkVariantFile({o, mo, c}, file, lo, "Motion[id.xy] = off * 2.0 + off * d; // sopt");
}

TEST(fx_found_markdown) {
  // sopt-found.md: the inputs as the shader reads them (no in1, in2 aliases), one table row each.
  const Loaded l = load();
  const fx::Region* r = at(l, 23);
  CHECK(r != nullptr && !r->prog.inputs.empty());
  if (!r || r->prog.inputs.empty()) return;
  fx::RegionResult rr;
  rr.region = *r;
  rr.region.prog.inputs[0].name = "tex2D(s, uv).r";
  rr.region.prog.inputs[0].lo = -1.0f;
  rr.region.prog.inputs[0].hi = 1.0f;
  rr.targetCost = 20;
  fx::Variant v;
  v.expr = r->prog.target;
  v.cost = 10;
  v.klass = Klass::Within;
  rr.variants.push_back(v);
  const std::string md = fx::foundRewrites({rr});
  CHECK(md.find("| input | type | range |") != std::string::npos);
  CHECK(md.find("| `tex2D(s, uv).r` | ") != std::string::npos);
  CHECK(md.find(" | [-1, 1] |") != std::string::npos);
  CHECK(md.find("in1") == std::string::npos);
  CHECK(md.find("```hlsl\n") != std::string::npos && md.find(": cost 20 → 10, ") != std::string::npos);
}

TEST(fx_register_counts) {
  // Register counts go into the report (columns with the change) and, where they change,
  // the variant comment.
  const Loaded l = load();
  const fx::Region* r = at(l, 23);
  CHECK(r != nullptr);
  if (!r) return;
  fx::RegionResult rr;
  rr.region = *r;
  rr.targetCost = 20;
  rr.targetAmd = 7;
  rr.targetAmdVgprs = 10;
  rr.targetAmdSgprs = 6;
  rr.targetNv = 9;
  rr.targetNvRegs = 12;
  fx::Variant v;
  v.expr = r->prog.target;
  v.text = "color.r";
  v.cost = 10;
  v.klass = Klass::Within;
  v.amd = 5;
  v.amdVgprs = 12;
  v.amdSgprs = 6;
  v.nv = 8;
  v.nvRegs = 12;
  rr.variants.push_back(v);
  fx::ReportInfo info;
  info.amd = info.nv = true;
  const std::string md = fx::markdownReport({rr}, info);
  CHECK(md.find("amd 7 (10 vgpr, 6 sgpr), nv 9 (12 regs)") != std::string::npos);
  CHECK(md.find("| amd | amd vgpr | nv | nv regs |") != std::string::npos);
  CHECK(md.find("| 5 (-29%) | 12 (+2) | 8 (-11%) | 12 |") != std::string::npos);

  const fs::path out = fs::temp_directory_path() / "sopt_test_regs_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  fx::writeVariants({rr}, out, errors);
  std::ifstream f(out / "sopt_test.fx");
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(ss.str().find("amd 7 -> 5, nv 9 -> 8, vgpr 10 -> 12") != std::string::npos);
  CHECK(ss.str().find("nv regs") == std::string::npos);  // unchanged: not mentioned
  fs::remove_all(out, ec);

  // A variant kept only for fewer registers (owner, 2026-10-04): labeled, never SOPT_AUTO.
  fx::RegionResult rg = rr;
  fx::Variant& w = rg.variants[0];
  w.amd = 7;
  w.amdVgprs = 8;
  w.nv = 9;
  w.nvRegs = 12;
  w.fewerRegisters = w.notFaster = true;
  CHECK(fx::vendorPick(rg, fx::Vendor::Amd) == 0 && fx::vendorPick(rg, fx::Vendor::Nv) == 0);
  fs::remove_all(out, ec);
  fx::writeVariants({rg}, out, errors);
  std::ifstream g(out / "sopt_test.fx");
  std::stringstream gs;
  gs << g.rdbuf();
  CHECK(gs.str().find("within budget, fewer registers (not faster)") != std::string::npos);
  CHECK(gs.str().find("vgpr 10 -> 8") != std::string::npos);
  fs::remove_all(out, ec);
}

TEST(fx_precise_and_too_exact) {
  // A region that writes or feeds a precise variable is judged against float math only (no
  // exact rule): the add-round (x + C) - C must not become x there.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_precise.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  auto at = [&](uint32_t line) -> const fx::Region* {
    for (const auto& r : regions)
      if (r.line == line && r.removed.empty()) return &r;
    return nullptr;
  };
  const fx::Region* r = at(12);  // precise float r = ...
  const fx::Region* t = at(13);  // float t = ..., feeds precise s
  const fx::Region* q = at(15);  // not precise
  CHECK(r && t && q);
  if (!r || !t || !q) return;
  CHECK(!r->prog.budget.vsExact && r->budgetReason.find("precise") != std::string::npos);
  CHECK(!t->prog.budget.vsExact && !r->prog.budget.errorScale && !t->prog.budget.errorScale);
  CHECK(q->prog.budget.vsExact && q->prog.budget.errorScale);

  // A too-exact variant is switched by SOPT_TOO_EXACT and never picked by SOPT_AUTO.
  fx::RegionResult rr;
  rr.region = *q;
  rr.targetCost = 20;
  rr.targetAmd = 5;
  fx::Variant v;
  v.expr = q->prog.target;
  v.text = "uv.x * Amount";
  v.cost = 4;
  v.klass = Klass::Accurate;
  v.amd = 1;
  rr.variants.push_back(v);
  CHECK(fx::vendorPick(rr, fx::Vendor::Amd) == 0);
  const fs::path out = fs::temp_directory_path() / "sopt_test_tooexact_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  fx::writeVariants({rr}, out, errors);
  std::ifstream f(out / "sopt_precise.fx");
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  CHECK(text.find("#define SOPT_TOO_EXACT 1") != std::string::npos);
  CHECK(text.find(">= 1 && SOPT_TOO_EXACT") != std::string::npos);
  CHECK(text.find("// sopt: too exact") != std::string::npos);
  for (const char* te : {"0", "1"}) {
    fx::LoadOptions lv;
    lv.macros.emplace_back("SOPT_GROUP", "1");
    lv.macros.emplace_back("SOPT_TOO_EXACT", te);
    CHECK(fx::loadEffect(out / "sopt_precise.fx", lv, err) != nullptr);
  }
  fs::remove_all(out, ec);
}

TEST(fx_namespace) {
  // Ns::Gain is read inside namespace Ns: its leaf (and so the variant text) is the plain name, as
  // the source writes it; Other::Far keeps its namespace. Fact keys stay fully qualified.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_namespace.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* r = regionOn(regions, 22);
  CHECK(r != nullptr);
  if (r) {
    CHECK(inputNamed(*r, "Gain") >= 0);
    CHECK(inputNamed(*r, "Other::Far") >= 0);
    CHECK(inputNamed(*r, "Ns::Gain") < 0);
    bool qualifiedKey = false;
    for (const auto& f : r->facts) qualifiedKey = qualifiedKey || f.key == "sopt_namespace.fx global Ns::Gain";
    CHECK(qualifiedKey);
  }
}


// ui_min = -1 written as a whole number on a float uniform: read as uint it was 4294967295, the range [1, 4.29e9].
TEST(fx_ui_range_negative_int) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_uirange.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* r = regionOn(regions, 6);
  CHECK(r != nullptr);
  if (!r) return;
  const int a = inputNamed(*r, "OffA"), b = inputNamed(*r, "OffB");
  CHECK(a >= 0 && r->prog.inputs[a].lo == -1.0 && r->prog.inputs[a].hi == 1.0);
  CHECK(b >= 0 && r->prog.inputs[b].lo == -2.0 && r->prog.inputs[b].hi == 3.0);
  // A negative int cast to uint wraps: uint(Shift), Shift from -4 to 4, kept [-4, 4].
  const fx::Region* c = regionOn(regions, 13);
  CHECK(c != nullptr);
  if (!c) return;
  const int u = inputNamed(*c, "float(u)");
  CHECK(u >= 0 && c->prog.inputs[u].lo == 0.0 && c->prog.inputs[u].hi > 4e9);
}

// TEXCOORD is [0, 1] by convention only where what the vertex shader writes there depends on the vertex number alone
// (also through a helper, and per member of a struct): a value computed from a uniform has no known range. And
// acos / % are built as fxc writes them: those regions are for DirectX only (the driver's own function elsewhere).
TEST(fx_texcoord_convention_and_fxc_math) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_texcoord.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  auto assumed = [](const fx::Region& r, const char* name) {
    for (const auto& f : r.facts)
      if (f.input == name) return f.assumed ? 1 : 0;
    return -1;
  };
  const fx::Region *id = regionOn(regions, 30), *zoom = regionOn(regions, 35), *st = regionOn(regions, 40);
  CHECK(id && zoom && st);
  if (!id || !zoom || !st) return;
  CHECK(assumed(*id, "bits") == 0 && assumed(*id, "uv.x") == 0);
  CHECK(assumed(*zoom, "scaled") == 1 && assumed(*zoom, "uv.x") == 0);
  CHECK(assumed(*st, "i.k") == 1 && assumed(*st, "i.uv.x") == 0);
  const fx::Region *ac = regionOn(regions, 45), *mod = regionOn(regions, 46), *sn = regionOn(regions, 47);
  CHECK(ac && mod && sn);
  if (!ac || !mod || !sn) return;
  CHECK(ac->guard == "__RENDERER__ < 0x10000" && mod->guard == ac->guard && sn->guard.empty());
}

// ReShade's nameless temporary for an out argument is no input: a helper seen through that calls another with out
// arguments gave "float2(-.x, .y)" (SuperDepth3D, 2026-11-15). In the shader itself the variable has its name.
TEST(fx_out_argument_temporaries) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_outarg.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  CHECK(!regions.empty());
  for (const auto& r : regions)
    for (const auto& d : r.prog.inputs) CHECK(!d.name.empty() && d.name[0] != '.' && d.name.rfind("__t", 0) != 0);
  CHECK(regionOn(regions, 20) == nullptr);
  const fx::Region* k = regionOn(regions, 29);
  CHECK(k != nullptr);
  if (k) CHECK(k->prog.inputs.size() == 2 && k->prog.inputs[0].name == "lr" && k->prog.inputs[1].name == "adj");
}

// Budgets from the output: a value half of which reaches an 8-bit output may be off by a quarter of the output's share
// (1/8 code). Not through math that repeats (a triangle wave is the same at v + 1/64, + 1, + 64: the budget was 64 and
// 0.0 passed, 2026-11-13), and not in a shader with a discard (what decides it is not in the returned value: 0.25).
TEST(fx_output_budgets) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_outbudget.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* plain = regionOn(regions, 4);
  const fx::Region* wave = regionOn(regions, 10);
  const fx::Region* disc = regionOn(regions, 16);
  CHECK(plain != nullptr && wave != nullptr && disc != nullptr);
  if (!plain || !wave || !disc) return;
  const double share = 0.125 / 255.0;
  CHECK(plain->prog.budget.kind == Budget::Kind::Abs && plain->prog.budget.eps <= share / 0.5 &&
        plain->prog.budget.eps > share / 2.0);
  CHECK(wave->prog.budget.kind != Budget::Kind::Abs || wave->prog.budget.eps <= share / 128.0);
  CHECK(disc->prog.budget.kind == Budget::Kind::Rel);
  // A helper called twice, the results subtracted: one perturbation moved both calls together (the budget was 1024).
  const fx::Region* helper = regionOn(regions, 23);
  const fx::Region* diff = regionOn(regions, 30);
  CHECK(helper != nullptr && diff != nullptr);
  if (!helper || !diff) return;
  CHECK(helper->prog.budget.kind == Budget::Kind::Rel);
  CHECK(diff->prog.budget.kind == Budget::Kind::Abs && diff->prog.budget.eps <= share);
}

// step() gives 0 or 1 only: without that, whether a variant passes depended on the random test points.
TEST(fx_step_is_two_valued) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_stepgrid.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* a = regionOn(regions, 6);
  const fx::Region* b = regionOn(regions, 7);
  CHECK(a != nullptr && b != nullptr);
  if (!a || !b) return;
  const int s = inputNamed(*a, "s"), m = inputNamed(*b, "m");
  CHECK(s >= 0 && a->prog.inputs[s].grid == 1);
  CHECK(m >= 0 && b->prog.inputs[m].grid == 0);
}

TEST(fx_range_of_repeated_variable) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_rangesplit.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* a = regionOn(regions, 14);
  const fx::Region* b = regionOn(regions, 15);
  CHECK(a != nullptr && b != nullptr);
  if (!a || !b) return;
  const int q = inputNamed(*a, "q"), l = inputNamed(*a, "l"), d = inputNamed(*b, "d"), c = inputNamed(*b, "e");
  CHECK(q >= 0 && l >= 0 && d >= 0 && c >= 0);
  if (q < 0 || l < 0 || d < 0 || c < 0) return;
  CHECK(a->prog.inputs[q].lo >= 0.0 && a->prog.inputs[q].hi < 0.27);  // x * (1 - x): the uses of x are the same value
  CHECK(a->prog.inputs[l].lo == 0.0 && a->prog.inputs[l].hi == 1.0);  // lerp stays between its ends
  // Different values must stay independent: another definition between the loads, another component.
  CHECK(b->prog.inputs[d].lo == -1.0 && b->prog.inputs[d].hi == 1.0);
  CHECK(b->prog.inputs[c].lo == -1.0 && b->prog.inputs[c].hi == 1.0);
  // x - y * floor(x / y): [0, y] plus a few ulps of x (frame count up to 2^31: about 512), not [-2^31, 2^31].
  const fx::Region* m = regionOn(regions, 17);
  const int f = m ? inputNamed(*m, "f") : -1;
  CHECK(f >= 0 && m->prog.inputs[f].lo > -600 && m->prog.inputs[f].hi < 600);
}

// A rewrite in a shared header must hold in every effect that uses the function: until 2026-12-29 the first effect's
// ranges decided, and the second got unsigned math on negative numbers.
TEST(fx_shared_header_rewrite) {
  const fs::path dir = fs::temp_directory_path() / "sopt_shared_rewrite";
  fs::create_directories(dir);
  std::ofstream(dir / "wrap.fxh") << "int Wrap(int a, int b)\n{\n\treturn a % b;\n}\n";
  auto write = [&](const char* name, const char* low, const char* call) {
    std::ofstream(dir / name) << "#include \"wrap.fxh\"\n"
        "uniform int k < ui_type = \"slider\"; ui_min = " << low << "; ui_max = 10; > = 3;\n"
        "void VS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD) {\n"
        "\tuv.x = (id == 2) ? 2.0 : 0.0;\n\tuv.y = (id == 1) ? 2.0 : 0.0;\n"
        "\tpos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n}\n"
        "float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {\n"
        "\tint x = int(uv.x * 100.0) + k;\n\treturn " << call << " * 0.1;\n}\n"
        "technique T { pass { VertexShader = VS; PixelShader = PS; } }\n";
  };
  write("a.fx", "0", "Wrap(x, 7)");
  write("a2.fx", "0", "Wrap(x, 5)");
  write("b.fx", "-500", "Wrap(x, 7)");
  write("c.fx", "-500", "x");  // includes the header, does not use the function
  auto count = [&](std::initializer_list<const char*> names) {
    std::vector<fx::EffectRewrites> all;
    for (const char* n : names) {
      std::string err;
      auto e = fx::loadEffect(dir / n, fx::LoadOptions(), err);
      CHECK(e != nullptr);
      if (e) all.push_back({dir / n, fx::intDivRewrites(*e, fx::RegionOptions()), fx::usedFunctions(*e)});
    }
    std::vector<fs::path> of;
    const size_t n = fx::sharedRewrites(all, of).size();
    CHECK(of.size() == n);
    return n;
  };
  CHECK(count({"a.fx"}) == 1);
  CHECK(count({"a.fx", "a2.fx", "c.fx"}) == 1);
  CHECK(count({"c.fx", "a.fx"}) == 1);
  CHECK(count({"a.fx", "b.fx"}) == 0);
  CHECK(count({"b.fx", "a.fx"}) == 0);
}

TEST(fx_int_to_uint_rewrite) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_intdiv.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  std::map<uint32_t, std::string> at;
  for (const auto& r : fx::intDivRewrites(*e, fx::RegionOptions())) {
    CHECK(r.tag == "U" && r.edits.size() == 1 && r.edits[0].extra.find("__RENDERER__ >= 0xa000") != std::string::npos);
    at[r.line] = r.edits[0].lines[0];
  }
  CHECK(at.count(9) && at[9].find("sum += int(uint(i) / 2u);") != std::string::npos);
  CHECK(at.count(10) && at[10].find("sum += int(uint(i) % 3u);") != std::string::npos);
  CHECK(at.count(11) && at[11].find("sum += int(uint((i + 1)) / uint((i + 1)));") != std::string::npos);
  CHECK(!at.count(12));  // the dividend can be negative
  CHECK(!at.count(13));  // a * b / c: the left operand is not a plain one
  CHECK(!at.count(14));  // compile-time: nothing to gain
  CHECK(!at.count(15));  // a macro on the line: its text is not the operand
  CHECK(at.count(18) && at[18].find("(int2(uint2(a) / uint(s))).x") != std::string::npos);  // uint2(scalar) does not parse
  CHECK(at.count(20) && at[20].find("int(uint(m) / 2u)") != std::string::npos);  // ranges through %
  CHECK(at.count(22) && at[22].find("int(uint(sh) % 3u)") != std::string::npos);  // through >>
  CHECK(at.count(24) && at[24].find("int(uint(i) / uint(d))") != std::string::npos);  // through <<, divisor >= 1
  CHECK(!at.count(26));  // (i - 4) % 3 can be negative
  CHECK(at.count(27) && at[27].find("int(uint(fc) % 8u)") != std::string::npos);  // source = framecount
  CHECK(at.count(28) && at[28].find("uint(rnd)") != std::string::npos);  // source = random, min >= 1
  CHECK(!at.count(29));  // min = -1
}

TEST(fx_table_rewrite) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_table.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  const std::vector<fx::SourceRewrite> rw = fx::tableRewrites(*e);
  CHECK(rw.size() == 1);  // Weights is written after its initializer, Gains / Tints entries are not stable
  if (rw.size() != 1) return;
  CHECK(rw[0].line == 19 && rw[0].function == "TablePS");
  CHECK(rw[0].edits.size() == 3);  // the table before the function, the declaration, the use
  bool use = false;
  for (const auto& ed : rw[0].edits)
    for (const auto& l : ed.lines)
      use = use || l.find("(Preset == 0 ? Custom : sopt_TablePS_Coefficients_L19_at(Preset))") != std::string::npos;
  CHECK(use);
  // Per vendor (owner, 2026-10-17): a select tree for NVIDIA, the table for the rest, Intel keeps the array.
  bool tree = false, intelOff = true;
  for (const auto& ed : rw[0].edits) {
    intelOff = intelOff && ed.extra.find("__VENDOR__ != 0x8086") != std::string::npos;
    for (const auto& l : ed.lines) tree = tree || l.find("(i & 2) != 0 ?") != std::string::npos;
  }
  CHECK(tree && intelOff);
  // One version for all GPUs (owner, 2026-10-25): no vendor in any edit, the tree from D3D10 on.
  std::vector<fx::SourceRewrite> one = rw;
  fx::oneVersionForAllGpus(one);
  bool anyVendor = false, d3d10 = false;
  for (const auto& ed : one[0].edits) {
    anyVendor = anyVendor || ed.extra.find("__VENDOR__") != std::string::npos;
    for (const auto& l : ed.lines) {
      anyVendor = anyVendor || l.find("__VENDOR__") != std::string::npos;
      d3d10 = d3d10 || l == "#if __RENDERER__ >= 0xa000";
    }
  }
  CHECK(!anyVendor && d3d10 && one[0].description.find("every GPU") != std::string::npos);
  // Written and parsed with the switch off and on, as each vendor (and D3D9 for NVIDIA) compiles it.
  for (const std::vector<fx::SourceRewrite>* set : {&rw, static_cast<const std::vector<fx::SourceRewrite>*>(&one)}) {
    const fs::path out = fs::temp_directory_path() / "sopt-test-table";
    std::string errors;
    const auto files = fx::writeVariants({}, out, errors, *set);
    CHECK(files.size() == 1 && errors.empty());
    for (const char* on : {"0", "1"})
      for (const char* vendor : {"0x10DE", "0x1002", "0x8086"})
        for (const char* renderer : {"0xb000", "0x9000"}) {
          fx::LoadOptions l2;
          l2.macros.emplace_back(fx::rewriteSwitch((*set)[0]), on);
          l2.macros.emplace_back("__VENDOR__", vendor);
          l2.macros.emplace_back("__RENDERER__", renderer);
          std::string err2;
          CHECK(fx::loadEffect(out / "sopt_table.fx", l2, err2) != nullptr);
          if (!err2.empty()) std::printf("  %s %s %s: %s\n", on, vendor, renderer, err2.c_str());
        }
    fs::remove_all(out);
  }
}

TEST(fx_int_conversions) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_int.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  // p is read as int2: 1.9999999 and 2.0 pick different texels, so it must be exact.
  const fx::Region* p = regionOn(regions, 16);
  CHECK(p != nullptr && p->prog.budget.kind == Budget::Kind::Exact);
  // n = int(Scale), Scale in [1.5, 2.5]: n is 1 or 2, not 1.5 .. 2.5.
  const fx::Region* s = regionOn(regions, 18);
  CHECK(s != nullptr);
  if (s) {
    bool n = false;
    for (const auto& d : s->prog.inputs) n = n || (d.name == "n" && d.lo <= 1.0 && d.hi >= 2.0);
    CHECK(n);
  }
}

TEST(fx_sugar_intrinsics) {
  // float %, %=, all (a float vector the parser casts to bool2), any (a vector comparison), asin, acos, atan2 + atan.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_intrinsics.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  for (uint32_t line : {16u, 18u, 19u, 20u, 21u, 22u, 23u}) {
    const fx::Region* r = regionOn(regions, line);
    CHECK(r != nullptr);
    if (!r) std::printf("  no region on line %u\n", line);
  }
  // atan2 written out is ~30 operations: no region under a limit of 24.
  fx::RegionOptions small;
  small.maxOps = 24;
  fx::SkipCount sk1;
  CHECK(regionOn(fx::extractRegions(*e, nullptr, small, sk1), 24) == nullptr);
  fx::RegionOptions big;
  big.maxOps = 40;
  fx::SkipCount sk2;
  CHECK(regionOn(fx::extractRegions(*e, nullptr, big, sk2), 24) != nullptr);
}

TEST(fx_include_from_folder_above) {
  // No include paths: sopt_test.fxh is found in the folder above the effect.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sub" / "sopt_up.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) std::printf("  %s\n", err.c_str());
}

TEST(fx_include_from_subfolder) {
  // As ReShade's Shaders\** search path: Pack\a.fx includes "b.fxh" from Pack\inc (BFBFX's bfb_inc). Also in a package
  // as it was downloaded (iMMERSE-main\Shaders, 2026-11-02).
  for (const char* top : {"reshade-shaders", "iMMERSE-main"}) {
    const fs::path root = fs::temp_directory_path() / "sopt-test-sub" / top / "Shaders";
    fs::create_directories(root / "Pack" / "inc");
    std::ofstream(root / "Pack" / "inc" / "b.fxh") << "float4 VS(uint id : SV_VertexID) : SV_Position { return 0; }\n"
                                                      "float4 PS(float4 p : SV_Position) : SV_Target { return p; }\n";
    std::ofstream(root / "Pack" / "a.fx") << "#include \"b.fxh\"\n"
                                             "technique T { pass { VertexShader = VS; PixelShader = PS; } }\n";
    std::string err;
    auto e = fx::loadEffect(root / "Pack" / "a.fx", fx::LoadOptions(), err);
    CHECK(e != nullptr);
    if (!e) std::printf("  %s\n", err.c_str());
    std::error_code ec;
    fs::remove_all(root.parent_path().parent_path(), ec);
  }
}

TEST(fx_shared_header_ranges_of_every_effect) {
  // A header's statement gets its ranges from the effect that calls it: a variant in the header serves every effect,
  // so the ranges are merged (2026-11-16: the first effect's were used, Warp-FX's Blend(): 13 variants written or not
  // by the order of the effects).
  const fs::path root = fs::temp_directory_path() / "sopt-test-shared";
  fs::create_directories(root);
  std::ofstream(root / "shared.fxh") << "float3 Mix(float3 a, float3 b, float t)\n{\n"
                                        "\treturn a * (1.0 - t) + b * t + a * t * 0.5;\n}\n";
  auto effect = [&](const char* name, const char* t) {
    std::ofstream(root / name) << "#include \"shared.fxh\"\n"
                                  "uniform float Amount < ui_type = \"slider\"; ui_min = 0.0; ui_max = 1.0; > = 0.5;\n"
                                  "texture T { Width = 256; Height = 256; Format = RGBA8; };\nsampler S { Texture = T; };\n"
                                  "void VS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0)\n{\n"
                                  "\tuv = float2(id == 2 ? 2.0 : 0.0, id == 1 ? 2.0 : 0.0);\n"
                                  "\tpos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n}\n"
                                  "float4 PS(float4 vpos : SV_Position, float2 uv : TEXCOORD0) : SV_Target\n{\n"
                                  "\tfloat3 c = tex2D(S, uv).rgb;\n\treturn float4(Mix(c, c.bgr, "
                               << t << "), 1.0);\n}\ntechnique X { pass { VertexShader = VS; PixelShader = PS; } }\n";
    std::string err;
    auto e = fx::loadEffect(root / name, fx::LoadOptions(), err);
    CHECK(e != nullptr);
    fx::Region out;
    if (!e) return out;
    fx::SkipCount sk;
    for (auto& r : fx::extractRegions(*e, nullptr, noLikely(), sk))
      if (fs::path(r.file).filename() == "shared.fxh") out = std::move(r);
    return out;
  };
  const fx::Region a = effect("a.fx", "Amount"), b = effect("b.fx", "Amount * 8.0 - 3.0");
  auto tOf = [](const fx::Region& r) {
    for (size_t k = 0; k < r.prog.inputs.size(); ++k)
      if (r.prog.inputs[k].name == "t") return k;
    return size_t(0);
  };
  CHECK(!a.prog.inputs.empty() && a.prog.inputs.size() == b.prog.inputs.size());
  if (a.prog.inputs.empty() || a.prog.inputs.size() != b.prog.inputs.size()) return;
  const size_t t = tOf(a);
  CHECK(a.prog.inputs[t].lo == 0.0 && a.prog.inputs[t].hi == 1.0);
  CHECK(b.prog.inputs[t].lo == -3.0 && b.prog.inputs[t].hi == 5.0);
  for (const auto& [first, second] : {std::make_pair(&a, &b), std::make_pair(&b, &a)}) {
    fx::RegionResult rr;
    rr.region = *first;
    CHECK(fx::mergeShared(rr, *second, {}));
    CHECK(rr.region.prog.inputs[t].lo == -3.0 && rr.region.prog.inputs[t].hi == 5.0 && !rr.region.facts[t].assumed);
  }
  // A range one effect does not know is not known; other math is no match.
  fx::RegionResult rr;
  rr.region = a;
  fx::Region unknown = b;
  unknown.facts[t].assumed = true;
  CHECK(fx::mergeShared(rr, unknown, {}) && rr.region.facts[t].assumed);
  fx::Region other = b;
  other.prog.half = !other.prog.half;
  CHECK(!fx::mergeShared(rr, other, {}));
  // Another budget: both must hold, the main one the same whichever effect came first.
  fx::Region general = a, output = b;
  general.prog.budget = Budget{};
  general.prog.budget.kind = Budget::Kind::Rel;
  general.prog.budget.eps = 1e-6;
  output.prog.budget = Budget{};
  output.prog.budget.kind = Budget::Kind::Abs;
  output.prog.budget.eps = 1.0 / 32768.0;
  for (const auto& [first, second] : {std::make_pair(&general, &output), std::make_pair(&output, &general)}) {
    fx::RegionResult both;
    both.region = *first;
    CHECK(fx::mergeShared(both, *second, {}) && fx::mergeShared(both, *first, {}));
    const Budget& m = both.region.prog.budget;
    CHECK(m.kind == Budget::Kind::Rel && m.also.size() == 1 && m.also[0].kind == Budget::Kind::Abs);
    CHECK(fx::budgetString(m) == "rel 1e-06 and abs 3.05176e-05");
  }
  std::error_code ec;
  fs::remove_all(root, ec);
}

TEST(fx_pragma_once_one_spelling) {
  // a.fx includes h.fxh, and inc/b.fxh includes it through an include path: on Windows "Pack/h.fxh" and "Pack\h.fxh"
  // were two files to #pragma once, so h.fxh came twice ("redefinition", BFBFX's OpenRSF.fxh, 2026-10-25).
  const fs::path root = fs::temp_directory_path() / "sopt-test-once" / "reshade-shaders" / "Shaders";
  fs::create_directories(root / "Pack" / "inc");
  std::ofstream(root / "Pack" / "h.fxh") << "#pragma once\ntexture TexH { Width = 1; Height = 1; };\nfloat K() { return 0.5; }\n";
  std::ofstream(root / "Pack" / "inc" / "b.fxh") << "#include \"h.fxh\"\n";
  std::ofstream(root / "Pack" / "a.fx") << "#include \"h.fxh\"\n#include \"inc/b.fxh\"\n"
                                           "float4 VS(uint id : SV_VertexID) : SV_Position { return K(); }\n"
                                           "float4 PS(float4 p : SV_Position) : SV_Target { return p * K(); }\n"
                                           "technique T { pass { VertexShader = VS; PixelShader = PS; } }\n";
  std::string err;
  auto e = fx::loadEffect((root / "Pack").generic_string() + "/a.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) std::printf("  %s\n", err.c_str());
  std::error_code ec;
  fs::remove_all(root.parent_path().parent_path(), ec);
}

TEST(fx_guarded_include_cycle) {
  // a.h and b.h include each other behind include guards (WickedEngine's ShaderInterop_*.h, 2026-12-12): fine for
  // every compiler, was "recursive #include". A file that includes itself with no guard is still an error.
  const fs::path root = fs::temp_directory_path() / "sopt-test-cycle";
  fs::create_directories(root);
  std::ofstream(root / "a.h") << "#ifndef A_H\n#define A_H\n#include \"b.h\"\nstatic const float KA = 0.5;\n#endif\n";
  std::ofstream(root / "b.h") << "#ifndef B_H\n#define B_H\n#include \"a.h\"\nstatic const float KB = 0.25;\n#endif\n";
  std::ofstream(root / "loop.h") << "#include \"loop.h\"\n";
  std::ofstream(root / "ok.hlsl") << "#include \"a.h\"\nfloat4 main(float4 p : SV_Position) : SV_Target { return p * KA + KB; }\n";
  std::ofstream(root / "bad.hlsl") << "#include \"loop.h\"\nfloat4 main(float4 p : SV_Position) : SV_Target { return p; }\n";
  std::string err;
  auto e = fx::loadEffect((root / "ok.hlsl").generic_string(), fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) std::printf("  %s\n", err.c_str());
  err.clear();
  CHECK(fx::loadEffect((root / "bad.hlsl").generic_string(), fx::LoadOptions(), err) == nullptr);
  CHECK(err.find("recursive #include") != std::string::npos);
  std::error_code ec;
  fs::remove_all(root, ec);
}

TEST(fx_const_guard) {
  // Line 20 names Dark, a static const here but a slider when SLIDERS is 1: its variants only for this build (a guard,
  // which easy mode leaves alone). Line 21 names no such constant: no guard. A #define over two lines (11) must not
  // make the file's regions give up (SuperDepth3D, 2026-10-25).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_constguard.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const fx::Region* t = regionOn(regions, 20);
  const fx::Region* u = regionOn(regions, 21);
  CHECK(t != nullptr && u != nullptr);
  if (t) CHECK(t->guard.find("SLIDERS") != std::string::npos);
  if (u) CHECK(u->guard.empty());
}

TEST(fx_likely_ranges) {
  // A value read from a texture in plain HLSL (format unknown: c = gColor.Sample(...)) gets the likely range [0, 1],
  // also where it is used later (c.x); --no-likely: the assumed default.
  fx::LoadOptions lo;
  lo.hlsl = true;
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_extras.hlsl", lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  auto factOf = [&](bool likely) {
    fx::RegionOptions ro;
    ro.likelyRanges = likely;
    fx::SkipCount sk;
    const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
    const fx::Region* r = regionOn(regions, 13);
    CHECK(r != nullptr);
    for (size_t k = 0; r && k < r->facts.size(); ++k)
      if (r->prog.inputs[k].name == "c.x") return std::make_pair(r->facts[k], r->prog.inputs[k]);
    return std::make_pair(fx::Fact(), InputDecl());
  };
  const auto [on, onIn] = factOf(true);
  CHECK(on.likely && onIn.lo == 0.0 && onIn.hi == 1.0);
  const auto [off, offIn] = factOf(false);
  CHECK(!off.likely && off.assumed);
}

TEST(fx_hlsl_glsl_extras) {
  // Intrinsics HLSL / GLSL have and ReShade FX lacks: the file loads and the statements are regions.
  auto regionsOf = [](const char* name, bool glsl) {
    fx::LoadOptions lo;
    lo.glsl = glsl;
    lo.hlsl = !glsl;
    std::string err;
    auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / name, lo, err);
    CHECK(e != nullptr);
    if (!e) std::printf("  %s\n", err.c_str());
    fx::SkipCount sk;
    return e ? fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk) : std::vector<fx::Region>{};
  };
  const auto h = regionsOf("sopt_extras.hlsl", false);
  CHECK(regionOn(h, 13) != nullptr);  // fmod
  CHECK(regionOn(h, 15) != nullptr);  // select (HLSL 2021)
  CHECK(regionOn(regionsOf("sopt_sm6.hlsl", false), 11) != nullptr);  // newer HLSL syntax (2026-12-12)
  {
    // inline methods with #ifdef between ')' and '{', array typedefs, globallycoherent, unsigned int, Gather on a
    // float texture, wave intrinsics (inputs, no range), Interlocked on a local resource / array element (2026-12-14)
    const auto sm = regionsOf("sopt_sm6_more.hlsl", false);
    const fx::Region* r = regionOn(sm, 28);
    CHECK(r != nullptr);
    if (r) CHECK(r->original.find("WaveActiveSum") == std::string::npos);  // s is a variable there
    // The other stages: hull (38), domain (46), ray generation after TraceRay (85), miss (98)
    const auto st = regionsOf("sopt_stages.hlsl", false);
    for (uint32_t line : {38u, 46u, 85u, 98u}) CHECK(regionOn(st, line) != nullptr);
    if (const fx::Region* m = regionOn(st, 98))
      for (const auto& f : m->facts) CHECK(f.suggestWhy.empty());  // WorldRayDirection(): no [0, 1] guess
    // A caller with a default argument moves behind its prototype's body; rows of ObjectToWorld3x4() are no region.
    CHECK(regionOn(st, 118) != nullptr);
    CHECK(regionOn(st, 115) == nullptr);
  }
  // half / float overloads, prototypes (CSMain moves after Later, its lines keep their numbers), RayQuery: two reads of
  // its state are two values, so no region from them (38 only as a function of first and last)
  const auto cl = regionsOf("sopt_sm6_calls.hlsl", false);
  CHECK(regionOn(cl, 52) != nullptr);
  size_t on38 = 0;
  for (const auto& r : cl) on38 += r.line == 38;
  CHECK(on38 == 1);
  if (const fx::Region* m = regionOn(cl, 38)) CHECK(m->facts.size() == 2);
  const auto en = regionsOf("sopt_entries.hlsl", false);  // no main: entry points found by signature
  for (uint32_t line : {12u, 19u, 28u}) CHECK(regionOn(en, line) != nullptr);  // PSMain, PS returning a struct, CSMain
  // HLSL 2021 structs with functions (WickedEngine's SH_Lite.hlsli): a method that only reads its object is a pure call
  // (sh.Scaled(2.0) an input like a texture read), one that writes it (Add) takes it inout.
  CHECK(regionOn(regionsOf("sopt_structs.hlsl", false), 40) != nullptr);
  // HLSL 2021 template functions: an instance per argument type (sqr(c.rgb) a float3, not the float one truncating);
  // no variants inside a template's text (it serves every instance).
  const auto tp = regionsOf("sopt_templates.hlsl", false);
  for (uint32_t line : {16u, 17u, 18u}) CHECK(regionOn(tp, line) != nullptr);
  CHECK(regionOn(tp, 9) == nullptr);
  if (const fx::Region* b = regionOn(tp, 17)) CHECK(toString(b->prog.target, b->prog.inputs) == "c.xyz * c.xyz * 0.5");
  // Bindless resource arrays: each element's read is its own input, written with its index.
  const auto bl = regionsOf("sopt_bindless.hlsl", false);
  CHECK(regionOn(bl, 9) != nullptr);
  if (const fx::Region* r = regionOn(bl, 9)) {
    const std::string t = toString(r->prog.target, r->prog.inputs);
    CHECK(t.find("gBindless[id].Sample(gSamplers[0], uv)") != std::string::npos);
    CHECK(t.find("gBindless[id + 1].Sample(gSamplers[0], uv)") != std::string::npos);
  }
  // A struct as a member of another (HLSL mode only: ReShade FX keeps them flat).
  const auto ns = regionsOf("sopt_nested.hlsl", false);
  CHECK(regionOn(ns, 8) != nullptr);
  if (const fx::Region* r = regionOn(ns, 15))
    CHECK(toString(r->prog.target, r->prog.inputs) == "w.first.tint * w.first.density + w.second.tint * w.gain");
  else
    CHECK(false);
  // Enums: plain, scoped (Mode::Hard) and inside a struct; values count on from the last one given.
  const auto enums = regionsOf("sopt_enum.hlsl", false);
  if (const fx::Region* r = regionOn(enums, 14))
    CHECK(toString(r->prog.target, r->prog.inputs) == "c.xy.x * 5.0 + c.xy.y * 3.0");
  else
    CHECK(false);
  // Enums and typedefs of a namespace as types (Shape::Enum), 1.#INF.
  const auto nsEnums = regionsOf("sopt_namespace_enum.hlsl", false);
  CHECK(regionOn(nsEnums, 14) != nullptr);
  CHECK(regionOn(nsEnums, 17) == nullptr);  // reads a static computed from a static that is not const: not taken as 0
  if (const fx::Region* r = regionOn(nsEnums, 16)) {
    for (const auto& f : r->facts) CHECK(f.suggestWhy.find("pixel position") == std::string::npos);  // a float3
  } else {
    CHECK(false);
  }
  // SM 6.0 64-bit integers parse as 32-bit stand-ins that no region reads; Load<T> / Store<T> of byte address buffers.
  const auto wide = regionsOf("sopt_wide.hlsl", false);
  CHECK(regionOn(wide, 14) != nullptr);
  CHECK(regionOn(wide, 12) == nullptr);
  const auto handles = regionsOf("sopt_handles.hlsl", false);  // resources and samplers as values
  CHECK(regionOn(handles, 9) != nullptr);   // texture and sampler parameters
  CHECK(regionOn(handles, 14) != nullptr);  // a local texture from a struct method returning one
  CHECK(regionOn(handles, 15) == nullptr);  // a read with no plain name (Method().Sample(...)) ends the region
  const auto md = regionsOf("sopt_multidim.hlsl", false);  // flattened multi-dimensional arrays, nested braces
  CHECK(regionOn(md, 14) != nullptr);
  if (const fx::Region* r = regionOn(md, 15))  // Bayer[1][0], Ring[2].y, Quad[1].y, Quad[0].y, Half[1].x
    CHECK(toString(r->prog.target, r->prog.inputs) == "1.0 * uv.y + (0.75 * uv.x + 1.0 * uv.y) * gScale + 0.0 + 0.5");
  else
    CHECK(false);
  CHECK(regionOn(md, 16) == nullptr);  // a[i][j] is never a region input (its text would be the flat index)
  {  // ReShade FX 6.9: brace initializers, 'h' literals, isfinite; pow with a constant whole exponent as a multiply chain
    std::string err;
    auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_reshade69.fx", fx::LoadOptions(), err);
    CHECK(e != nullptr);
    fx::SkipCount sk;
    const auto r69 = e ? fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk) : std::vector<fx::Region>{};
    const char* want[] = {"0.5 * uv.x + 0.75", "uv.x * uv.x + 1.0 / (uv.y * uv.y) * Strength", "s.a * 0.5 + 0.5 * uv.y",
                          "abs(uv.x) <= 3.4028235e+38 ? uv.x * Strength : uv.y"};
    for (uint32_t line = 9; line <= 12; ++line) {
      const fx::Region* r = regionOn(r69, line);
      CHECK(r != nullptr && toString(r->prog.target, r->prog.inputs) == want[line - 9]);
    }
  }
  const auto obs = regionsOf("sopt_obs.hlsl", false);
  CHECK(regionOn(obs, 15) != nullptr);  // OBS Studio: brace initializers, -NEG(-1)
  const fx::Region* inv = regionOn(obs, 17);  // a likely range from the name: an inverse size
  CHECK(inv != nullptr);
  for (size_t k = 0; inv && k < inv->facts.size(); ++k)
    if (inv->prog.inputs[k].name == "base_dimension_i.x")
      CHECK(inv->facts[k].likely && inv->prog.inputs[k].lo > 0.0 && inv->prog.inputs[k].hi == 1.0);
  const auto g = regionsOf("sopt_extras.frag", true);
  for (uint32_t line : {13u, 14u, 15u}) CHECK(regionOn(g, line) != nullptr);  // asinh, acosh, atanh
  CHECK(regionOn(g, 16) == nullptr);  // atan(x): the driver's own function in GLSL, not fxc's polynomial
  // A Vulkan GLSL compute shader as FFmpeg writes them: sampler / image arrays, push constants, buffers, shared,
  // specialization constants, matrix products, vector ==, length(), imageStore, gl_GlobalInvocationID.
  CHECK(regionOn(regionsOf("sopt_compute.glsl", true), 40) != nullptr);
  // GLSL as WebRender writes it: array types, a prototype (main moves after the definition, its lines kept), precision
  // qualifiers, gl_FragCoord in a helper, a last case without break.
  const auto w = regionsOf("sopt_glsl_more.frag", true);
  for (uint32_t line : {22u, 30u, 43u}) CHECK(regionOn(w, line) != nullptr);
  // A vertex shader (AnyPS5, 2026-10-31): named uniform block members read as parameters.gain, linear as a name.
  const auto v = regionsOf("sopt_glsl_stages.vert", true);
  const fx::Region* vp = regionOn(v, 11);
  CHECK(vp != nullptr);
  bool gain = false;
  for (size_t k = 0; vp && k < vp->prog.inputs.size(); ++k) gain = gain || vp->prog.inputs[k].name == "parameters.gain";
  CHECK(vp == nullptr || gain || regionOn(v, 10) != nullptr);
}

TEST(fx_window_same_block) {
  // dh_uber_rt.fx (2026-10-20): "float2 w = uv * 0.5; { ... w *= ...; }": a window from the declaration
  // would declare w inside the inner block. Windows with the inner temporary d stay.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_block.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  bool inner = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, ro, sk))
    if (r.line == 9) {
      CHECK(r.kind != fx::Region::Kind::Init);
      inner = inner || !r.removed.empty();
    }
  CHECK(inner);
}

TEST(fx_per_draw_locals) {
  // A local computed from uniforms only (also under an if on a uniform) is a constant in performance mode, one set
  // under a per-pixel condition is not (LumaSharpen's sharp_strength_luma, owner 2026-10-25).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_perdraw.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  int w = -1, k = -1;
  for (const auto& r : fx::extractRegions(*e, nullptr, ro, sk))
    for (const auto& d : r.prog.inputs) {
      if (r.line == 15 && d.name == "w") w = d.rate == InputDecl::Rate::Uniform;
      if (r.line == 16 && d.name == "k") k = d.rate == InputDecl::Rate::Uniform;
    }
  CHECK(w == 1 && k == 0);
}

TEST(fx_inline_calls) {
  // Calls of small pure helpers are seen through (owner, 2026-10-26): parameters bound per call (Luma twice with
  // different arguments), variables assigned again, nested calls, ifs and early returns (selects), components
  // written (c.rg *= 0.5).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_inline.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  sk.keepDetails = true;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const fx::Region* a = regionOn(regions, 12);
  const fx::Region* b = regionOn(regions, 13);
  const fx::Region* d = regionOn(regions, 14);
  CHECK(a && b && d);
  if (d) {
    const std::string td = toString(d->prog.target, d->prog.inputs);
    std::printf("  %s\n", td.c_str());
    CHECK(td.find("(c.x > 0.5 ? 1.0 : c.x) * c.y") != std::string::npos);  // Branchy: the early return
    CHECK(td.find("!(c.y > 0.5) ? c.z * 3.0 : (c.y > 0.5 ? c.y * 2.0 : c.z)") != std::string::npos);  // SideB
    CHECK(td.find("(0.5 * c.xy).y") != std::string::npos);  // Tint: v.rg *= 0.5
  }
  // One helper of several instructions is searched alone, a macro left of the = does not matter (2026-10-26); one
  // instruction is not, with how often its value is read.
  CHECK(regionOn(regions, 15) != nullptr && !regionOn(regions, 16));
  bool used = false;
  for (const auto& d : sk.details) used = used || d.find(":16: one instruction (value used several times)") != std::string::npos;
  CHECK(used);
  if (!a || !b) return;
  const std::string ta = toString(a->prog.target, a->prog.inputs), tb = toString(b->prog.target, b->prog.inputs);
  std::printf("  %s\n  %s\n", ta.c_str(), tb.c_str());
  CHECK(ta.find("Strength") != std::string::npos && ta.find(".zyx") != std::string::npos);
  CHECK(tb.find("dot(") != std::string::npos);
  CHECK(tb.find("c.z * 2.0 * (c.z * 2.0 + 1.0)") != std::string::npos);  // Twice: x and y assigned again
}

TEST(fx_select_conditions) {
  // A scalar condition HLSL widens to vector branches, a bool / int slider or a float as the condition itself
  // (2026-10-26: "vector select" was mostly these): all regions, the non-bool ones tested against 0.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_select.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  for (uint32_t line = 9; line <= 15; ++line) {
    const fx::Region* r = regionOn(regions, line);
    CHECK(r != nullptr);
    if (r && line == 10) CHECK(toString(r->prog.target, r->prog.inputs).rfind("float(Flag) != 0.0 ?", 0) == 0);
  }
}

TEST(fx_oneline_if) {
  // A one-line if / else in front of an assignment stays as written, the value is the region (FXAA, 2026-10-26).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_oneline_if.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const fx::Region* r9 = regionOn(regions, 9);
  const fx::Region* r10 = regionOn(regions, 10);
  CHECK(r9 && r10 && regionOn(regions, 11));
  if (r9) CHECK(r9->prefix == "if (c.z > 0.5) " && r9->lhs == "pos.x =" && r9->tail == ";");
  if (r10) CHECK(r10->prefix + r10->lhs == "else pos.y =");  // the location is at "else": the older prefix rule
  // Other code on the same line (2026-10-26): kept before / after the statement, never in a window.
  auto has = [&](uint32_t line, const char* prefix, const char* lhs, const char* tail) {
    for (const auto& r : regions)
      if (r.line == line && r.removed.empty() && r.prefix == prefix && r.lhs == lhs && r.tail == tail) return true;
    return false;
  };
  CHECK(has(14, "float3 OMul(float3 a, float3 b) { ", "return", "; }"));
  CHECK(has(18, "", "float a =", "; float b = c.y * 3.0 + c.y * 0.5;"));
  CHECK(has(18, "float a = c.x * c.y + c.z; ", "float b =", ";"));
  CHECK(has(19, "", "float s =", ", t = c.z * c.z + c.y * c.z;"));
  CHECK(has(19, "float s = c.x * 2.0 + c.y, ", "t =", ";"));
  for (const auto& r : regions) {
    for (const auto& [a, b] : r.removed) CHECK(b < 18 || a > 19);
    if (r.line < 18 || r.line > 19) continue;
    CHECK(!r.sharesLines() || r.removed.empty());
    if (r.line == 19 && r.lhs == "t =")
      CHECK(fx::variantStatement(r, "x") == "float s = c.x * 2.0 + c.y, t = x;");
  }
}

TEST(fx_setting_paths) {
  // Code only other values of a setting compile (owner, 2026-10-26): the values the #if lines test, and the regions
  // of such a parse on lines the default leaves out, under their #if.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_settings.fx";
  std::string err;
  auto def = fx::loadEffect(file, fx::LoadOptions(), err);
  CHECK(def != nullptr);
  if (!def) return;
  const auto values = fx::settingValues(*def);
  CHECK(values.size() == 2 && values[0] == std::make_pair(std::string("SETTING_MODE"), std::string("2")) &&
        values[1] == std::make_pair(std::string("SETTING_MODE"), std::string("4")));
  fx::LoadOptions lo;
  lo.macros.emplace_back("SETTING_MODE", "4");
  auto cfg = fx::loadEffect(file, lo, err);
  CHECK(cfg != nullptr);
  if (!cfg) return;
  const auto regions = fx::settingRegions(*def, *cfg, nullptr, fx::RegionOptions());
  CHECK(regions.size() == 1 && regions[0].line == 15 &&
        regions[0].guard.find("(SETTING_MODE > 3)") != std::string::npos);
}
TEST(fx_zero_guard) {
  // A uniform at 0 that leaves the output an earlier value: if (S == 0.0) return it, right after its last store (line
  // 10); one that does not (Gain: black at 0) gets none (2026-10-28). Nor a local stored again after its first
  // statement (k = Strength * 2.0; k = k + Gain), nor a shader whose helper discards (2026-11-13).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_zeroguard.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  const auto rws = fx::zeroGuardRewrites(*e, fx::RegionOptions(), 1);
  CHECK(rws.size() == 1);
  if (rws.size() != 1) return;
  CHECK(rws[0].function == "ZPS" && rws[0].tag == "Z" && rws[0].edits.size() == 1 && rws[0].edits[0].first == 10);
  CHECK(rws[0].edits[0].lines.size() == 2 && rws[0].edits[0].lines[0] == "\tif (Strength == 0.0) return c;");
  CHECK(rws[0].edits[0].extra.find("__RESHADE_PERFORMANCE_MODE__") != std::string::npos);
}


TEST(fx_matrix_variables) {
  // mul() of a matrix variable (2026-10-28): a static const, a local from a slider, a helper's matrix: a dot per row.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_matvar.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool lms = false, local = false, helper = false, rows = false, cols = false, tr = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (!r.removed.empty()) continue;
    const std::string t = toString(r.prog.target, r.prog.inputs);
    lms = lms || (r.line == 13 && t.find("dot(c, float3(0.1, 0.8, 0.1))") != std::string::npos);
    local = local || (r.line == 15 && t.find("dot(c.xy, float2(-sin(Angle), cos(Angle)))") != std::string::npos);
    helper = helper || (r.line == 16 && t.find("dot(c.xy, float2(cos(Angle), -sin(Angle)))") != std::string::npos);
    // A uniform matrix (2026-10-31): its rows are inputs; mul(v, M) reads a column across them.
    rows = rows || (r.line == 17 && t.find("dot(c, Mix[1])") != std::string::npos);
    cols = cols || (r.line == 18 && t.find("dot(c, float3(Mix[0].y, Mix[1].y, Mix[2].y))") != std::string::npos);
    // transpose(M) of constants (2026-11-11): mul(transpose(M), c) = mul(c, M), a dot per column.
    tr = tr || (r.line == 19 && t.find("dot(c, float3(0.5, 0.1, 0.2))") != std::string::npos);
  }
  CHECK(lms && local && helper && rows && cols && tr);
}

TEST(fx_soft_slider) {
  // A slider the code reads beyond its ui_max (saturate(Amount - 1.0), MXAO) has no range from ui_min / ui_max; a
  // plain slider keeps its range (2026-10-31).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_softslider.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool amount = false, plain = false, guessed = false, clamped = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk))
    for (const auto& f : r.facts) {
      amount = amount || (f.input == "Amount" && f.source == "ui_min/ui_max");
      plain = plain || (f.input == "Plain" && f.source == "ui_min/ui_max");
      // A name's guess (tuv: a texture coordinate) is a likely range, except where the code clamps it itself.
      if (f.input == "tuv.x" || f.input == "tuv") guessed = guessed || (r.line == 13 && f.likely);
      if (f.input == "tuv.y" || f.input == "tuv") clamped = clamped || (r.line == 14 && f.likely);
    }
  CHECK(!amount && plain && guessed && !clamped);
}

TEST(fx_int_compares) {
  // An integer comparison (Mode == 2 in a select) is compared as integers: Mode a uint input, an unsigned compare
  // (both sides at least 0), no conversion to float (2026-10-28).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_intcmp.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool lt = false, eq = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (!r.removed.empty()) continue;
    const std::string t = toString(r.prog.target, r.prog.inputs);
    bool uintMode = false;
    for (const auto& d : r.prog.inputs) uintMode = uintMode || (d.name == "Mode" && d.type == Type::Uint);
    lt = lt || (r.line == 9 && uintMode && t.find("Mode < 1u ?") != std::string::npos);
    eq = eq || (r.line == 10 && uintMode && t.find("Mode == 2u ?") != std::string::npos);
  }
  CHECK(lt && eq);
}

TEST(fx_overloads) {
  // Overloads share ReShade's unique name: a call is followed into the overload it calls (2026-10-28: Fubax's
  // LinearWorkflow toDisplayGamma(float3) was read as the float one, "operand types don't fit le").
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_overload.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool found = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk))
    found = found || (r.line == 10 && r.removed.empty() &&
                      toString(r.prog.target, r.prog.inputs).find("c.z <= 0.04 ?") != std::string::npos);
  CHECK(found);
}

TEST(fx_bool_arguments) {
  // A bool argument of float math is 0 or 1 (lerp(c, red, luma > 0.99)); a bool local as a select's condition is the
  // condition itself, not tested against 0 (2026-10-28: "operand types don't fit lerp / ne").
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_boolargs.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool lerpBool = false, cond = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    const std::string t = toString(r.prog.target, r.prog.inputs);
    lerpBool = lerpBool || (r.line == 8 && t.find("0.5 ? 1.0 : 0.0)") != std::string::npos);
    cond = cond || (r.line == 10 && !r.removed.empty() && t.find("c.z > 0.5 ?") != std::string::npos);
  }
  CHECK(lerpBool && cond);
}

TEST(fx_half_regions) {
  // min16float math is float math, also verified at half precision (fp16 step 2, 2026-10-27); float math is not.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_half.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  int half = -1, full = -1;
  bool costs = false;
  const CostModel* gen9 = costModelByName("intel-gen9");
  const CostModel* ampere = costModelByName("nvidia-ampere");
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (!r.removed.empty()) continue;
    if (r.line == 8) {
      half = r.prog.half;
      // fp16 step 3: min16float math at the fp16 rates (Gen9 ALU 60%; Ampere none).
      const auto& t = r.prog.target;
      costs = gen9 && ampere &&
              fx::compiledCost(t, *gen9, r.prog.inputs, true) < fx::compiledCost(t, *gen9, r.prog.inputs) &&
              fx::compiledCost(t, *ampere, r.prog.inputs, true) == fx::compiledCost(t, *ampere, r.prog.inputs);
    }
    if (r.line == 10) full = r.prog.half;
  }
  CHECK(half == 1 && full == 0 && costs);
}

TEST(fx_int_inputs) {
  // Integer variables read as float (owner, 2026-10-26): inputs written float(x), a loop counter in [A, B] from its
  // for header (B: its value after the loop), an int slider on whole numbers.
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_intinputs.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  bool loop = false, slider = false, arith = false, array = false, ivec = false, mat = false, vsel = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk)) {
    if (!r.removed.empty()) continue;
    // A select on vectors with a vector comparison: a select per component (2026-10-27).
    vsel = vsel || (r.line == 21 && toString(r.prog.target, r.prog.inputs).find("c.z < 0.5 ?") != std::string::npos);
    // mul() of a matrix written out: a dot per row (2026-10-27).
    mat = mat || (r.line == 20 && toString(r.prog.target, r.prog.inputs).find("dot(c, float3(0.1, 0.8, 0.1))") != std::string::npos);
    // An int vector built of such values (int2(BUFFER_WIDTH, BUFFER_HEIGHT)) the same way.
    ivec = ivec || (r.line == 19 && toString(r.prog.target, r.prog.inputs).find("float(Steps)") != std::string::npos);
    // Integer + - * converted to float: integer ops on Steps (a uint input of whole numbers), one conversion (owner,
    // 2026-10-27: integers have their own costs).
    if (r.line == 15 && r.prog.inputs.size() == 2)
      for (const auto& d : r.prog.inputs)
        arith = arith || (d.name == "Steps" && d.type == Type::Uint && d.grid == 7 &&
                          toString(r.prog.target, r.prog.inputs).find("float(asint((Steps * 2u) + 1u))") != std::string::npos);
    for (size_t k = 0; k < r.prog.inputs.size(); ++k) {
      const auto& d = r.prog.inputs[k];
      loop = loop || (r.line == 13 && d.name == "float(i)" && d.lo == 0 && d.hi == 4 && !r.facts[k].assumed);
      // An array element at a loop index: an input by its text, every element's range (2026-10-27).
      array = array || (r.line == 18 && d.name == "W[k]" && d.lo == 0.1f && d.hi == 0.4f);
      slider = slider || (r.line == 14 && d.name == "float(Steps)" && d.lo == 1 && d.hi == 8 && d.grid == 7);
    }
  }
  CHECK(loop && slider && arith && array && ivec && mat && vsel);
}

TEST(fx_call_inputs) {
  // A pure helper sopt cannot inline (a texture read, a loop) is an input named by its call text, its range from the
  // helper's returns (2026-10-26).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_calls.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const fx::Region* a = regionOn(regions, 11);
  const fx::Region* b = regionOn(regions, 12);
  CHECK(a && b);
  if (!a || !b) return;
  CHECK(a->prog.inputs.size() == 1 && a->prog.inputs[0].name == "GetLuma(p.xy)" && !a->facts[0].assumed &&
        a->prog.inputs[0].lo == 0.0 && a->prog.inputs[0].hi >= 1.0);
  bool sum = false;
  for (size_t k = 0; k < b->prog.inputs.size(); ++k) sum = sum || b->prog.inputs[k].name == "Sum(c.r)";
  CHECK(sum);
}

TEST(fx_window_temp_other_settings) {
  // e is read once with the default settings and once more with TEMP_FIX: no window removes its declaration
  // (ArcaneBloom.fx, 2026-10-26).
  std::string err;
  auto e = fx::loadEffect(fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_settingtemp.fx", fx::LoadOptions(), err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  sk.keepDetails = true;
  bool removes = false;
  for (const auto& r : fx::extractRegions(*e, nullptr, ro, sk))
    for (const auto& [a, b] : r.removed) removes = removes || (a <= 13 && 13 <= b);
  bool reason = false;
  for (const auto& d : sk.details) reason = reason || d.find(":14: window: a temporary is used under other settings") != std::string::npos;
  CHECK(!removes && reason);
}

TEST(fx_output_keeps_folders) {
  // sopt-out keeps the folders below the input folder, so it can be copied over the Shaders folder (2026-10-21);
  // files outside every input folder (ReShade.fxh above a pack's folder) keep their name only.
  const fs::path root = fs::path("C:/x/reshade-shaders/Shaders");
  CHECK(fx::outputName(root / "BFBFX" / "bfb_inc" / "random.fxh", {root}).generic_string() == "BFBFX/bfb_inc/random.fxh");
  CHECK(fx::outputName(root / "Vibrance.fx", {root / "BFBFX", root}).generic_string() == "Vibrance.fx");
  CHECK(fx::outputName(root / "ReShade.fxh", {root / "BFBFX"}).generic_string() == "ReShade.fxh");
  CHECK(fx::outputName(root / "BFBFX" / "AO.fx", {}).generic_string() == "AO.fx");
}

TEST(fx_hoist_rewrite) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_hoist.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::RegionOptions ro;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, ro, sk);
  const std::vector<fx::SourceRewrite> rw = fx::hoistRewrites(*e, regions, *costModelByName("rdna3"));
  CHECK(rw.size() == 1);
  if (rw.size() != 1) return;
  CHECK(rw[0].function == "HoistPS" && rw[0].tag == "V");
  bool wrapper = false, pass = false, flat = false, cheap = false;
  for (const auto& ed : rw[0].edits) {
    for (const auto& l : ed.lines) {
      wrapper = wrapper || l.find("void sopt_VS_HoistPS(in uint id : SV_VertexID, out float4 vpos : SV_Position, "
                                  "out float2 texcoord : TEXCOORD0") != std::string::npos;
      pass = pass || l.find("VertexShader = sopt_VS_HoistPS;") != std::string::npos;
      flat = flat || (l.find("color * sopt_f0.x") != std::string::npos &&  // k = Strength * ... inlined
                      ed.extra.find("!__RESHADE_PERFORMANCE_MODE__") != std::string::npos);
    }
    cheap = cheap || (ed.first <= 24 && ed.last >= 24);  // float2 o = texcoord + Strength * 0.01;
  }
  CHECK(wrapper && pass && flat && !cheap);
  // Written and parsed with the switch off and on, with and without performance mode.
  const fs::path out = fs::temp_directory_path() / "sopt-test-hoist";
  std::string errors;
  const auto files = fx::writeVariants({}, out, errors, rw);
  CHECK(files.size() == 1 && errors.empty());
  for (const char* on : {"0", "1"})
    for (const char* perf : {"0", "1"}) {
      fx::LoadOptions l2;
      l2.macros.emplace_back(fx::rewriteSwitch(rw[0]), on);
      l2.macros.emplace_back("__RESHADE_PERFORMANCE_MODE__", perf);
      std::string err2;
      CHECK(fx::loadEffect(out / "sopt_hoist.fx", l2, err2) != nullptr);
      if (!err2.empty()) std::printf("  %s\n", err2.c_str());
    }
  fs::remove_all(out);
}

TEST(fx_blend_rewrite) {
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_blend.fx";
  fx::LoadOptions lo;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  const std::vector<fx::SourceRewrite> rw = fx::blendRewrites(*e, fx::RegionOptions(), 1);
  // lerp, multiply, min, screen (color.rgb = ...; return color;), add (out parameter); not the sharpen
  // (B = 1 + Strength)
  CHECK(rw.size() == 5);
  if (rw.size() != 5) return;
  auto has = [&](const fx::SourceRewrite& r, const char* text) {
    for (const auto& ed : r.edits)
      for (const auto& l : ed.lines)
        if (l.find(text) != std::string::npos) return true;
    return false;
  };
  CHECK(rw[0].function == "LerpPS" && has(rw[0], "SrcBlend = ONE; DestBlend = SRCALPHA;") &&
        has(rw[0], "float4 LerpPS(") && has(rw[0], "return float4("));
  CHECK(rw[1].function == "VignettePS" && has(rw[1], "SrcBlend = DESTCOLOR; DestBlend = ZERO;"));
  CHECK(rw[2].function == "DarkenPS" && has(rw[2], "BlendOp = MIN;"));
  CHECK(rw[3].function == "ScreenPS" && has(rw[3], "SrcBlend = ONE; DestBlend = INVSRCCOLOR;") && has(rw[3], "return float4("));
  CHECK(rw[4].function == "AddPS" && has(rw[4], "SrcBlend = ONE; DestBlend = ONE;") && has(rw[4], "result = float4("));
  const fs::path out = fs::temp_directory_path() / "sopt-test-blend";
  std::string errors;
  const auto files = fx::writeVariants({}, out, errors, rw);
  CHECK(files.size() == 1 && errors.empty());
  for (const char* on : {"0", "1"}) {
    fx::LoadOptions l2;
    l2.macros.emplace_back("SOPT_GROUP", on);
    std::string err2;
    auto e2 = fx::loadEffect(out / "sopt_blend.fx", l2, err2);
    CHECK(e2 != nullptr);
    if (!err2.empty()) std::printf("  %s\n", err2.c_str());
    // With the switch on, three passes blend.
    if (e2) {
      int blends = 0;
      for (const auto& t : e2->cg->mod().techniques)
        for (const auto& p : t.passes) blends += p.blend_enable[0];
      CHECK(blends == (on[0] == '1' ? 5 : 0));
    }
  }
  fs::remove_all(out);
}

TEST(fx_glsl) {
  // GLSL fragment shaders: in / out globals are the entry point's inputs and outputs, sampler2D
  // reads are fetches in their GLSL text keyed by the sampler, variants print as GLSL and the
  // header goes after #version.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_glsl.frag";
  fx::LoadOptions lo;
  lo.glsl = true;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  CHECK(e->glsl && e->hlsl);
  CHECK(fx::textureFactKey(*e, "__sopt_tex_uScene") == "sopt_glsl.frag texture uScene");
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* w = regionOn(regions, 21, true);
  CHECK(w != nullptr);
  if (w) {
    CHECK(w->glsl);
    const int k = inputNamed(*w, "texture(uScene, vUv + vec2(uTexel.x, 0.0)).xyz");
    CHECK(k >= 0 && w->facts[k].fetch && w->facts[k].key == "sopt_glsl.frag texture uScene");
  }
  const fx::Region* v = regionOn(regions, 22);
  CHECK(v != nullptr);
  if (!v) return;
  const int k = inputNamed(*v, "vUv.x");
  CHECK(k >= 0 && !v->facts[k].assumed && v->prog.inputs[k].lo == 0.0 && v->prog.inputs[k].hi == 1.0);
  CHECK(toGlsl(v->prog.target, v->prog.inputs) == "fract(vUv.x * 0.5) * 2.0 + 1.0 - fract(vUv.x * 0.5) * 2.0");

  // GLSL printing: names, mad / rcp / saturate written out, scalars GLSL does not broadcast.
  const std::vector<InputDecl> in = {{"a", -4, 4, 0, Type::Float3}, {"s", -4, 4, 0, Type::Float}};
  auto glsl = [&](const char* t) { return toGlsl(parseExpr(t, in), in); };
  CHECK(glsl("lerp(a, frac(a), s)") == "mix(a, fract(a), s)");
  CHECK(glsl("pow(a, s)") == "pow(a, vec3(s))");
  CHECK(glsl("mad(a, s, 0.5) * 2.0") == "(a * s + 0.5) * 2.0");
  CHECK(glsl("saturate(rsqrt(a)) + rcp(s + 1.0)") == "clamp(inversesqrt(a), 0.0, 1.0) + 1.0 / (s + 1.0)");
  CHECK(glsl("float3(round(s), 1.0, 2.0)") == "vec3(roundEven(s), 1.0, 2.0)");
  CHECK(glsl("s < 0.5 ? a : s") == "s < 0.5 ? a : vec3(s)");

  fx::RegionResult rr;
  rr.region = *v;
  fx::Variant var;
  var.expr = parseExpr("1.0", {});
  var.text = "1.0";
  var.cost = 0;
  var.klass = Klass::BitExact;
  rr.variants.push_back(var);
  const fs::path out = fs::temp_directory_path() / "sopt_test_glsl_out";
  std::error_code ec;
  fs::remove_all(out, ec);
  std::string errors;
  const auto files = fx::writeVariants({rr}, out, errors);
  CHECK(errors.empty() && files.size() == 1);
  std::ifstream f(out / file.filename());
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(ss.str().rfind("#version 410 core\n// Variants generated by sopt", 0) == 0);
  CHECK(ss.str().find("    float v = 1.0;") != std::string::npos);
  for (const char* all : {"0", "1"}) {
    fx::LoadOptions lv = lo;
    lv.macros.emplace_back("SOPT_GROUP", all);
    CHECK(fx::loadEffect(out / file.filename(), lv, err) != nullptr);
  }
  fs::remove_all(out, ec);
}

TEST(fx_easy_mode) {
  // Easy mode (owner, 2026-10-08): one recommended variant per region (safe picks), written in directly
  // (clean) or behind switches that default to it.
  const fs::path file = fs::path(SOPT_TESTS_DIR) / "fx" / "sopt_glsl.frag";
  fx::LoadOptions lo;
  lo.glsl = true;
  std::string err;
  auto e = fx::loadEffect(file, lo, err);
  CHECK(e != nullptr);
  if (!e) return;
  fx::SkipCount sk;
  const auto regions = fx::extractRegions(*e, nullptr, fx::RegionOptions(), sk);
  const fx::Region* v = regionOn(regions, 22);
  CHECK(v != nullptr);
  if (!v) return;
  auto variant = [](const char* text, Klass k, int amd) {
    fx::Variant var;
    var.expr = parseExpr(text, {});
    var.text = text;
    var.klass = k;
    var.amd = amd;
    return var;
  };
  fx::RegionResult rr;
  rr.region = *v;
  rr.targetAmd = 5;
  rr.variants = {variant("2.0", Klass::LessAccurate, 1), variant("3.0", Klass::Within, 6),
                 variant("1.0", Klass::BitExact, 2), variant("4.0", Klass::Accurate, 1)};
  std::vector<fx::RegionResult> results = {rr};
  std::vector<fx::SourceRewrite> rewrites;
  fx::easyPicks(results, rewrites, fx::EasyOptions{});
  CHECK(results[0].variants.size() == 1 && results[0].variants[0].text == "1.0");  // not less accurate / slower / too exact
  std::vector<fx::RegionResult> tooExact = {rr};
  fx::EasyOptions eo;
  eo.tooExact = true;
  fx::easyPicks(tooExact, rewrites, eo);
  CHECK(tooExact[0].variants.size() == 1 && tooExact[0].variants[0].text == "4.0");
  // Identical results only (owner, 2026-10-25): a faster "within budget" variant gives way to the bit-exact one; and a
  // pick fxc compiles to the original's code is a change of style only, never picked.
  fx::RegionResult rw = rr;
  rw.variants = {variant("3.0", Klass::Within, 1), variant("1.0", Klass::BitExact, 2)};
  std::vector<fx::RegionResult> within = {rw}, identical = {rw}, same = {rw};
  fx::easyPicks(within, rewrites, fx::EasyOptions{});
  CHECK(within[0].variants.size() == 1 && within[0].variants[0].text == "3.0");
  fx::EasyOptions io;
  io.identicalOnly = true;
  fx::easyPicks(identical, rewrites, io);
  CHECK(identical[0].variants.size() == 1 && identical[0].variants[0].text == "1.0");
  same[0].variants[0].dxbcSame = true;
  fx::easyPicks(same, rewrites, fx::EasyOptions{});
  CHECK(same[0].variants.size() == 1 && same[0].variants[0].text == "1.0");
  // A guessed (likely) range: nothing in easy mode, not every variant one after another (SuperDepth3D.fx, 2026-10-24).
  std::vector<fx::RegionResult> guessed = {rr};
  if (guessed[0].region.facts.empty()) guessed[0].region.facts.resize(1);
  guessed[0].region.facts[0].likely = true;
  fx::easyPicks(guessed, rewrites, fx::EasyOptions{});
  CHECK(guessed[0].variants.empty());
  // Same on the chosen card, faster on some GPU families (owner, 2026-10-09): taken only when the Steam-share
  // weighted change is negative; among equals the one that helps the world most.
  {
    const size_t n = fx::platforms().size();
    fx::RegionResult other = rr;
    other.targetAmd = -1;
    other.targetPlatform.assign(n, 10);
    auto cross = [&](const char* text, double world, int slowerAt) {
      fx::Variant var = variant(text, Klass::BitExact, -1);
      var.otherGpus = true;
      var.platform.assign(n, 8);
      if (slowerAt >= 0) var.platform[static_cast<size_t>(slowerAt)] = 12;
      var.world = world;
      return var;
    };
    other.variants = {cross("5.0", 2.0, 0), cross("6.0", -1.0, 1), cross("7.0", -3.0, 2)};
    std::vector<fx::RegionResult> picks = {other};
    fx::easyPicks(picks, rewrites, fx::EasyOptions{});
    if (!fx::shareSurvey().empty())
      CHECK(picks[0].variants.size() == 1 && picks[0].variants[0].text == "7.0");
    else
      CHECK(picks[0].variants.empty());  // without survey data, no family may get slower
    other.variants = {cross("8.0", 1.0, -1)};  // slower nowhere: always fine
    picks = {other};
    picks[0].variants[0].world = -1.0;
    fx::easyPicks(picks, rewrites, fx::EasyOptions{});
    CHECK(picks[0].variants.size() == 1);
  }
  const fs::path out = fs::temp_directory_path() / "sopt_test_easy_out";
  std::error_code ec;
  for (const bool clean : {true, false}) {
    fs::remove_all(out, ec);
    fx::WriteOptions wo;
    wo.clean = clean;
    wo.allOn = !clean;
    std::string errors;
    CHECK(fx::writeVariants(results, out, errors, {}, wo).size() == 1 && errors.empty());
    std::ifstream f(out / file.filename());
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    CHECK(s.rfind("#version 410 core\n// Optimized by SweetOpt", 0) == 0);
    CHECK(s.find("    float v = 1.0;") != std::string::npos);
    CHECK((s.find("SOPT_") == std::string::npos) == clean);
    CHECK(clean || s.find("#define SOPT_GROUP 1") != std::string::npos);
    CHECK(fx::loadEffect(out / file.filename(), lo, err) != nullptr);
  }
  fs::remove_all(out, ec);
}

namespace {

void writeText(const std::filesystem::path& p, const std::string& text) {
  std::ofstream f(p, std::ios::binary);
  f << text;
}

}  // namespace

TEST(run_cache_round_trip) {
  std::string err;
  const auto dir = sopt::makeWorkDir("", "sopt-test-cache-", err);
  const auto path = dir / "sub" / "sopt-cache.txt";
  fx::RunCache c;
  c["1 |in0 + in0"].push_back({"k1", {"in0 * 2.0", "mad(in0, 2.0, 0.0)"}});
  c["1 |in0 + in0"].push_back({"k2", {}});
  fx::saveRunCache(path, c);
  fx::RunCache r = fx::loadRunCache(path);
  CHECK(r.size() == 1 && r["1 |in0 + in0"].size() == 2);
  CHECK(r["1 |in0 + in0"][0].key == "k1" && r["1 |in0 + in0"][0].cands.size() == 2);
  CHECK(r["1 |in0 + in0"][1].cands.empty());
  // Windows line ends, and an entry cut off by a crash: the complete ones stay.
  writeText(path, "shape a\r\nkey k\r\ncand x\r\nend\r\nshape b\nkey k2\ncand y\n");
  r = fx::loadRunCache(path);
  CHECK(r.size() == 1 && r["a"][0].cands[0] == "x");
  CHECK(fx::loadRunCache(dir / "missing.txt").empty());
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

// The previous run's candidates are verified again: a wrong one is not accepted, and one over inputs the region does not
// have is left out (2026-10-25: it read past the points, a crash on Linux).
TEST(previous_candidates_are_verified_again) {
  const Program p = parseProgram("input x : float in [0, 1]\noutput r = x + x + x\nbudget r : rel 1e-6\n");
  const std::vector<InputDecl> two = {{"x", 0.0, 1.0, 0}, {"y", 0.0, 1.0, 0}};
  Options opt;
  opt.secondSearch = false;
  opt.search.timeLimitSec = 1;
  opt.previousOnly = true;
  opt.previous = {parseExpr("x * 3.0", two), parseExpr("x * 4.0", two), parseExpr("x * y", two)};
  const RunResult res = optimize(p, opt);
  bool right = false;
  for (const auto& a : res.accepted) {
    right = right || a.text.find("3") != std::string::npos;
    CHECK(a.text.find("4") == std::string::npos);
    CHECK(a.text.find("y") == std::string::npos);
  }
  CHECK(right);
}

// --bound-recheck: an earlier find that passes the quick check sets the bound the search starts under (here one that is
// wrong only for x within 0.0002 of 0.4337, which 64 quick points miss and full verification finds); when nothing that
// holds is that cheap, the search runs once more without the bound. This checks that it does and that the result holds;
// what it gains is the corpus' job (here the target's own parts reach the answer under the bound too).
TEST(keep_accepted_and_bound_profiles_hold) {
  // Both flags on: the same answer on a small search (the code runs and holds; gains are measured on the corpus).
  const Program p = parseProgram("input x : float in [0, 1]\ninput y : float in [0, 1]\n"
                                 "output r = x * y + x * y + x\n");
  auto best = [&](bool on) {
    Options opt;
    opt.secondSearch = false;
    opt.search.timeLimitSec = 1;
    opt.keepAccepted = on;
    opt.search.boundProfiles = on;
    const RunResult res = optimize(p, opt);
    uint32_t c = 0;
    for (const auto& a : res.accepted)
      if (a.klass != Klass::LessAccurate && (c == 0 || a.cost < c)) c = a.cost;
    return c;
  };
  const uint32_t off = best(false), on = best(true);
  CHECK(off != 0 && on == off);
}

TEST(bound_recheck_withdraws_a_failed_bound) {
  const Program p = parseProgram("input x : float in [0, 1]\ninput y : float in [0, 1]\n"
                                 "output r = max(abs(x * 3.0 - 1.3011), 0.0006) * (y + y) * 0.5\n");
  auto best = [&](bool recheck, uint32_t* rechecks) {
    Options opt;
    opt.secondSearch = false;
    opt.search.timeLimitSec = 2;
    opt.library = opt.subtrees = opt.cuts = false;
    opt.seeds = opt.refine = 1;
    opt.boundRecheck = recheck;
    opt.stage2Points = 64;
    opt.cancelPoints = false;  // or x = 0.4337 is a verification point of the quick check
    opt.previous = {parseExpr("abs(x * 3.0 - 1.3011) * y", p.inputs)};
    const RunResult res = optimize(p, opt);
    CHECK(res.previousBest != 0);  // the wrong form did set the bound
    uint32_t c = 0;
    for (const auto& a : res.accepted) {
      CHECK(a.text.find("max") != std::string::npos);
      if (c == 0 || a.cost < c) c = a.cost;
    }
    *rechecks = res.boundRechecks;
    return c;
  };
  uint32_t off = 0, on = 0;
  const uint32_t without = best(false, &off), with = best(true, &on);
  CHECK(off == 0 && on == 1);
  CHECK(with != 0 && (without == 0 || with <= without));
}

TEST(culprit_switch_of_a_parse_error) {
  std::string err;
  const auto dir = sopt::makeWorkDir("", "sopt-test-culprit-", err);
  const std::map<std::string, std::string> where = {{"SOPT_A", ""}, {"SOPT_B", ""}};
  for (const std::string eol : {"\n", "\r\n"}) {
    const auto file = dir / "t.fx";
    writeText(file, "#if SOPT_A" + eol + "a" + eol + "#endif" + eol +       // 1-3
                        "#if SOPT_B" + eol + "#if OTHER" + eol + "b" + eol +  // 4-6
                        "#endif" + eol + "c" + eol + "#endif" + eol +         // 7-9
                        "d" + eol +                                           // 10
                        "#if SOPT_AB" + eol + "e" + eol + "#endif" + eol +    // 11-13
                        "#if X" + eol + "#elif SOPT_A" + eol + "f" + eol);    // 14-16
    auto at = [&](int line) { return file.generic_string() + "(" + std::to_string(line) + ", 1): error X"; };
    CHECK(fx::culpritSwitch(at(2), where) == "SOPT_A");
    CHECK(fx::culpritSwitch(at(6), where) == "SOPT_B");  // the #if around it that tests a switch
    CHECK(fx::culpritSwitch(at(8), where) == "SOPT_B");
    CHECK(fx::culpritSwitch(at(10), where).empty());      // closed: none of them
    CHECK(fx::culpritSwitch(at(12), where).empty());      // another name
    CHECK(fx::culpritSwitch(at(16), where) == "SOPT_A");
  }
  CHECK(fx::culpritSwitch("no position here", where).empty());
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

TEST(driver_statistics_file) {
  std::string err;
  const auto dir = sopt::makeWorkDir("", "sopt-test-stats-", err);
  const auto csv = dir / "stats.csv";
  const std::string text =
      "# gpu: Intel Foo\n# vendor: 0x8086\nshader,executable,statistic,value\n"
      "n_0,Vertex,Instruction Count,50\nn_0,Fragment,Instruction Count,12\nn_0,,compiled,yes\n"
      "n_1,Vertex,Instruction Count,70\nn_1,\"Last, one\",Instruction Count,7\n"
      "n_2,Vertex,Register Count,3\n";
  writeText(csv, text);
  DriverStats ds;
  CHECK(!loadDriverStats(csv, ds, err));  // the manifest belongs to it
  writeText(dir / "manifest.txt", "n_0\tt.fx:3\torig\r\nn_1\tt.fx:3\tx * 3.0\n");
  ds = DriverStats();
  err.clear();
  CHECK(loadDriverStats(csv, ds, err));
  CHECK(ds.vendor == 0x8086 && ds.gpu == "Intel Foo" && ds.compiled["n_0"]);
  CHECK(ds.byKey[driverKey("dir/t.fx", 3, "orig")] == "n_0");
  CHECK(driverCost(ds, "n_0") == 12);  // the pixel shader
  CHECK(driverCost(ds, "n_1") == 7);   // not named: the last one
  CHECK(driverCost(ds, "n_2") == -1);  // no instruction count
  CHECK(driverCost(ds, "missing") == -1);
  ds.vendor = 0x10DE;
  CHECK(driverCost(ds, "n_0") == -1);  // only Intel counts so far
  CHECK(!loadDriverStats(dir / "missing.csv", ds, err));
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}
