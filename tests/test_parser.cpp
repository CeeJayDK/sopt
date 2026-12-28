#include <string>

#include "ir/parser.hpp"
#include "test.hpp"

using namespace sopt;

namespace {

std::vector<InputDecl> abcx() {
  return {{"a", 0, 1, 0}, {"b", 0, 1, 0}, {"c", 0, 1, 0}, {"x", 0, 1, 0}};
}

std::string roundtrip(const char* s) { return toString(parseExpr(s, abcx()), abcx()); }

bool throws(const char* s) {
  try {
    parseExpr(s, abcx());
  } catch (const ParseError&) {
    return true;
  }
  return false;
}

bool programThrows(const char* s) {
  try {
    parseProgram(s);
  } catch (const ParseError&) {
    return true;
  }
  return false;
}

}  // namespace

// Lines shorter than the statement forms are errors, not reads past the line's tokens.
TEST(parser_short_lines) {
  CHECK(programThrows("input\n"));
  CHECK(programThrows("input x\n"));
  CHECK(programThrows("input x :\n"));
  CHECK(programThrows("input x : float in [0, 1]\noutput\n"));
  CHECK(programThrows("input x : float in [0, 1]\noutput r = x\nbudget r :\n"));
  CHECK(programThrows("input x : float in [0, 1]\noutput r = x\nbudget r : color8 maxdiff\n"));
  CHECK(!programThrows("input x : float in [0, 1]\noutput r = x\nbudget r : color8\n"));
}

TEST(parser_roundtrip) {
  CHECK(roundtrip("1.0 - (1.0 - a) * (1.0 - b)") == "1.0 - (1.0 - a) * (1.0 - b)");
  CHECK(roundtrip("a - (b - c)") == "a - (b - c)");
  CHECK(roundtrip("(a - b) - c") == "a - b - c");
  CHECK(roundtrip("a / (b * c)") == "a / (b * c)");
  CHECK(roundtrip("x >= 0.5 ? b : a") == "x >= 0.5 ? b : a");
  CHECK(roundtrip("lerp(a, b, step(0.5, x))") == "lerp(a, b, step(0.5, x))");
  CHECK(roundtrip("-(a + b)") == "-(a + b)");
  CHECK(roundtrip("a * -2.0") == "a * -2.0");
}

TEST(parser_constant_folding) {
  CHECK(roundtrip("a * (2.0 * 0.5)") == "a * 1.0");
  CHECK(roundtrip("-0.25 + a") == "a - 0.25");  // a + -c prints as a - c
  CHECK(roundtrip("saturate(1.5)") == "1.0");
}

// Intrinsics written out the way DXC lowers them.
TEST(parser_sugar) {
  CHECK(roundtrip("radians(a)") == "a * 0.017453292");
  CHECK(roundtrip("degrees(a)") == "a * 57.29578");
  CHECK(roundtrip("log10(a)") == roundtrip("log2(a) * 0.3010299956639812"));
  CHECK(roundtrip("tan(a)") == "sin(a) / cos(a)");
  CHECK(throws("cross(a, b)"));  // float3 only
  InputDecl u{"u", -1.0, 1.0, 0}, v{"v", -1.0, 1.0, 0};
  u.type = v.type = Type::Float3;
  const std::vector<InputDecl> in = {u, v};
  CHECK(toString(parseExpr("cross(u, v)", in), in) == toString(parseExpr("u.yzx * v.zxy - u.zxy * v.yzx", in), in));
}

TEST(needs_precise) {
  const std::vector<InputDecl> in = {{"a", -1e6, 1e6, 0}};
  CHECK(needsPrecise(parseExpr("(a + 12582912.0) - 12582912.0", in)));
  CHECK(needsPrecise(parseExpr("-12582912.0 + (12582912.0 + a)", in)));
  CHECK(needsPrecise(parseExpr("mad(a, 1000.0, 12582912.0) - 12582912.0", in)));
  CHECK(!needsPrecise(parseExpr("(a + 1.5) - 1.5", in)));             // too small to round to integers
  CHECK(!needsPrecise(parseExpr("(a + 12582912.0) - 8388608.0", in)));  // different constants
  CHECK(!needsPrecise(parseExpr("round(a)", in)));
}

