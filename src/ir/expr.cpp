#include "ir/expr.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace sopt {
namespace {

uint64_t hashNode(const Node& n) {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ull;
  };
  mix(static_cast<uint64_t>(n.op));
  mix(static_cast<uint64_t>(n.type));
  mix(n.nargs);
  for (int k = 0; k < 4; ++k) {
    mix(n.args[k]);
    mix(n.swz[k]);
    mix(std::bit_cast<uint32_t>(n.value[k]));
  }
  mix(n.input);
  return h;
}

bool sameNode(const Node& a, const Node& b) {
  if (a.op != b.op || a.type != b.type || a.nargs != b.nargs || a.input != b.input) return false;
  for (int k = 0; k < 4; ++k)
    if (a.args[k] != b.args[k] || a.swz[k] != b.swz[k] ||
        std::bit_cast<uint32_t>(a.value[k]) != std::bit_cast<uint32_t>(b.value[k]))
      return false;
  return true;
}

}  // namespace

std::vector<InputDecl> slotDecls(const std::vector<InputDecl>& inputs) {
  std::vector<InputDecl> out;
  for (const auto& d : inputs) {
    const unsigned w = width(d.type);
    for (unsigned c = 0; c < w; ++c) {
      InputDecl s = d;
      if (d.type != Type::Uint) s.type = Type::Float;  // an integer input keeps its bits (snap)
      if (w > 1) s.name += std::string(".") + "xyzw"[c];
      out.push_back(s);
    }
  }
  return out;
}

std::vector<uint32_t> inputSlots(const std::vector<InputDecl>& inputs) {
  std::vector<uint32_t> out;
  uint32_t slot = 0;
  for (const auto& d : inputs) {
    out.push_back(slot);
    slot += width(d.type);
  }
  return out;
}

std::optional<Type> inferType(Op op, const Type* args, unsigned nargs, unsigned swzCount) {
  switch (info(op).shape) {
    case Shape::Int:
      for (unsigned k = 0; k < nargs; ++k)
        if (args[k] != Type::Uint) return std::nullopt;
      return Type::Uint;
    case Shape::ToUint: return nargs == 1 && args[0] == Type::Float ? std::optional<Type>(Type::Uint) : std::nullopt;
    case Shape::ToFloat: return nargs == 1 && args[0] == Type::Uint ? std::optional<Type>(Type::Float) : std::nullopt;
    case Shape::Logic:
      for (unsigned k = 0; k < nargs; ++k)
        if (args[k] != Type::Bool) return std::nullopt;
      return Type::Bool;
    case Shape::Cmp:
      for (unsigned k = 0; k < nargs; ++k)  // floats, or uints (integer comparisons: unsigned)
        if (args[k] != args[0] || (args[0] != Type::Float && args[0] != Type::Uint)) return std::nullopt;
      return Type::Bool;
    default: break;
  }
  for (unsigned k = 0; k < nargs; ++k)
    if (!isFloat(args[k]) && !(info(op).shape == Shape::Select && k == 0)) return std::nullopt;
  switch (info(op).shape) {
    case Shape::Leaf: return std::nullopt;
    case Shape::Comp:
    case Shape::Select: {
      const unsigned first = info(op).shape == Shape::Select ? 1 : 0;
      if (first == 1 && args[0] != Type::Bool) return std::nullopt;
      unsigned w = 1;
      for (unsigned k = first; k < nargs; ++k) w = std::max<unsigned>(w, width(args[k]));
      for (unsigned k = first; k < nargs; ++k)
        if (width(args[k]) != 1 && width(args[k]) != w) return std::nullopt;
      return floatType(w);
    }
    case Shape::Reduce:
      if (nargs == 2 && args[0] != args[1]) return std::nullopt;
      return Type::Float;
    case Shape::Same: return args[0];
    case Shape::Swizzle:
      if (swzCount < 1 || swzCount > 4) return std::nullopt;
      return floatType(swzCount);
    case Shape::Construct: {
      unsigned w = 0;
      for (unsigned k = 0; k < nargs; ++k) w += width(args[k]);
      if (w < 2 || w > 4) return std::nullopt;
      return floatType(w);
    }
    case Shape::Int:
    case Shape::ToUint:
    case Shape::ToFloat:
    case Shape::Logic: break;
  }
  return std::nullopt;
}

unsigned operandCount(const Node& n) { return n.nargs; }

uint32_t ExprBuilder::intern(const Node& n) {
  auto& bucket = map_[hashNode(n)];
  for (uint32_t idx : bucket)
    if (sameNode(nodes_[idx], n)) return idx;
  nodes_.push_back(n);
  const auto idx = static_cast<uint32_t>(nodes_.size() - 1);
  bucket.push_back(idx);
  return idx;
}

uint32_t ExprBuilder::input(uint32_t index, Type type) {
  Node n;
  n.op = Op::Input;
  n.type = type;
  n.input = index;
  return intern(n);
}

uint32_t ExprBuilder::constant(float v) { return constant(Type::Float, &v); }

uint32_t ExprBuilder::constant(Type type, const float* v) {
  Node n;
  n.op = Op::Const;
  n.type = type;
  for (unsigned k = 0; k < width(type); ++k)  // no signed zero constants (a uint keeps its bits)
    n.value[k] = (type != Type::Uint && v[k] == 0.0f) ? 0.0f : v[k];
  return intern(n);
}

uint32_t ExprBuilder::constantU(uint32_t v) {
  const float f = std::bit_cast<float>(v);
  return constant(Type::Uint, &f);
}

uint32_t ExprBuilder::op(Op op, uint32_t a, uint32_t b, uint32_t c) {
  Node n;
  n.op = op;
  const auto& oi = info(op);
  n.nargs = oi.arity;
  n.args[0] = oi.arity > 0 ? a : 0;
  n.args[1] = oi.arity > 1 ? b : 0;
  n.args[2] = oi.arity > 2 ? c : 0;
  if (oi.commutative && n.args[1] < n.args[0]) std::swap(n.args[0], n.args[1]);
  if (op == Op::Mad && n.args[1] < n.args[0]) std::swap(n.args[0], n.args[1]);
  Type ts[3];
  for (unsigned k = 0; k < n.nargs; ++k) ts[k] = nodes_[n.args[k]].type;
  const auto t = inferType(op, ts, n.nargs);
  if (!t) throw std::invalid_argument("operand types don't fit " + std::string(oi.name));
  n.type = *t;
  return intern(n);
}

