#include <algorithm>
#include <cmath>
#include <string>

#include "ir/eval.hpp"
#include "ir/parser.hpp"
#include "search/driver.hpp"
#include "test.hpp"
#include "verify/bound.hpp"
#include "verify/exact.hpp"
#include "verify/points.hpp"
#include "verify/problems.hpp"
#include "verify/verify.hpp"

using namespace sopt;

namespace {

Metrics check(const Program& p, const char* cand) {
  const PointSet ps = makeRandomPoints(p, 1u << 16, 7, true);
  return compare(p, parseExpr(cand, p.inputs), ps, kProfileRef, 1);
}

}  // namespace

TEST(accuracy_exact_values) {
  Program p = parseProgram("input a : float in [1, 2]\noutput r = a / 3.0 + a * a\nbudget r : rel 1e-6\n");
  const PointSet ps = makeRandomPoints(p, 64, 3, true);
  const std::vector<double> x = evalExactAll(p.target, ps);
  for (size_t i = 0; i < ps.size(); ++i) {
    const double a = ps.cols[0][i];
    CHECK(std::fabs(x[i] - (a / 3.0 + a * a)) <= 1e-15 * x[i]);
  }
}

TEST(accuracy_exact_undefined) {
  // rgb2hsv's lerp(c, y, step(c, y)) / (.. + 1e-10) at y = -1e-10 (Glitch.fx, 2026-11-10): float rounding makes
  // the original finite (c + (y - c) = 0), exact math divides by zero. lerp must be exact at t = 1 for that.
  Program p = parseProgram("input c : float in [-1000, 1000]\ninput y : float in [-1000, 1000]\n"
                           "output r = 1.0 / (lerp(c, y, step(c, y)) + 1e-10)\nbudget r : rel 1e-6\n");
  PointSet ps;
  ps.cols.resize(2);
  ps.add({-606.31f, -1e-10f});
  CHECK(std::isinf(evalExactAll(p.target, ps)[0]));
  const Expr cand = parseExpr("1.0 / (max(c, y) + 1e-10)", p.inputs);
  p.budget.exactUndefined = false;  // --no-exact-undefined
  CHECK(!compare(p, cand, ps, kProfileRef, 1).pass);
  p.budget.exactUndefined = true;  // default: such points are don't-care
  CHECK(compare(p, cand, ps, kProfileRef, 1).pass);
}

TEST(accuracy_rule_depth) {
  // ReShade's reversed depth linearization: the float32 original is off by up to 4e-4
  // from exact math at F = 10000. The cancellation-free rewrite (1 - t) / (1 + (F - 1) t)
  // is off by ~1.5e-7; the partial fraction form shipped earlier is not accepted any more
  // (relative error near t = 1, where the value goes to 0).
  Program p = parseProgram(
      "input t : float in [0, 1] grid 16777215\n"
      "input F : const float in [100, 10000] = 1000\n"
      "output r = (1.0 - t) / (F - (1.0 - t) * (F - 1.0))\n"
      "budget r : rel 1e-6\n");
  // The original cancels near t = 0 (F - (1 - t)(F - 1) ~ 1), so its error scale there is
  // large and the rewrite is within the budget of it (relBase), rule or not.
  const char* rewrite = "(t - 1.0) * rcp(mad(t, 1.0 - F, -1.0))";
  const Metrics m = check(p, rewrite);
  CHECK(m.pass && m.exactAbs < 1e-6);
  const Metrics orig = check(p, "(1.0 - t) / (F - (1.0 - t) * (F - 1.0))");
  CHECK(orig.exactAbs > 1e-4);
  const char* partial = "mad(rcp(t + rcp(F - 1.0)), F / ((F - 1.0) * (F - 1.0)), rcp(1.0 - F))";
  CHECK(!check(p, partial).pass);
  p.budget.vsExact = false;
  CHECK(check(p, rewrite).pass);
  CHECK(!check(p, partial).pass);
}