TEST(parser_errors) {
  CHECK(throws("foo(a)"));
  CHECK(throws("a +"));
  CHECK(throws("q"));
  CHECK(throws("a ? b : c"));         // condition must be a comparison
  CHECK(throws("(a < b) + c"));       // bool used as float
}

TEST(parser_dag_cost_counts_shared_nodes_once) {
  const auto e = parseExpr("a * b + a * b", abcx());
  for (const CostModel* m : {&costGeneric(), &costRdna3()})
    CHECK(dagCost(e, *m) == (*m)[Op::Mul] + (*m)[Op::Add]);  // shared mul: no contraction
}

// Merged instructions (fuseBits): the merged op costs 1, the instruction it merges into its full cost.
TEST(cost_fused_instructions) {
  auto cost = [&](const char* s, const CostModel& m) { return dagCost(parseExpr(s, abcx()), m); };
  const CostModel& tu = costNvidiaTuring();
  const uint32_t u = tu[Op::AsUint], op2 = cost("asuint(a) ^ asuint(b)", tu) - 2 * u;  // one LOP
  // NVIDIA LOP3: any and / or / xor tree over 3 inputs is one instruction, the ops inside cost 1.
  CHECK(cost("(asuint(a) & asuint(b)) | asuint(c)", tu) == 3 * u + op2 + 1);
  CHECK(cost("((asuint(a) & asuint(b)) | (asuint(a) & asuint(c))) | (asuint(b) & asuint(c))", tu) == 3 * u + op2 + 4);
  CHECK(cost("(asuint(a) & asuint(b)) | (asuint(c) & asuint(x))", tu) == 4 * u + 3 * op2);  // 4 inputs: no group
  CHECK(cost("(asuint(a) ^ 4294967295u) & asuint(b)", tu) == 2 * u + op2 + 1);  // a not is no input
  // IADD3, LEA, IMAD.
  CHECK(cost("asuint(a) + asuint(b) + asuint(c)", tu) == 3 * u + tu[Op::UAdd] + 1);
  CHECK(cost("asuint(a) - asuint(b) + asuint(c)", tu) == 3 * u + tu[Op::USub] + 1);
  CHECK(cost("(asuint(a) << 3u) + asuint(b)", tu) == 2 * u + tu[Op::UShl] + 1);
  CHECK(cost("asuint(a) * asuint(b) + asuint(c)", tu) == 3 * u + tu[Op::UMul] + 1);
  CHECK(cost("(asuint(a) >> 5u) & 255u", tu) == u + tu[Op::UShr] + tu[Op::UAnd]);  // no BFE on Volta+
  CHECK(cost("(asuint(a) >> 5u) & 255u", costNvidiaPascal()) == u + costNvidiaPascal()[Op::UShr] + 1);
  CHECK(cost("(asuint(a) >> 5u) & 255u", costNvidiaAda()) == u + costNvidiaAda()[Op::UShr] + 1);  // Ada: BFE again
  // NVIDIA's free scale: after a multiply, 4 / 8 / 0.5 / 0.25 / 0.125; not 2 (fxc's add), 16, -4 or after an add.
  const uint32_t mul = tu[Op::Mul], add = tu[Op::Add];
  CHECK(cost("a * b * 4.0", tu) == mul + 1);
  CHECK(cost("a * b * 0.125", tu) == mul + 1);
  CHECK(cost("a * b * 2.0", tu) == 2 * mul);
  CHECK(cost("a * b * 16.0", tu) == 2 * mul);
  CHECK(cost("a * b * -4.0", tu) == 2 * mul);
  CHECK(cost("(a + b) * 4.0", tu) == add + mul);
  CHECK(cost("a * b * 4.0", costNvidiaBlackwell()) == 2 * costNvidiaBlackwell()[Op::Mul]);  // not measured yet
  // AMD (ACO): pairs from GFX9, xor3 from GFX10, bit select everywhere; no general 3-input logic.
  const CostModel& r2 = costAmdRdna2();
  const CostModel& g5 = costAmdGcn5();
  const uint32_t ur = r2[Op::AsUint];
  CHECK(cost("(asuint(a) & asuint(b)) | asuint(c)", r2) == 3 * ur + r2[Op::UOr] + 1);
  CHECK(cost("asuint(a) ^ asuint(b) ^ asuint(c)", r2) == 3 * ur + r2[Op::UXor] + 1);
  CHECK(cost("asuint(a) ^ asuint(b) ^ asuint(c)", g5) == 3 * g5[Op::AsUint] + 2 * g5[Op::UXor]);  // no v_xor3 on GCN
  CHECK(cost("(asuint(a) & asuint(b)) | ((asuint(a) ^ 4294967295u) & asuint(c))", r2) == 3 * ur + r2[Op::UOr] + 3);
  CHECK(cost("(asuint(a) + asuint(b)) << 2u", r2) == 2 * ur + r2[Op::UShl] + 1);
  // Intel: Gen9 merges nothing but bitfield extract; Xe2 has bfn and add3.
  const CostModel& g9 = costIntelGen9();
  CHECK(cost("(asuint(a) & asuint(b)) | asuint(c)", g9) == 3 * g9[Op::AsUint] + g9[Op::UAnd] + g9[Op::UOr]);
  CHECK(cost("(asuint(a) & asuint(b)) | asuint(c)", costIntelXe2()) ==
        3 * costIntelXe2()[Op::AsUint] + costIntelXe2()[Op::UOr] + 1);
}