uint32_t ExprBuilder::swizzle(uint32_t a, const uint8_t* comps, unsigned count) {
  Node n;
  n.op = Op::Swizzle;
  n.nargs = 1;
  n.args[0] = a;
  const Type src = nodes_[a].type;
  const auto t = inferType(Op::Swizzle, &src, 1, count);
  if (!t) throw std::invalid_argument("bad swizzle");
  for (unsigned k = 0; k < count; ++k) {
    if (comps[k] >= width(src)) throw std::invalid_argument("swizzle component out of range");
    n.swz[k] = comps[k];
  }
  n.type = *t;
  // .x of a float1, .xyz of a float3: the operand itself.
  bool identity = count == width(src);
  for (unsigned k = 0; k < count && identity; ++k) identity = comps[k] == k;
  if (identity) return a;
  return intern(n);
}

uint32_t ExprBuilder::construct(const uint32_t* args, unsigned nargs) {
  if (nargs < 1 || nargs > 4) throw std::invalid_argument("bad constructor");
  Node n;
  n.op = Op::Construct;
  n.nargs = static_cast<uint8_t>(nargs);
  Type ts[4];
  for (unsigned k = 0; k < nargs; ++k) {
    n.args[k] = args[k];
    ts[k] = nodes_[args[k]].type;
  }
  const auto t = inferType(Op::Construct, ts, nargs);
  if (!t) throw std::invalid_argument("constructor needs 2 to 4 float components");
  n.type = *t;
  return intern(n);
}

Expr ExprBuilder::finish(uint32_t root) {
  // Keep only nodes reachable from root, preserving topological order.
  std::vector<char> live(nodes_.size(), 0);
  live[root] = 1;
  for (size_t i = nodes_.size(); i-- > 0;) {
    if (!live[i]) continue;
    const auto& n = nodes_[i];
    for (uint8_t k = 0; k < n.nargs; ++k) live[n.args[k]] = 1;
  }
  std::vector<uint32_t> remap(nodes_.size(), 0);
  Expr e;
  for (size_t i = 0; i < nodes_.size(); ++i) {
    if (!live[i]) continue;
    Node n = nodes_[i];
    for (uint8_t k = 0; k < n.nargs; ++k) n.args[k] = remap[n.args[k]];
    remap[i] = static_cast<uint32_t>(e.nodes.size());
    e.nodes.push_back(n);
  }
  e.root = remap[root];
  return e;
}

std::vector<uint32_t> useCounts(const Expr& e) {
  std::vector<uint32_t> uses(e.nodes.size(), 0);
  for (const auto& n : e.nodes)
    for (uint8_t k = 0; k < n.nargs; ++k) ++uses[n.args[k]];
  return uses;
}

int fusedArg(const Expr& e, uint32_t node, const std::vector<uint32_t>& uses, bool divIsMul) {
  const Node& n = e.nodes[node];
  if (n.op != Op::Add && n.op != Op::Sub) return -1;
  for (int k = 0; k < 2; ++k) {
    const uint32_t a = n.args[k];
    const Node& m = e.nodes[a];
    // Same width: a broadcast scalar product feeding a vector add is not one fma each.
    if (uses[a] == 1 && m.type == n.type && (m.op == Op::Mul || (divIsMul && m.op == Op::Div)))
      return k;
  }
  return -1;
}

bool takesOmod(Op op) {
  switch (op) {
    case Op::Add: case Op::Sub: case Op::Mul: case Op::Mad: case Op::Div: case Op::Lerp: case Op::Dot:
    case Op::Rcp: case Op::Rsqrt: case Op::Sqrt: case Op::Length:
    case Op::Exp: case Op::Log: case Op::Exp2: case Op::Log2: case Op::Sin: case Op::Cos: case Op::Pow:
    case Op::Floor: case Op::Frac: case Op::Round: case Op::Ceil: case Op::Trunc:
      return true;
    default: return false;
  }
}

bool isOmodScale(float v) {
  const float a = std::fabs(v);
  return a == 2.0f || a == 4.0f || a == 0.5f;
}

bool isFreeMulScale(float v) { return v == 4.0f || v == 8.0f || v == 0.5f || v == 0.25f || v == 0.125f; }

bool isBitwiseOp(Op op) { return op == Op::UAnd || op == Op::UOr || op == Op::UXor; }

bool isLowMask(uint32_t v) { return v != 0 && v != 0xFFFFFFFFu && (v & (v + 1)) == 0; }

// The integer pairs that merge into one instruction (CostModel fuse bits): op over an operand computed by child, whose
// other operand (if a shift amount or mask) is childConst / opConst. The consumer costs 1.
bool fusesIntPair(uint16_t f, Op op, Op child, int childArg, std::optional<uint32_t> opConst,
                  std::optional<uint32_t> childConst) {
  const bool addLike = op == Op::UAdd || op == Op::USub, childAddLike = child == Op::UAdd || child == Op::USub;
  if ((f & kFuseAndOr) && op == Op::UOr && child == Op::UAnd) return true;
  if ((f & kFuseOr3) && op == Op::UOr && child == Op::UOr) return true;
  if ((f & kFuseXor3) && op == Op::UXor && child == Op::UXor) return true;
  if ((f & kFuseAdd3) && op == Op::UAdd && child == Op::UAdd) return true;
  if ((f & kFuseAdd3Neg) && addLike && childAddLike) return true;
  if ((f & kFuseShlAdd) && op == Op::UAdd && child == Op::UShl && childConst) return true;
  if ((f & kFuseAddShl) && op == Op::UShl && childArg == 0 && child == Op::UAdd && opConst) return true;
  if ((f & kFuseShlOr) && op == Op::UOr && child == Op::UShl && childConst) return true;
  if ((f & kFuseImad) && op == Op::UAdd && child == Op::UMul) return true;
  if ((f & kFuseBfe) && op == Op::UAnd && child == Op::UShr && childConst && opConst && isLowMask(*opConst)) return true;
  return false;
}