TEST(error_scale_budget) {
  // Rel budgets are relative to max(|t|, the original's error scale): absolute-like where the
  // original itself cancels (XOR x + y - 2xy near 0), relative where the small value is
  // computed exactly (t * (1 - t) near t = 1).
  Program x = parseProgram("input x : float in [0, 2.5]\ninput y : float in [0, 2.5]\n"
                           "output r = dot(float4(-x, -x, x, y), float4(y, y, 1.0, 1.0))\nbudget r : rel 1e-6\n");
  CHECK(check(x, "mad(x, 1.0 - (y + y), y)").pass);
  Program t = parseProgram("input t : float in [0, 1]\noutput r = t * (1.0 - t)\nbudget r : rel 1e-6\n");
  CHECK(!check(t, "t - t * t").pass);
}

TEST(accuracy_loose) {
  Program p = parseProgram("input a : float in [0, 1]\noutput r = a * 3.0\nbudget r : abs 1e-6\n");
  p.budget.loose = 100;
  const Metrics near = check(p, "a * 3.00001");  // error 1e-5: within 100x the budget
  CHECK(!near.pass && near.loosePass);
  CHECK(classify(p, parseExpr("a * 3.00001", p.inputs), near) == Klass::LessAccurate);
  const Metrics far = check(p, "a * 3.001");     // error 1e-3
  CHECK(!far.pass && !far.loosePass);
  // Exact budgets have neither the rule nor loose candidates.
  p.budget.kind = Budget::Kind::Exact;
  CHECK(!check(p, "a * 3.00001").loosePass);
}

TEST(problem_ranges) {
  // iMMERSE LAUNCHPAD radius_scale; the second rewrite divides by 0.01 * F - 2.0,
  // which is 0 at F = 200: NaN there, fine everywhere else.
  Program p = parseProgram(
      "input F : const float in [100, 10000] = 1000\n"
      "input R : float in [0, 1]\n"
      "output r = (0.5 + F * 0.01 * saturate(R)) / 50.0 * 0.15\n"
      "budget r : rel 1e-6\n");
  const Expr good = parseExpr("mad(R, 0.15 / (50.0 / F / 0.01), 0.0015)", p.inputs);
  CHECK(findProblemRanges(p, good, false).empty());
  const Expr pole = parseExpr(
      "mad(mad(R, 2.0 / (0.01 * F - 2.0), R), (0.01 * F - 2.0) * 0.15 / 50.0, 0.0015000001)", p.inputs);
  const auto probs = findProblemRanges(p, pole, false);
  CHECK(probs.size() == 1);
  if (probs.size() == 1) {
    // At the next float above 200 the result is finite but far off.
    CHECK(probs[0].input == 0 && probs[0].lo == 200.0 && probs[0].notFinite);
    CHECK(probs[0].hi == static_cast<double>(std::nextafter(200.0f, 1e9f)));
    CHECK(describeProblems(p, probs) == "fails at F = [200, 200.00002] (NaN/inf at some), fine on [100, 200) and (200.00002, 10000]");
  }
  // The original has the same pole: not a problem of the candidate.
  Program q = parseProgram("input x : float in [0, 1]\noutput r = 1.0 / (x - 0.25)\nbudget r : rel 1e-6\n");
  CHECK(findProblemRanges(q, parseExpr("rcp(x - 0.25)", q.inputs), false).empty());
  // A domain edge: sqrt of a negative value on part of the range.
  Program s = parseProgram("input x : float in [0, 4]\noutput r = abs(x - 1.0)\nbudget r : abs 1e-3\n");
  const auto sq = findProblemRanges(s, parseExpr("sqrt((x - 1.0) * (x - 1.0))", s.inputs), false);
  CHECK(sq.empty());  // never negative
}