// rdna3 context effects (CostModel::amdFolds): omod and three-operand min / max cost 1.
TEST(cost_amd_folds) {
  const CostModel& m = costRdna3();
  const CostModel& off = *withoutAmdFolds(&m);
  auto cost = [&](const char* s, const CostModel& model) { return dagCost(parseExpr(s, abcx()), model); };
  CHECK(cost("rcp(a) * 2.0", m) == 28u);   // v_rcp_f32 with omod
  CHECK(cost("rcp(a) * 2.0", off) == 31u);
  CHECK(cost("rcp(a) * -0.5", m) == 28u);
  CHECK(cost("rcp(a) * 3.0", m) == 31u);   // not an omod scale
  CHECK(cost("a * 2.0", m) == 4u);         // nothing to fold into
  CHECK(cost("(a + b) * 4.0", m) == 5u);
  CHECK(cost("a * 2.0 + b", m) == 5u);     // an fma, not an omod
  CHECK(cost("rcp(a) * 2.0 * rcp(a)", m) == 35u);  // shared rcp: no omod
  CHECK(cost("max(max(a, b), c)", m) == 6u);       // v_max3
  CHECK(cost("min(max(a, b), c)", m) == 6u);       // v_minmax / v_med3
  CHECK(cost("max(max(max(a, b), c), x)", m) == 11u);  // max3 + max
  CHECK(cost("max(max(a, b), c)", off) == 10u);
  // RDNA 2 / GCN 5: v_max3 / v_min3, but no v_minmax (CostModel::sameMinMaxOnly); omod as on rdna3.
  const CostModel& r2 = costAmdRdna2();
  CHECK(cost("max(max(a, b), c)", r2) == 5u);
  CHECK(cost("min(min(a, b), c)", r2) == 5u);
  CHECK(cost("min(max(a, b), c)", r2) == 8u);
  CHECK(cost("rcp(a) * 2.0", r2) == 11u);
  CHECK(cost("min(max(a, b), c)", costAmdTerascale2()) == 8u);  // no folds
}