std::vector<bool> foldedNodes(const Expr& e, const std::vector<uint32_t>& uses, const CostModel& m) {
  std::vector<bool> folded(e.nodes.size(), false);
  const uint16_t fuse = fuseBits(m);
  if (!m.amdFolds && !fuse) return folded;
  std::vector<bool> fused(e.nodes.size(), false);  // a mul contracted into its consumer's fma
  if (m.fusedAdd)
    for (uint32_t i = 0; i < e.nodes.size(); ++i)
      if (const int f = fusedArg(e, i, uses, m.divIsMul); f >= 0) fused[e.nodes[i].args[f]] = true;
  auto uconst = [&](uint32_t i) -> std::optional<uint32_t> {
    const Node& c = e.nodes[i];
    if (c.op != Op::Const || c.type != Type::Uint) return std::nullopt;
    return std::bit_cast<uint32_t>(c.value[0]);
  };
  // Bitwise groups: a tree of and / or / xor over single-use bitwise nodes with at most 3 distinct leaves (an all-ones
  // constant, a not, is no input) is one LOP3 / bfn; on AMD only bit select, (p & q) | (~p & r) (v_bfi_b32). The root
  // pays the instruction, every node inside costs 1. Done first, from the root down; the pairs below skip grouped nodes.
  std::vector<bool> grouped(e.nodes.size(), false);
  if (fuse & (kFuseLop3 | kFuseBfi))
    for (uint32_t i = static_cast<uint32_t>(e.nodes.size()); i-- > 0;) {
      const Node& n = e.nodes[i];
      if (grouped[i] || n.type != Type::Uint || !isBitwiseOp(n.op)) continue;
      std::vector<uint32_t> inner, leaves, todo{n.args[0], n.args[1]};
      while (!todo.empty() && leaves.size() <= 3) {
        const uint32_t k = todo.back();
        todo.pop_back();
        const Node& c = e.nodes[k];
        if (isBitwiseOp(c.op) && c.type == Type::Uint && uses[k] == 1 && !grouped[k]) {
          inner.push_back(k);
          todo.push_back(c.args[0]);
          todo.push_back(c.args[1]);
        } else if (uconst(k) != 0xFFFFFFFFu && std::find(leaves.begin(), leaves.end(), k) == leaves.end()) {
          leaves.push_back(k);
        }
      }
      if (inner.empty() || leaves.size() > 3 || !todo.empty()) continue;
      bool ok = (fuse & kFuseLop3) != 0;
      if (!ok && n.op == Op::UOr && inner.size() == 3) {  // bit select: Or(And(p, q), And(Xor(p, ~0), r))
        auto isNotOf = [&](uint32_t k) -> std::optional<uint32_t> {
          const Node& x = e.nodes[k];
          if (x.op != Op::UXor) return std::nullopt;
          if (uconst(x.args[1]) == 0xFFFFFFFFu) return x.args[0];
          if (uconst(x.args[0]) == 0xFFFFFFFFu) return x.args[1];
          return std::nullopt;
        };
        const Node& l = e.nodes[n.args[0]];
        const Node& r = e.nodes[n.args[1]];
        if (l.op == Op::UAnd && r.op == Op::UAnd)
          for (const auto& [a, b] : {std::pair{&l, &r}, std::pair{&r, &l}})
            for (int s = 0; s < 2 && !ok; ++s)
              if (const auto p = isNotOf(b->args[s])) ok = a->args[0] == *p || a->args[1] == *p;
      }
      if (!ok) continue;
      grouped[i] = true;
      for (const uint32_t k : inner) folded[k] = grouped[k] = true;
    }
  auto omodConst = [&](uint32_t i) {
    const Node& c = e.nodes[i];
    if (c.op != Op::Const || !isOmodScale(c.value[0])) return false;
    for (unsigned k = 1; k < width(c.type); ++k)
      if (c.value[k] != c.value[0]) return false;
    return true;
  };
  auto isMinMax = [](Op op) { return op == Op::Min || op == Op::Max; };
  // NVIDIA's FMUL post-factor: a multiply's result times 4, 8, 1/2, 1/4 or 1/8 (all components alike).
  auto scaleConst = [&](uint32_t i) {
    const Node& c = e.nodes[i];
    if (c.op != Op::Const || c.type == Type::Uint || !isFreeMulScale(c.value[0])) return false;
    for (unsigned k = 1; k < width(c.type); ++k)
      if (c.value[k] != c.value[0]) return false;
    return true;
  };
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    const bool intConsumer = n.op == Op::UAnd || n.op == Op::UOr || n.op == Op::UXor || n.op == Op::UAdd ||
                             n.op == Op::USub || n.op == Op::UShl;
    if (n.type == Type::Uint && intConsumer && !grouped[i]) {
      for (int k = 0; k < 2 && !folded[i]; ++k) {
        const uint32_t v = n.args[k];
        const Node& p = e.nodes[v];
        if (uses[v] != 1 || p.type != Type::Uint || folded[v] || grouped[v] || info(p.op).arity != 2) continue;
        folded[i] = fusesIntPair(fuse, n.op, p.op, k, uconst(n.args[1 - k]), uconst(p.args[1]));
      }
    } else if (n.op == Op::Mul && !fused[i]) {
      for (int k = 0; k < 2 && !folded[i]; ++k) {
        const uint32_t v = n.args[1 - k];
        const Node& p = e.nodes[v];
        folded[i] = m.amdFolds && omodConst(n.args[k]) && uses[v] == 1 && p.type == n.type && takesOmod(p.op) && !folded[v];
        folded[i] = folded[i] || ((fuse & kFuseMulScale) && scaleConst(n.args[k]) && uses[v] == 1 && p.type == n.type &&
                                  p.op == Op::Mul && !folded[v]);
      }
    } else if (m.amdFolds && isMinMax(n.op)) {
      for (int k = 0; k < 2 && !folded[i]; ++k) {
        const uint32_t v = n.args[k];
        const Node& p = e.nodes[v];
        folded[i] = isMinMax(p.op) && (!m.sameMinMaxOnly || p.op == n.op) && uses[v] == 1 && p.type == n.type &&
                    !folded[v];
      }
    }
  }
  return folded;
}