TEST(problem_ranges_depth) {
  // ReShade.fxh's reversed depth on the far plane's hard limits [1, ...]. The partial
  // fraction rewrite shipped earlier fails near t = 1 for every F (relative error, GPU rcp);
  // the cancellation-free form (accuracy variant) is fine everywhere, F = 1 included.
  Program p = parseProgram(
      "input t : float in [0, 1] grid 16777215\n"
      "input F : const float in [1, 10000] = 1000\n"
      "output r = (1.0 - t) / (F - (1.0 - t) * (F - 1.0))\n"
      "budget r : rel 1e-6\n");
  const Expr old = parseExpr("mad(rcp(t + rcp(F - 1.0)), rcp(F - (2.0 - rcp(F))), rcp(1.0 - F))", p.inputs);
  const auto probs = findProblemRanges(p, old, false);
  CHECK(!probs.empty() && probs[0].lo == 1.0);
  CHECK(findProblemRanges(p, parseExpr("(t - 1.0) * rcp(mad(t, 1.0 - F, -1.0))", p.inputs), false).empty());
}

// Less accurate candidates beyond maxLoose are not checked by V2 (2026-11-01: k + k * k * 1e-05 with k a float on
// [0.25, 0.75], 12.6M points, ran V2 for seconds on every one of them; here a small domain).
TEST(v2_skips_dropped_loose) {
  Program p = parseProgram("input k : float in [0.25, 0.2505]\noutput r = k + k * k * 1e-05\nbudget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.loose = 100;
  opt.maxLoose = 1;
  opt.v1Points = 1u << 14;
  opt.search.timeLimitSec = 0.5;
  const RunResult r = optimize(p, opt);
  CHECK(r.v2Points > 0);
  CHECK(r.v2Checks <= r.iterations * opt.v2Candidates + r.rejectedV2);
  std::printf("  v2: %llu checks, %zu accepted\n", static_cast<unsigned long long>(r.v2Checks), r.accepted.size());
}

TEST(noise_not_replaced) {
  // Hash noise: float32 sin of large arguments has nothing to do with exact math (the
  // original is off by up to 1), so neither the accuracy rule nor the error-scale floor may
  // apply; otherwise 0.0, uv.x or uv.y pass as "less accurate" (corpus 2026-09-27).
  Program p = parseProgram(
      "input uv : float2 in [0, 1]\n"
      "output r = frac(sin(dot(uv, float2(23.2345, 84.1234))) * 56758.95)\n"
      "budget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.search.model = costModelByName("rdna3");
  opt.v1Points = 1u << 16;
  opt.loose = 100;
  opt.search.timeLimitSec = 1.0;
  opt.search.maxBank = 200000;
  const RunResult r = optimize(p, opt);
  CHECK(r.exactOff);
  for (const auto& a : r.accepted) CHECK(a.cost >= r.targetCost);
  // Ordinary expressions keep the rules.
  Program q = parseProgram("input t : float in [0, 1]\noutput r = t * (1.0 - t)\nbudget r : rel 1e-6\n");
  opt.search.timeLimitSec = 0.5;
  CHECK(!optimize(q, opt).exactOff);
}

TEST(threshold_points) {
  // ASCII.fx with a wide derived range: moving the threshold 4 * quant to 0.25 changes the
  // result only for gray in [0.25, 4 * quant), which uniform samples of [-1.3, 25600] miss.
  Program p = parseProgram(
      "input gray : float in [-1.29945, 25600.3]\ninput quant : float in [0.0625, 0.0769231]\n"
      "output r = gray < 4.0 * quant ? 5136.0 : 5200.0\nbudget r : rel 1e-6\n");
  CHECK(!check(p, "gray < 0.25 ? 5136.0 : 5200.0").pass);
  CHECK(check(p, "gray < quant * 4.0 ? 5136.0 : 5200.0").pass);
  // The same for a min bound and step.
  Program q = parseProgram(
      "input x : float in [-100, 100000]\ninput c : float in [0.5, 0.6]\n"
      "output r = min(x, c * 2.0) + step(c, x)\nbudget r : rel 1e-6\n");
  CHECK(!check(q, "min(x, 1.0) + step(c, x)").pass);
  CHECK(!check(q, "min(x, c * 2.0) + step(0.5, x)").pass);
}

TEST(search_one_finite_point) {
  // potatoFX's pCamera.fx (2026-10-20): acos(sqrt(1 - x*x - y*y)) / f on [-1000, 1000] is finite at one test
  // point only; the top-down pass read past its arrays on its second level and crashed sopt-fx.
  Program p = parseProgram("input x : float in [-1000, 1000]\ninput y : float in [-1000, 1000]\n"
                           "input f : float in [-1000, 1000]\noutput r = acos(sqrt(1.0 - x * x - y * y)) / f\n"
                           "budget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.search.timeLimitSec = 1.0;
  const RunResult r = optimize(p, opt);
  CHECK(r.targetCost > 0);
}

TEST(round_half) {
  CHECK(roundHalf(1.0f) == 1.0f);
  CHECK(roundHalf(1.0f + std::ldexp(1.0f, -11)) == 1.0f);  // a tie: to even
  CHECK(roundHalf(1.0f + 3.0f * std::ldexp(1.0f, -11)) == 1.0f + std::ldexp(1.0f, -9));
  CHECK(roundHalf(65519.0f) == 65504.0f && std::isinf(roundHalf(65520.0f)) && roundHalf(-65520.0f) < 0.0f);
  CHECK(roundHalf(std::ldexp(1.0f, -25)) == 0.0f && roundHalf(3.0f * std::ldexp(1.0f, -25)) == std::ldexp(1.0f, -23));
}

// min16float regions: a candidate fine in float32 that overflows at half precision fails the half check
// (driver.cpp); one that only rounds differently passes.
TEST(half_profile) {
  Program p = parseProgram("input x : float in [0, 100]\ninput y : float in [0, 1]\n"
                           "output r = x * y + x\nbudget r : rel 1e-6\n");
  p.half = true;
  const PointSet ps = makeRandomPoints(p, 4096, 5, true);
  std::vector<double> scale;
  const std::vector<double> exact = evalExactAll(p.target, ps, &scale);
  for (double& s : scale) s *= 8192.0;
  Program h = p;
  h.budget = halfBudget(p.budget);
  const std::vector<float> t = evalAll(p.target, ps, kProfileHalf);
  auto half = [&](const char* c) { return compare(h, parseExpr(c, p.inputs), ps, kProfileHalf, 1, &t, &exact, &scale); };
  CHECK(compare(p, parseExpr("(x * 1000.0) * (y + 1.0) * 0.001", p.inputs), ps, kProfileRef, 1).loosePass);
  CHECK(!half("(x * 1000.0) * (y + 1.0) * 0.001").loosePass);
  CHECK(half("x * (y + 1.0)").pass);
}

// An integer input (frontend: int math as integer ops) is sampled as whole numbers in its range, stored as their bits.
TEST(uint_input_points) {
  Program p;
  InputDecl d;
  d.name = "s";
  d.lo = -3.0;
  d.hi = 16.0;
  d.grid = 19;
  d.type = Type::Uint;
  p.inputs = {d};
  ExprBuilder b;
  p.target = b.finish(b.op(Op::IToF, b.input(0, Type::Uint)));
  const PointSet ps = makeRandomPoints(p, 512, 3, true);
  const std::vector<float> v = evalAll(p.target, ps, kProfileRef);
  bool whole = true, neg = false, top = false;
  for (const float x : v) {
    whole = whole && x == std::floor(x) && x >= -3.0f && x <= 16.0f;
    neg = neg || x < 0.0f;
    top = top || x == 16.0f;
  }
  CHECK(whole && neg && top);
}


// A small marker (Smart_Sharp.fx:690-692): random points never land in its window, so 0.0 passed as bit-exact
// (2026-11-08). The comparison boundary points land inside it, so 0.0 fails.
TEST(boundary_points_small_window) {
  Program p = parseProgram("input u : float2 in [0, 1]\ninput q : float2 in [0.2, 0.8]\n"
                           "output r = (abs(u.x - q.x) < 0.003 && abs(u.y - q.y) < 0.005) ? 1.0 : 0.0\nbudget r : exact\n");
  const PointSet ps = makeRandomPoints(p, 4096, 5, true);
  const std::vector<float> t = evalAll(p.target, ps, kProfileRef);
  CHECK(std::count(t.begin(), t.end(), 1.0f) > 0);
  CHECK(!compare(p, parseExpr("0.0", p.inputs), ps, kProfileRef, 1).pass);
}

// Wide inputs: the values around 1 matter, and uniform samples of [-1000, 1000] hardly ever are there; where they are,
// the original's own rounding error is as large (Fresnel in a ray tracing sample, 2026-12-28).
TEST(small_points_of_wide_inputs) {
  Program p = parseProgram("input f : float3 in [-1000, 1000]\ninput v : float3 in [-1000, 1000]\n"
                           "input n : float3 in [-1000, 1000]\n"
                           "output r = f + (1.0 - f) * pow(1.0 - saturate(dot(-v, n)), 5.0)\nbudget r : rel 1e-6\n");
  for (size_t count : {size_t{4096}, size_t{1} << 18}) {
    const PointSet ps = makeRandomPoints(p, count, 5, true);
    CHECK(!compare(p, parseExpr("f + (1.0 - f) * saturate(mad(dot(-v, n), -2.0, 1.0))", p.inputs), ps, kProfileRef, 1).pass);
  }
}

// A character drawn in a box (DLAA_Plus.fx:363): the box is a comparison window, the lit pixel inside it only floor
// steps. Out without the character passed as "more accurate" (2026-11-08); spread points inside the box reach the pixel.
TEST(boundary_points_inside_window) {
  Program p = parseProgram("input o : float in [0, 7]\ninput t : float2 in [0, 1]\ninput q : float2 in [0.02, 0.95]\n"
                           "input s : float2 in [0.012, 0.017]\n"
                           "output r = o + (step(0.0, min(((t - q) / s).x, ((t - q) / s).y)) - "
                           "step(1.0, max(((t - q) / s).x, ((t - q) / s).y))) * "
                           "(floor(((t - q) / s).x * 4.0) == 1.0 ? (floor(((t - q) / s).y * 5.0) == 0.0 ? 1.0 : 0.0) : 0.0)\n"
                           "budget r : rel 1e-6\n");
  const PointSet ps = makeRandomPoints(p, 4096, 5, true);
  CHECK(!compare(p, parseExpr("o", p.inputs), ps, kProfileRef, 1).pass);
}

// Timer % 1000 is off by a whole period at a few points only: not noise, whatever the seed. A hash is off nearly everywhere.
TEST(noise_share_ignores_rare_jumps) {
  Program fmod = parseProgram("input t : float in [0, 1e7]\noutput r = 1000.0 * frac(t * rcp(1000.0))\nbudget r : rel 1e-6\n");
  Program hash = parseProgram("input x : float in [0, 1e6]\noutput r = frac(sin(x * 12.9898) * 43758.5453)\nbudget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.previousOnly = true;
  opt.noiseShare = true;
  for (uint64_t seed : {1ull, 6ull, 7ull, 8ull}) {
    opt.seed = seed;
    CHECK(!optimize(fmod, opt).exactOff);
    CHECK(optimize(hash, opt).exactOff);
  }
}

// Integer parts are no noise: the float32 evaluator keeps a uint as its bit pattern, the exact one as its value.
TEST(noise_parts_skip_integers) {
  Program p = parseProgram("input x : float in [0, 1]\ninput y : float in [0, 1]\n"
                           "output r = y + float(uint(x * 255.0)) * 0.1\nbudget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.previousOnly = true;
  CHECK(!optimize(p, opt).exactOff);
}

// Budget::also (owner, 2026-11-16: a shared header's statement with each effect's budget): every budget must hold, in
// the point comparison, the proof and the search.
TEST(budget_also_every_budget_holds) {
  const Program rel = parseProgram("input x : float in [0, 10]\noutput r = x * 2.0\nbudget r : rel 2e-3\n");
  Budget abs;
  abs.kind = Budget::Kind::Abs;
  abs.eps = 0.01;
  Program onlyAbs = rel, both = rel;
  onlyAbs.budget = abs;
  both.budget.also.push_back(abs);
  // 0.1% off: fine relatively, 0.02 off at x = 10. 0.005 off: fine absolutely, far off relatively near 0.
  CHECK(check(rel, "x * 2.002").pass && !check(onlyAbs, "x * 2.002").pass && !check(both, "x * 2.002").pass);
  CHECK(!check(rel, "x * 2.0 + 0.005").pass && check(onlyAbs, "x * 2.0 + 0.005").pass && !check(both, "x * 2.0 + 0.005").pass);
  CHECK(check(both, "x * 2.0002").pass);
  // The proof needs both too (away from 0: a relative budget is not provable there).
  Program far = parseProgram("input x : float in [1, 10]\noutput r = x * 2.0\nbudget r : rel 2e-3\n");
  BoundOptions bo;
  bo.seconds = 1.0;
  CHECK(proveBound(far, parseExpr("x * 2.002", far.inputs), bo).proven);
  far.budget.also.push_back(abs);
  CHECK(!proveBound(far, parseExpr("x * 2.002", far.inputs), bo).proven);
  CHECK(proveBound(far, parseExpr("x * 2.0002", far.inputs), bo).proven);
  // The search: under the relative budget alone forms 0.1 off are found; with the absolute one none over 0.01.
  Program p = parseProgram("input x : float in [0, 100]\ninput y : float in [0, 1]\n"
                           "output r = x * 1.001 + y * 0.0001\nbudget r : rel 2e-3\n");
  auto worst = [](const Program& q) {
    Options opt;
    opt.secondSearch = false;
    opt.search.timeLimitSec = 1;
    double w = -1;
    for (const auto& a : optimize(q, opt).accepted) w = std::max(w, a.worst.maxAbs);
    return w;
  };
  CHECK(worst(p) > 0.05);
  p.budget.also.push_back(abs);
  CHECK(worst(p) <= 0.01);
}

// A hash added to a much larger value (VHSPro.fx:1607): within 10% of the sum's range, but its own part is noise.
TEST(noise_parts_find_small_hash) {
  Program p = parseProgram("input n : float in [0, 200]\ninput x : float in [0, 1e6]\n"
                           "output r = n + frac(sin(x * 12.9898) * 43758.5453) * 0.1\nbudget r : rel 1e-6\n");
  Options opt;
  opt.secondSearch = false;
  opt.previousOnly = true;
  CHECK(optimize(p, opt).exactOff);
  opt.noiseParts = false;
  CHECK(!optimize(p, opt).exactOff);
  // The hash's inner terms (x 43758) no longer set the sum's error scale once it is a noise node.
  uint32_t hash = 0;
  for (uint32_t k = 0; k < p.target.nodes.size(); ++k)
    if (p.target.nodes[k].op == Op::Frac) hash = k;
  const PointSet ps = makeRandomPoints(p, 256, 3, false);
  std::vector<double> loose, tight;
  const std::vector<uint32_t> nodes{hash};
  evalExactAll(p.target, ps, &loose);
  evalExactAll(p.target, ps, &tight, &nodes);
  double maxLoose = 0.0, maxTight = 0.0;
  for (size_t i = 0; i < loose.size(); ++i) maxLoose = std::max(maxLoose, loose[i]), maxTight = std::max(maxTight, tight[i]);
  CHECK(maxLoose > 1e4);
  CHECK(maxTight < 1e3);
}