// Divisions as the compilers lower them (divCosts; RGA and ptxas): one reciprocal per distinct divisor.
TEST(cost_shared_reciprocal) {
  const CostModel& m = costRdna3();
  std::vector<InputDecl> in = abcx();
  in.push_back({"v", 0, 1, 0, Type::Float3});
  in.push_back({"F", 1, 100, 0, Type::Float, true, 10.0});
  auto cost = [&](const char* s) { return dagCost(parseExpr(s, in), m, in); };
  const uint32_t div = m[Op::Div], mul = m[Op::Mul];
  CHECK(cost("a / b") == div);                              // a lone division: unchanged
  CHECK(cost("v / a") == div - mul + 3 * mul);              // float3 / float1: one rcp, three muls
  CHECK(cost("v / v") == m.opCost(Op::Div, 3));             // float3 / float3: three rcps
  CHECK(cost("a / x + b / x") == div + mul + m.fusedAdd);   // the second division reuses rcp(x)
  CHECK(cost("rcp(x) + a / x") == m[Op::Rcp] + mul + m.fusedAdd);  // ... and so does rcp(x)
  CHECK(cost("a / 3.0") == mul);                            // compile-time divisor: a multiply
  CHECK(cost("a / F") == mul);
  CHECK(dagCost(parseExpr("a / 3.0", in), m) == mul);
  // The reciprocal of a square root is one rsqrt; the sqrt counts only where something else reads it.
  const uint32_t rsq = m[Op::Rsqrt];
  CHECK(cost("1.0 / sqrt(x)") <= rsq + mul + 1);
  CHECK(cost("rcp(sqrt(x))") == rsq + 1);
  CHECK(cost("a / sqrt(x)") == rsq + 1 + mul);
  CHECK(cost("a / sqrt(x) + b / sqrt(x)") == rsq + 1 + 2 * mul + m.fusedAdd);
  CHECK(cost("rcp(sqrt(x)) + sqrt(x)") == rsq + m[Op::Sqrt] + m[Op::Add]);
  CHECK(cost("v / length(v)") == m.opCost(Op::Normalize, 3));
  CHECK(cost("sqrt(rcp(x))") == m[Op::Rcp] + m[Op::Sqrt]);  // two instructions on Intel and AMD
  CHECK(m.binaryCost(Op::Div, 3, 1) == div - mul + 3 * mul);
  CHECK(m.binaryCost(Op::Div, 3, 3) == m.opCost(Op::Div, 3));
}

// GCN 4 = GCN 5 with slower sin / cos, no packed fp16 and no GFX9 fused integer instructions (RX 590, RX 580).
TEST(cost_gcn4) {
  const CostModel &g4 = costAmdGcn4(), &g5 = costAmdGcn5();
  CHECK(costModelByName("amd-gcn4") == &g4);
  CHECK(g4[Op::Sin] == 32 && g4[Op::Cos] == 32);
  for (size_t i = 0; i < static_cast<size_t>(Op::Count); ++i)
    if (i != static_cast<size_t>(Op::Sin) && i != static_cast<size_t>(Op::Cos)) CHECK(g4.cost[i] == g5.cost[i]);
  CHECK(halfOpCost(g4, Op::Add, 3) == g4.opCost(Op::Add, 3));
  CHECK(halfOpCost(g5, Op::Add, 3) < g5.opCost(Op::Add, 3));
  CHECK((fuseBits(g4) & kFuseAdd3) == 0 && (fuseBits(g5) & kFuseAdd3) != 0);
  CHECK((fuseBits(g4) & kFuseBfi) != 0);
}