// A comparison used only to pick 1.0 or 0.0 is what step compiles to (fxc: compare + and; AMD v_cmp + v_cndmask;
// NVIDIA one FSET): the comparison and the select together cost what step costs (owner, 2026-10-11: comparisons on
// the web page and sopt's choices must be fair), each at least 1. Per node, 0 = no override.
std::vector<uint32_t> stepSelectCosts(const Expr& e, const std::vector<uint32_t>& uses, const CostModel& m) {
  std::vector<uint32_t> cost(e.nodes.size(), 0);
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    if (n.op != Op::Select || n.type != Type::Float) continue;
    const Node& c = e.nodes[n.args[0]];
    const Node& a = e.nodes[n.args[1]];
    const Node& b = e.nodes[n.args[2]];
    const bool cmp = c.op == Op::Lt || c.op == Op::Le || c.op == Op::Gt || c.op == Op::Ge || c.op == Op::Eq || c.op == Op::Ne;
    const bool oneZero = a.op == Op::Const && b.op == Op::Const &&
                         ((a.value[0] == 1.0f && b.value[0] == 0.0f) || (a.value[0] == 0.0f && b.value[0] == 1.0f));
    if (!cmp || !oneZero || uses[n.args[0]] != 1) continue;
    const uint32_t step = std::max(m.opCost(Op::Step, 1), 2u), compare = m.opCost(c.op, 1);
    cost[n.args[0]] = std::min(compare, step - 1);
    cost[i] = step - cost[n.args[0]];
  }
  return cost;
}

std::vector<uint32_t> divCosts(const Expr& e, const CostModel& m, const std::vector<bool>& ct) {
  std::vector<uint32_t> cost(e.nodes.size(), 0);
  std::vector<bool> paid(e.nodes.size(), false);  // the divisor's reciprocal is counted already
  // 1 / sqrt(x) and a / sqrt(x) are one rsqrt in every driver (GTX 1660, UHD 630, RGA; 2026-12-28), and the sqrt is
  // no instruction unless something else reads it. length and distance end in that sqrt.
  auto isRoot = [&](uint32_t i) { return e.nodes[i].op == Op::Sqrt || e.nodes[i].op == Op::Length || e.nodes[i].op == Op::Distance; };
  std::vector<uint32_t> reads(e.nodes.size(), 0), recips(e.nodes.size(), 0);
  for (const Node& n : e.nodes) {
    for (unsigned k = 0; k < operandCount(n); ++k) ++reads[n.args[k]];
    if (n.op == Op::Rcp) paid[n.args[0]] = true, ++recips[n.args[0]];
    if (n.op == Op::Div && n.args[0] != n.args[1]) ++recips[n.args[1]];
  }
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    if (n.op == Op::Rcp && isRoot(n.args[0])) cost[i] = m.opCost(Op::Rsqrt, width(n.type));
    if (n.op == Op::Rsqrt)  // already there for this x: a / sqrt(x) reuses it
      for (uint32_t k = 0; k < e.nodes.size(); ++k)
        if (e.nodes[k].op == Op::Sqrt && e.nodes[k].args[0] == n.args[0]) paid[k] = true;
    if (!isRoot(i) || i == e.root || !recips[i] || recips[i] != reads[i]) continue;
    const unsigned w = width(info(n.op).shape == Shape::Reduce ? e.nodes[n.args[0]].type : n.type);
    const uint32_t own = m.opCost(n.op, w), root = m.opCost(Op::Sqrt, n.op == Op::Sqrt ? w : 1);
    cost[i] = own > root ? own - root : w;
  }
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    if (n.op != Op::Div) continue;
    const uint32_t b = n.args[1];
    cost[i] = m.opCost(Op::Mul, width(n.type));
    if (!ct[b] && !paid[b]) cost[i] += isRoot(b) ? m.opCost(Op::Rsqrt, width(e.nodes[b].type)) : m.rcpPart(width(e.nodes[b].type));
    paid[b] = true;
  }
  return cost;
}

uint32_t dagCost(const Expr& e, const CostModel& m) {
  const auto uses = useCounts(e);
  const auto folded = foldedNodes(e, uses, m);
  const auto div = divCosts(e, m, compileTimeNodes(e, {}));
  const auto stepSel = stepSelectCosts(e, uses, m);
  uint32_t cost = 0;
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    const bool reduce = info(n.op).shape == Shape::Reduce;
    const unsigned w = width(reduce ? e.nodes[n.args[0]].type : n.type);
    cost += stepSel[i] ? stepSel[i]
            : folded[i] ? w
            : (m.fusedAdd && fusedArg(e, i, uses, m.divIsMul) >= 0) ? w * m.fusedAdd
            : div[i] ? div[i]
                     : m.opCost(n.op, w);
  }
  return cost;
}

std::vector<bool> compileTimeNodes(const Expr& e, const std::vector<InputDecl>& inputs) {
  std::vector<bool> ct(e.nodes.size(), false);
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    if (n.op == Op::Const) {
      ct[i] = true;
    } else if (n.op == Op::Input) {
      ct[i] = n.input < inputs.size() && inputs[n.input].folds();
    } else {
      bool all = true;
      for (unsigned k = 0; k < operandCount(n); ++k) all = all && ct[n.args[k]];
      ct[i] = all;
    }
  }
  return ct;
}

std::vector<uint32_t> nodeCosts(const Expr& e, const CostModel& m, const std::vector<InputDecl>& inputs) {
  const auto ct = compileTimeNodes(e, inputs);
  const auto uses = useCounts(e);
  const auto folded = foldedNodes(e, uses, m);
  const auto div = divCosts(e, m, ct);
  const auto stepSel = stepSelectCosts(e, uses, m);
  std::vector<uint32_t> cost(e.nodes.size(), 0);
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    if (ct[i]) continue;
    const Node& n = e.nodes[i];
    const bool reduce = info(n.op).shape == Shape::Reduce;
    const unsigned w = width(reduce ? e.nodes[n.args[0]].type : n.type);
    const int f = m.fusedAdd ? fusedArg(e, i, uses, m.divIsMul) : -1;
    bool fold = folded[i];
    for (unsigned k = 0; fold && k < operandCount(n); ++k) fold = !ct[n.args[k]] || e.nodes[n.args[k]].op == Op::Const;
    cost[i] = stepSel[i]                   ? stepSel[i]
              : fold                       ? w
              : (f >= 0 && !ct[n.args[f]]) ? w * m.fusedAdd
              : div[i]                     ? div[i]
                                           : m.opCost(n.op, w);
  }
  return cost;
}

uint32_t dagCost(const Expr& e, const CostModel& m, const std::vector<InputDecl>& inputs) {
  uint32_t cost = 0;
  for (uint32_t c : nodeCosts(e, m, inputs)) cost += c;
  return cost;
}

std::vector<InputDecl> perfInputs(const std::vector<InputDecl>& inputs) {
  std::vector<InputDecl> r = inputs;
  for (auto& d : r) d.perfFolded = d.perfFolded || d.rate == InputDecl::Rate::Uniform;
  return r;
}

bool hasScheduleInputs(const std::vector<InputDecl>& inputs) {
  for (const auto& d : inputs)
    if (d.rate != InputDecl::Rate::Pixel) return true;
  return false;
}

ScheduleMetrics scheduleMetrics(const Expr& e, const CostModel& m, const std::vector<InputDecl>& inputs) {
  ScheduleMetrics s;
  s.perfCost = dagCost(e, m, perfInputs(inputs));
  const std::vector<uint32_t> cost = nodeCosts(e, m, inputs);
  // The last fetch e reads.
  int64_t last = -1;
  for (const auto& n : e.nodes)
    if (n.op == Op::Input && n.input < inputs.size() && inputs[n.input].rate == InputDecl::Rate::Fetch &&
        (last < 0 || inputs[n.input].fetchOrder > inputs[size_t(last)].fetchOrder))
      last = n.input;
  std::vector<uint32_t> path(e.nodes.size(), 0);
  std::vector<bool> late(e.nodes.size(), false);
  for (uint32_t i = 0; i < e.nodes.size(); ++i) {
    const Node& n = e.nodes[i];
    uint32_t longest = 0;
    bool dep = n.op == Op::Input && int64_t{n.input} == last;
    for (unsigned k = 0; k < operandCount(n); ++k) {
      longest = std::max(longest, path[n.args[k]]);
      dep = dep || late[n.args[k]];
    }
    path[i] = longest + cost[i];
    late[i] = dep;
    if (dep) s.tail += cost[i];
  }
  s.critical = e.nodes.empty() ? 0 : path[e.root];
  return s;
}

bool containsInexact(const Expr& e) {
  for (const auto& n : e.nodes)
    if (!info(n.op).exact) return true;
  return false;
}

bool isSugarCall(std::string_view name, size_t arity) {
  if (arity == 1)
    return name == "radians" || name == "degrees" || name == "log10" || name == "tan" || name == "asin" || name == "acos" ||
           name == "atan" || name == "all" || name == "any";
  return arity == 2 && (name == "cross" || name == "fmod" || name == "atan2" || name == "reflect");
}