// min16float costs per family (HalfCosts, from OpBench): a win only where the hardware runs fp16 faster.
TEST(cost_half_precision) {
  const CostModel &gcn = costAmdGcn5(), &rdna3 = costRdna3(), &gen9 = costIntelGen9(), &turing = costNvidiaTuring(),
                  &maxwell = costNvidiaMaxwell2();
  CHECK(halfOpCost(gcn, Op::Add, 3) == 2 * gcn[Op::Add]);   // packed: two instructions for three components
  CHECK(halfOpCost(gcn, Op::Add, 1) == gcn[Op::Add]);       // one component: no gain
  CHECK(halfOpCost(gcn, Op::Rcp, 3) == gcn.opCost(Op::Rcp, 3));
  CHECK(halfOpCost(rdna3, Op::Add, 3) == rdna3.opCost(Op::Add, 3));  // no gain measured on RDNA 3
  CHECK(halfOpCost(gen9, Op::Mad, 1) < gen9[Op::Mad]);      // wider SIMD in fp16
  CHECK(halfOpCost(turing, Op::Rcp, 1) > turing[Op::Rcp]);  // slower transcendentals
  CHECK(halfOpCost(maxwell, Op::Mad, 3) == maxwell.opCost(Op::Mad, 3));
  CHECK(halfConvertCost(maxwell, 3) == 0u);                 // runs at 32 bits: nothing to convert
  CHECK(halfConvertCost(gcn, 3) == 3 * gcn[Op::Add]);
  CHECK(halfOpCost(gcn, Op::Floor, 3) == gcn.opCost(Op::Floor, 3));  // no fp16 data: fp32 cost
}

TEST(print_lerp) {
  // HLSL prints mad(b - a, t, a) as lerp(a, b, t), fxc's own expansion of lerp (2026-10-31); GLSL keeps the mad.
  const auto in = abcx();
  CHECK(toString(parseExpr("mad(b - a, c, a)", in), in) == "lerp(a, b, c)");
  CHECK(toString(parseExpr("mad(c, b - a, a)", in), in) == "lerp(a, b, c)");
  CHECK(toString(parseExpr("mad(b - a, c, b)", in), in) != "lerp(a, b, c)");
}

TEST(cost_contraction) {
  const CostModel& m = costRdna3();
  // Single-use mul (or div) under add/sub is one fma.
  CHECK(dagCost(parseExpr("a * b + c", abcx()), m) == m[Op::Mul] + m.fusedAdd);
  CHECK(dagCost(parseExpr("c - a * b", abcx()), m) == m[Op::Mul] + m.fusedAdd);
  CHECK(dagCost(parseExpr("a / b - c", abcx()), m) == m[Op::Div] + m.fusedAdd);
  CHECK(dagCost(parseExpr("a * b + a * c", abcx()), m) == 2u * m[Op::Mul] + m.fusedAdd);
  CHECK(dagCost(parseExpr("a * b + c", abcx()), costGeneric()) ==
        costGeneric()[Op::Mul] + costGeneric()[Op::Add]);
  // Every non-leaf op costs >= 1 in every model.
  for (const CostModel* cm : {&costGeneric(), &costAmdGcn4(), &costRdna3(), &costRdna3Rga(), &costNvidia(), &costNvidiaMaxwell2(), &costNvidiaMaxwell1(), &costNvidiaFermi(), &costNvidiaPascal(), &costNvidiaTuring(), &costNvidiaTuringRtx(), &costNvidiaAmpere(), &costNvidiaAda(), &costNvidiaBlackwell(), &costIntelGen9(), &costIntelGen75(), &costIntelGen6(), &costIntelGen12(), &costIntelXe2(), &costAmdRdna2(), &costAmdRdna4(), &costAmdGcn5(), &costAmdTerascale2()})
    for (size_t i = 2; i < static_cast<size_t>(Op::Count); ++i) CHECK(cm->cost[i] >= 1);
}

TEST(parser_program) {
  const Program p = parseProgram(
      "# comment\n"
      "input a : float in [0, 1] grid 255\n"
      "input t : float in [-1, 2]\n"
      "output r = lerp(a, 1.0, t)   # trailing\n"
      "budget r : color8 maxdiff 0\n");
  CHECK(p.inputs.size() == 2);
  CHECK(p.inputs[0].grid == 255);
  CHECK(p.inputs[1].lo == -1.0);
  CHECK(p.budget.kind == Budget::Kind::Color8);
  CHECK(p.budget.maxCodeDiff == 0);
  CHECK(toString(p.target, p.inputs) == "lerp(a, 1.0, t)");
}