uint32_t buildSugarCall(ExprBuilder& b, std::string_view name, const uint32_t* args, size_t arity) {
  if (!isSugarCall(name, arity)) throw std::invalid_argument("unknown intrinsic " + std::string(name));
  const auto& ns = b.nodes();
  // Expansions with a compare and a select run per component (sopt's compares are scalar), joined again.
  const unsigned w = std::max<unsigned>(width(ns[args[0]].type), arity > 1 ? width(ns[args[1]].type) : 1u);
  auto comp = [&](uint32_t v, unsigned k) {
    const uint8_t sw[1] = {static_cast<uint8_t>(k)};
    return width(b.nodes()[v].type) == 1 ? v : b.swizzle(v, sw, 1);
  };
  auto perComponent = [&](auto&& one) {
    uint32_t parts[4];
    for (unsigned k = 0; k < w; ++k) parts[k] = one(comp(args[0], k), arity > 1 ? comp(args[1], k) : 0);
    return w == 1 ? parts[0] : b.construct(parts, w);
  };
  // acos / asin as fxc writes them (Abramowitz & Stegun 4.4.45, its constants as float32):
  // p = ((|x| c0 + c1) |x| + c2) |x| + c3, s = sqrt(1 - |x|), acos = p s + (x < -x ? pi - 2 p s : 0), asin = pi/2 - acos.
  auto acos1 = [&](uint32_t x) {
    const uint32_t a = b.op(Op::Abs, x);
    uint32_t p = b.op(Op::Mad, a, b.constant(-0.0187293f), b.constant(0.0742610f));
    p = b.op(Op::Mad, p, a, b.constant(-0.2121144f));
    p = b.op(Op::Mad, p, a, b.constant(1.5707288f));
    const uint32_t s = b.op(Op::Sqrt, b.op(Op::Sub, b.constant(1.0f), a));
    const uint32_t t = b.op(Op::Mul, s, p);
    const uint32_t neg = b.op(Op::Lt, x, b.op(Op::Neg, x));
    const uint32_t c = b.op(Op::Select, neg, b.op(Op::Mad, t, b.constant(-2.0f), b.constant(3.14159265f)), b.constant(0.0f));
    return b.op(Op::Mad, p, s, c);
  };
  // atan / atan2 as fxc writes them: r = min(|a|, |b|) / max(|a|, |b|), p = odd polynomial in r (5 constants), v = r p +
  // (|a| < |b| ? pi/2 - 2 r p : 0); atan: |a| = 1, b = x, negated where x < 0; atan2(y, x): b = y, a = x, v - pi where
  // x < 0, negated where min(x, y) < 0 <= max(x, y).
  auto atanCore = [&](uint32_t num, uint32_t den, uint32_t swap) {  // r = num / den in [0, 1]
    const uint32_t r = b.op(Op::Mul, b.op(Op::Rcp, den), num);
    const uint32_t s = b.op(Op::Mul, r, r);
    uint32_t p = b.op(Op::Mad, s, b.constant(0.0208351f), b.constant(-0.085133f));
    p = b.op(Op::Mad, s, p, b.constant(0.180141f));
    p = b.op(Op::Mad, s, p, b.constant(-0.3302995f));
    p = b.op(Op::Mad, s, p, b.constant(0.999866f));
    const uint32_t t = b.op(Op::Mul, p, r);
    const uint32_t c = b.op(Op::Select, swap, b.op(Op::Mad, t, b.constant(-2.0f), b.constant(1.57079637f)), b.constant(0.0f));
    return b.op(Op::Mad, r, p, c);
  };
  if (name == "atan")
    return perComponent([&](uint32_t x, uint32_t) {
      const uint32_t a = b.op(Op::Abs, x), one = b.constant(1.0f);
      const uint32_t v = atanCore(b.op(Op::Min, a, one), b.op(Op::Max, a, one), b.op(Op::Lt, one, a));
      const uint32_t m = b.op(Op::Min, x, one);
      return b.op(Op::Select, b.op(Op::Lt, m, b.op(Op::Neg, m)), b.op(Op::Neg, v), v);
    });
  if (name == "atan2")
    return perComponent([&](uint32_t y, uint32_t x) {
      const uint32_t ax = b.op(Op::Abs, x), ay = b.op(Op::Abs, y);
      uint32_t v = atanCore(b.op(Op::Min, ax, ay), b.op(Op::Max, ax, ay), b.op(Op::Lt, ax, ay));
      v = b.op(Op::Add, b.op(Op::Select, b.op(Op::Lt, x, b.op(Op::Neg, x)), b.constant(-3.14159265f), b.constant(0.0f)), v);
      const uint32_t lo = b.op(Op::Min, x, y), hi = b.op(Op::Max, x, y);
      const uint32_t flip = b.op(Op::LAnd, b.op(Op::Ge, hi, b.op(Op::Neg, hi)), b.op(Op::Lt, lo, b.op(Op::Neg, lo)));
      return b.op(Op::Select, flip, b.op(Op::Neg, v), v);
    });
  if (name == "acos") return perComponent([&](uint32_t x, uint32_t) { return acos1(x); });
  if (name == "asin")
    return perComponent([&](uint32_t x, uint32_t) { return b.op(Op::Sub, b.constant(1.57079637f), acos1(x)); });
  // x % y (HLSL fmod: the result takes x's sign) as fxc writes it: s = (x y >= -(x y)) ? y : -y, frac(rcp(s) x) s.
  if (name == "fmod")
    return perComponent([&](uint32_t x, uint32_t y) {
      const uint32_t m = b.op(Op::Mul, y, x);
      const uint32_t s = b.op(Op::Select, b.op(Op::Ge, m, b.op(Op::Neg, m)), y, b.op(Op::Neg, y));
      return b.op(Op::Mul, b.op(Op::Frac, b.op(Op::Mul, b.op(Op::Rcp, s), x)), s);
    });
  // all / any of a float vector: every / some component != 0 (a bool is itself).
  if (name == "all" || name == "any") {
    if (ns[args[0]].type == Type::Bool) return args[0];
    uint32_t r = 0;
    for (unsigned k = 0; k < w; ++k) {
      const uint32_t t = b.op(Op::Ne, comp(args[0], k), b.constant(0.0f));
      r = k ? b.op(name == "all" ? Op::LAnd : Op::LOr, r, t) : t;
    }
    return r;
  }
  // Operands are built one statement at a time: argument evaluation order is unspecified,
  // and node order decides how the DAG prints.
  if (name == "radians" || name == "degrees") {
    const uint32_t k = b.constant(name == "radians" ? 0.017453292519943295f : 57.29577951308232f);
    return b.op(Op::Mul, args[0], k);
  }
  if (name == "log10") {
    const uint32_t l = b.op(Op::Log2, args[0]);
    return b.op(Op::Mul, l, b.constant(0.30102999566398120f));
  }
  // reflect(i, n) = i - 2 dot(n, i) n, as fxc writes it: d = dot(n, i), mad(-(d + d), n, i).
  if (name == "reflect") {
    if (ns[args[0]].type != ns[args[1]].type) throw std::invalid_argument("reflect needs operands of one type");
    const uint32_t d = b.op(Op::Dot, args[1], args[0]);
    return b.op(Op::Mad, b.op(Op::Neg, b.op(Op::Add, d, d)), args[1], args[0]);
  }
  if (name == "tan") {
    const uint32_t s = b.op(Op::Sin, args[0]);
    return b.op(Op::Div, s, b.op(Op::Cos, args[0]));
  }
  if (ns[args[0]].type != Type::Float3 || ns[args[1]].type != Type::Float3)
    throw std::invalid_argument("cross needs float3 operands");
  static constexpr uint8_t kYzx[3] = {1, 2, 0}, kZxy[3] = {2, 0, 1};
  const uint32_t ay = b.swizzle(args[0], kYzx, 3), bz = b.swizzle(args[1], kZxy, 3);
  const uint32_t l = b.op(Op::Mul, ay, bz);
  const uint32_t az = b.swizzle(args[0], kZxy, 3), by = b.swizzle(args[1], kYzx, 3);
  const uint32_t r = b.op(Op::Mul, az, by);
  return b.op(Op::Sub, l, r);
}

bool containsOp(const Expr& e, Op op) {
  for (const auto& n : e.nodes)
    if (n.op == op) return true;
  return false;
}

bool needsPrecise(const Expr& e) {
  auto big = [&](uint32_t i, float sign, const Node* other) {
    const Node& c = e.nodes[i];
    if (c.op != Op::Const) return false;
    for (unsigned k = 0; k < width(c.type); ++k) {
      const float v = c.value[k], o = other ? other->value[std::min<unsigned>(k, width(other->type) - 1)] : v;
      if (!(std::fabs(v) >= 4194304.0f) || (other && v != sign * o)) return false;
    }
    return true;
  };
  for (const auto& n : e.nodes) {
    if ((n.op != Op::Sub && n.op != Op::Add) || n.nargs < 2) continue;
    const float sign = n.op == Op::Sub ? 1.0f : -1.0f;
    for (int side = 0; side < (n.op == Op::Add ? 2 : 1); ++side) {
      const Node& inner = e.nodes[n.args[side]];
      const uint32_t outer = n.args[1 - side];
      if (!big(outer, 1.0f, nullptr)) continue;
      if (inner.op == Op::Add)
        for (int j = 0; j < 2; ++j)
          if (big(inner.args[j], sign, &e.nodes[outer])) return true;
      if (inner.op == Op::Mad && big(inner.args[2], sign, &e.nodes[outer])) return true;  // mad(a, b, c) - c
    }
  }
  return false;
}

Type nodeType(const Expr& e, uint32_t node) { return e.nodes[node].type; }

std::string formatUint(uint32_t v) {
  if (v < 65536u) return std::to_string(v) + "u";
  char buf[16];
  std::snprintf(buf, sizeof(buf), "0x%08Xu", v);
  return buf;
}

std::string formatFloat(float v) {
  if (std::isnan(v)) return "(0.0 / 0.0)";
  if (std::isinf(v)) return v > 0 ? "(1.0 / 0.0)" : "(-1.0 / 0.0)";
  char buf[64];
  auto res = std::to_chars(buf, buf + sizeof(buf), v);
  std::string s(buf, res.ptr);
  if (s.find_first_of(".e") == std::string::npos) s += ".0";
  return s;
}

namespace {

// GLSL output (toGlsl): set while printing.
thread_local bool tlGlsl = false;

uint8_t precOf(const Expr& e, uint32_t idx) {
  const auto& n = e.nodes[idx];
  if (n.op == Op::Const && n.type != Type::Uint && width(n.type) == 1 && (n.value[0] < 0.0f || std::signbit(n.value[0])))
    return 7;
  if (tlGlsl && n.op == Op::Mad) return info(Op::Add).prec;  // a * b + c
  if (tlGlsl && n.op == Op::Rcp) return info(Op::Div).prec;  // 1.0 / x
  return info(n.op).prec;
}

// GLSL: whether a call's scalar operand k may stay scalar next to vector ones (min(v, s),
// clamp(v, s, s), mix(a, b, s), step(s, v), smoothstep(s, s, v)); others need vecN(s).
bool glslScalarOk(Op op, unsigned k) {
  switch (op) {
    case Op::Min: case Op::Max: return k == 1;
    case Op::Clamp: return k >= 1;
    case Op::Lerp: return k == 2;
    case Op::Step: return k == 0;
    case Op::Smoothstep: return k <= 1;
    default: return false;
  }
}

std::string_view glslName(Op op, std::string_view name) {
  switch (op) {
    case Op::Frac: return "fract";
    case Op::Rsqrt: return "inversesqrt";
    case Op::Lerp: return "mix";
    case Op::Round: return "roundEven";
    case Op::AsUint: return "floatBitsToUint";
    case Op::AsFloat: return "uintBitsToFloat";
    default: return name;
  }
}

// A vector constant with all components equal (float3(0.5, 0.5, 0.5)).
bool splatConst(const Node& c) {
  if (c.op != Op::Const || width(c.type) < 2) return false;
  for (unsigned k = 1; k < width(c.type); ++k)
    if (c.value[k] != c.value[0]) return false;
  return true;
}

std::string print(const Expr& e, const std::vector<InputDecl>& inputs, uint32_t idx) {
  const auto& n = e.nodes[idx];
  const auto& oi = info(n.op);
  // Componentwise ops broadcast scalars (here and in HLSL): a splat constant next to a
  // non-constant vector operand prints as a scalar, mad(v, 0.5, 0.5).
  bool scalarSplats = false;
  if (oi.shape == Shape::Comp)
    for (uint8_t k = 0; k < n.nargs; ++k) {
      const Node& c = e.nodes[n.args[k]];
      scalarSplats = scalarSplats || (c.op != Op::Const && width(c.type) > 1);
    }
  auto sub = [&](uint32_t child, bool paren) {
    const Node& c = e.nodes[child];
    std::string s = scalarSplats && splatConst(c) ? formatFloat(c.value[0]) : print(e, inputs, child);
    return paren ? "(" + s + ")" : s;
  };
  // GLSL: a scalar operand of a vector call or select where GLSL has no scalar overload as vecN(s).
  auto arg = [&](unsigned k, bool paren) {
    const Node& c = e.nodes[n.args[k]];
    if (tlGlsl && width(n.type) > 1 && (width(c.type) == 1 || (scalarSplats && splatConst(c))) &&
        !glslScalarOk(n.op, k))
      return "vec" + std::to_string(width(n.type)) + "(" + sub(n.args[k], false) + ")";
    return sub(n.args[k], paren);
  };
  if (tlGlsl) {
    switch (n.op) {
      case Op::Saturate: return "clamp(" + arg(0, false) + ", 0.0, 1.0)";
      case Op::Rcp: return "1.0 / " + sub(n.args[0], precOf(e, n.args[0]) <= info(Op::Div).prec);
      case Op::Mad: {
        const uint8_t pm = info(Op::Mul).prec, pa = info(Op::Add).prec;
        return sub(n.args[0], precOf(e, n.args[0]) < pm) + " * " + sub(n.args[1], precOf(e, n.args[1]) <= pm) +
               " + " + sub(n.args[2], precOf(e, n.args[2]) <= pa);
      }
      case Op::IToF: return "float(int(" + print(e, inputs, n.args[0]) + "))";
      case Op::FToI: return "uint(int(" + print(e, inputs, n.args[0]) + "))";
      default: break;
    }
  }
  // HLSL: mad(b - a, t, a) prints as lerp(a, b, t) (2026-10-31, a shader author: the mad form is unreadable; fxc
  // emits lerp as exactly this add + mad).
  if (!tlGlsl && n.op == Op::Mad)
    for (unsigned k = 0; k < 2; ++k)
      if (const Node& d = e.nodes[n.args[k]]; d.op == Op::Sub && d.nargs == 2 && d.args[1] == n.args[2])
        return "lerp(" + sub(n.args[2], false) + ", " + sub(d.args[0], false) + ", " + sub(n.args[1 - k], false) + ")";
  // a + -c prints as a - c.
  auto negConst = [&](uint32_t child) {
    const Node& c = e.nodes[child];
    return c.op == Op::Const && (width(c.type) == 1 || (scalarSplats && splatConst(c))) && c.value[0] < 0.0f;
  };
  if (n.op == Op::Add && n.nargs == 2 && (negConst(n.args[0]) != negConst(n.args[1]))) {
    const uint32_t v = negConst(n.args[1]) ? n.args[0] : n.args[1];
    const Node& c = e.nodes[negConst(n.args[1]) ? n.args[1] : n.args[0]];
    const uint8_t p = info(Op::Sub).prec;
    return sub(v, precOf(e, v) < p) + " - " + formatFloat(-c.value[0]);
  }
  // Integer ops: operands of infix ones always in parentheses unless leaves or calls (C puts
  // & ^ | below the comparisons); shift counts print without the u suffix.
  if (isIntShape(oi.shape)) {
    auto intSub = [&](uint32_t child, bool count) {
      const Node& c = e.nodes[child];
      if (count && c.op == Op::Const) return std::to_string(std::bit_cast<uint32_t>(c.value[0]));
      const Syntax cs = info(c.op).syntax;
      const bool bare = cs == Syntax::Leaf || cs == Syntax::Call || c.op == Op::IShr ||
                        (c.op == Op::Const && !(c.type != Type::Uint && c.value[0] < 0.0f));
      return bare ? print(e, inputs, child) : "(" + print(e, inputs, child) + ")";
    };
    switch (n.op) {
      case Op::IToF: return "float(asint(" + print(e, inputs, n.args[0]) + "))";
      case Op::FToI: return "asuint(int(" + print(e, inputs, n.args[0]) + "))";
      case Op::IShr:
        if (tlGlsl) return "uint(int(" + print(e, inputs, n.args[0]) + ") >> " + intSub(n.args[1], true) + ")";
        return "asuint(asint(" + print(e, inputs, n.args[0]) + ") >> " + intSub(n.args[1], true) + ")";
      default: break;
    }
    if (oi.syntax == Syntax::Infix) {
      const bool shift = n.op == Op::UShl || n.op == Op::UShr;
      return intSub(n.args[0], false) + " " + std::string(oi.symbol) + " " + intSub(n.args[1], shift);
    }
    return std::string(tlGlsl ? glslName(n.op, oi.name) : oi.name) + "(" + print(e, inputs, n.args[0]) + ")";
  }
  // && and ||: a nested && / || / ?: in parentheses unless it is the same op on the left (C: && binds tighter
  // than ||, but the parentheses make it plain).
  if (n.op == Op::LAnd || n.op == Op::LOr) {
    auto logicSub = [&](uint32_t child, bool left) {
      const Op co = e.nodes[child].op;
      const bool paren = co == Op::Select || ((co == Op::LAnd || co == Op::LOr) && !(left && co == n.op));
      return sub(child, paren);
    };
    return logicSub(n.args[0], true) + " " + std::string(oi.symbol) + " " + logicSub(n.args[1], false);
  }
  switch (oi.syntax) {
    case Syntax::Leaf:
      if (n.op == Op::Input)
        return n.input < inputs.size() ? inputs[n.input].name : "in" + std::to_string(n.input);
      if (n.type == Type::Uint) return formatUint(std::bit_cast<uint32_t>(n.value[0]));
      if (width(n.type) == 1) return formatFloat(n.value[0]);
      {
        std::string s = (tlGlsl ? "vec" : "float") + std::to_string(width(n.type)) + "(";
        for (unsigned k = 0; k < width(n.type); ++k) s += (k ? ", " : "") + formatFloat(n.value[k]);
        return s + ")";
      }
    case Syntax::Call:
    case Syntax::Construct: {
      std::string s = oi.syntax == Syntax::Construct ? (tlGlsl ? "vec" : "float") + std::to_string(width(n.type))
                                                     : std::string(tlGlsl ? glslName(n.op, oi.name) : oi.name);
      s += "(";
      for (uint8_t k = 0; k < n.nargs; ++k) {
        if (k) s += ", ";
        s += oi.syntax == Syntax::Construct ? sub(n.args[k], false) : arg(k, false);
      }
      return s + ")";
    }
    case Syntax::Swizzle: {
      std::string s = sub(n.args[0], precOf(e, n.args[0]) < 9) + ".";  // c.x, f(c).x, (a + b).x
      for (unsigned k = 0; k < width(n.type); ++k) s += "xyzw"[n.swz[k]];
      return s;
    }
    case Syntax::Prefix:
      return std::string(oi.symbol) + sub(n.args[0], precOf(e, n.args[0]) <= oi.prec);
    case Syntax::Infix: {
      const uint8_t p = oi.prec;
      const bool cmp = p == 3;
      const bool lp = cmp ? precOf(e, n.args[0]) <= p : precOf(e, n.args[0]) < p;
      const bool rp = precOf(e, n.args[1]) <= p;
      return sub(n.args[0], lp) + " " + std::string(oi.symbol) + " " + sub(n.args[1], rp);
    }
    case Syntax::Ternary:
      return sub(n.args[0], precOf(e, n.args[0]) < 3) + " ? " +
             arg(1, precOf(e, n.args[1]) <= 2) + " : " +
             arg(2, precOf(e, n.args[2]) <= 2);
  }
  return "?";
}

}  // namespace

std::string toString(const Expr& e, const std::vector<InputDecl>& inputs) {
  if (e.nodes.empty()) return "";
  return print(e, inputs, e.root);
}

std::string toGlsl(const Expr& e, const std::vector<InputDecl>& inputs) {
  if (e.nodes.empty()) return "";
  tlGlsl = true;
  std::string s;
  try {
    s = print(e, inputs, e.root);
  } catch (...) {
    tlGlsl = false;
    throw;
  }
  tlGlsl = false;
  return s;
}

}  // namespace sopt
