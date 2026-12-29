#include "fx/classic.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>

#include "fx/codegen.hpp"

namespace sopt::fx {
namespace source {

bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

size_t skipSpace(const std::string& s, size_t p) {
  for (;;) {
    while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
    if (s.compare(p, 2, "//") == 0) {
      while (p < s.size() && s[p] != '\n') ++p;
    } else if (s.compare(p, 2, "/*") == 0) {
      const size_t e = s.find("*/", p + 2);
      p = e == std::string::npos ? s.size() : e + 2;
    } else {
      return p;
    }
  }
}

size_t matching(const std::string& s, size_t p) {
  int depth = 0;
  for (size_t i = p; i < s.size(); ++i) {
    if (s.compare(i, 2, "//") == 0 || s.compare(i, 2, "/*") == 0) {
      i = skipSpace(s, i) - 1;
      continue;
    }
    const char c = s[i];
    if (c == '(' || c == '[' || c == '{') ++depth;
    else if (c == ')' || c == ']' || c == '}') {
      if (--depth == 0) return i;
    }
  }
  return std::string::npos;
}

std::vector<size_t> findWord(const std::string& s, const std::string& word, size_t a, size_t b) {
  std::vector<size_t> out;
  for (size_t i = a; i < b; ++i) {
    if (s.compare(i, 2, "//") == 0 || s.compare(i, 2, "/*") == 0) {
      i = skipSpace(s, i) - 1;
      continue;
    }
    if (s.compare(i, word.size(), word) == 0 && (i == 0 || !identChar(s[i - 1])) &&
        (i + word.size() >= s.size() || !identChar(s[i + word.size()])))
      out.push_back(i);
  }
  return out;
}

size_t nameEnd(const std::string& s, size_t p) {
  while (p < s.size() && (identChar(s[p]) || (s[p] == ':' && p + 1 < s.size() && s[p + 1] == ':')))
    p += s[p] == ':' ? 2 : 1;
  return p;
}

Text joinLines(const std::vector<std::string>& lines) {
  Text t;
  for (const auto& l : lines) {
    t.starts.push_back(t.s.size());
    t.s += l;
    t.s += '\n';
  }
  return t;
}

}  // namespace source

// The table rewrite's vendor forms (TexBench, 2026-10-17): NVIDIA a select tree, Intel the original array; and one
// version for all GPUs (owner, 2026-10-25, an effect's author asked for code without vendor branches): the tree on
// every GPU (the best on NVIDIA, better than a static const table on Intel; D3D9 keeps the table).
const char* const kNvTreeIf = "#if __VENDOR__ == 0x10DE && __RENDERER__ >= 0xa000";
const char* const kTreeIf = "#if __RENDERER__ >= 0xa000";
const char* const kNotIntel = " && __VENDOR__ != 0x8086";
const char* const kVendorText = ") as a select tree (NVIDIA) / static const table (AMD); Intel keeps the array";

namespace {

using source::identChar;
using source::joinLines;
using source::matching;
using source::skipSpace;
using source::Text;
using source::trim;

std::string zeroOf(const reshadefx::type& t, const std::string& typeName) {
  const char* z = t.is_floating_point() ? "0.0" : t.is_boolean() ? "false" : t.is_signed() ? "0" : "0u";
  if (t.rows <= 1) return z;
  std::string s = typeName + "(";
  for (unsigned k = 0; k < t.rows; ++k) s += (k ? ", " : "") + std::string(z);
  return s + ")";
}

std::optional<SourceRewrite> tableRewrite(const Codegen& cg, const Function& f, const Statement& init) {
  const auto vit = cg.variables.find(init.var);
  if (vit == cg.variables.end()) return std::nullopt;
  const Variable& var = vit->second;
  const reshadefx::type& t = var.type;
  if (var.kind != Variable::Kind::Local || !t.is_bounded_array() || t.is_struct() || t.cols > 1 || !t.is_numeric())
    return std::nullopt;
  const auto ival = cg.values.find(init.value);
  if (ival == cg.values.end()) return std::nullopt;
  // All constants: the parser folds the initializer into one constant.
  const bool allConst = ival->second.kind == Value::Kind::Const;
  if (!allConst && (ival->second.kind != Value::Kind::Construct || ival->second.args.size() != t.array_length ||
                    ival->second.argConst.size() != t.array_length))
    return std::nullopt;
  const std::vector<bool> isConst = allConst ? std::vector<bool>(t.array_length, true) : ival->second.argConst;
  const size_t consts = static_cast<size_t>(std::count(isConst.begin(), isConst.end(), true));
  const size_t others = isConst.size() - consts;
  if (consts < 2 || others > 2) return std::nullopt;

  // Read only by index, at least once at run time; never written after the initializer.
  size_t loads = 0;
  bool dynamic = false;
  for (const auto& [id, v] : cg.values) {
    if (v.kind != Value::Kind::Load || v.base != init.var) continue;
    if (v.chain.empty() || (v.chain[0].op != reshadefx::expression::operation::op_dynamic_index &&
                            v.chain[0].op != reshadefx::expression::operation::op_constant_index))
      return std::nullopt;
    dynamic = dynamic || v.chain[0].op == reshadefx::expression::operation::op_dynamic_index;
    ++loads;
  }
  for (const auto& s : f.stmts)
    if (s.kind == Statement::Kind::Store && s.var == init.var) return std::nullopt;
  if (!dynamic) return std::nullopt;  // constant indices: the compiler folds them anyway

  // Other entries are evaluated at each use instead of at the declaration: only arithmetic on constants,
  // uniforms and locals / parameters never stored to (no calls, texture reads or values that change in between).
  auto stable = [&](auto&& self, uint32_t id) -> bool {
    const auto it = cg.values.find(id);
    if (it == cg.values.end()) return false;
    const Value& v = it->second;
    switch (v.kind) {
      case Value::Kind::Const: return true;
      case Value::Kind::Load: {
        const auto var = cg.variables.find(v.base);
        if (var == cg.variables.end()) return false;
        if (var->second.kind == Variable::Kind::Uniform) return true;
        if (var->second.kind != Variable::Kind::Local && var->second.kind != Variable::Kind::Param) return false;
        for (const auto& s : f.stmts)
          if (s.kind == Statement::Kind::Store && s.var == v.base) return false;
        return true;
      }
      case Value::Kind::Chain: return self(self, v.base);
      case Value::Kind::Unary: case Value::Kind::Binary: case Value::Kind::Ternary: case Value::Kind::Construct:
      case Value::Kind::Intrinsic:
        if (v.kind == Value::Kind::Intrinsic && (v.name.rfind("tex", 0) == 0 || v.name.rfind("atomic", 0) == 0))
          return false;
        for (uint32_t a : v.args)
          if (!self(self, a)) return false;
        return true;
      default: return false;
    }
  };
  if (!allConst)
    for (size_t k = 0; k < isConst.size(); ++k)
      if (!isConst[k] && !stable(stable, ival->second.args[k])) return std::nullopt;

  const std::string file = var.loc.source;
  if (file.empty() || f.loc.source != file) return std::nullopt;
  const std::vector<std::string>* lines = sourceLines(file);
  if (!lines || var.loc.line == 0 || var.loc.line > lines->size() || f.loc.line == 0 || f.loc.line >= var.loc.line)
    return std::nullopt;
  const Text text = joinLines(*lines);
  const std::string& s = text.s;

  // The declaration: "<type> name[N] = { ... };" alone on its lines.
  const std::string& declText = (*lines)[var.loc.line - 1];
  const size_t col = declText.find(var.name);
  if (col == std::string::npos) return std::nullopt;
  std::string typeName = trim(declText.substr(0, col));
  if (typeName.rfind("const ", 0) == 0) typeName = trim(typeName.substr(6));  // a local const array
  if (typeName.empty() || !std::all_of(typeName.begin(), typeName.end(), identChar)) return std::nullopt;
  const std::string indent = declText.substr(0, declText.find_first_not_of(" \t"));
  size_t p = text.starts[var.loc.line - 1] + col + var.name.size();
  p = skipSpace(s, p);
  if (p >= s.size() || s[p] != '[') return std::nullopt;
  const size_t lenEnd = matching(s, p);
  if (lenEnd == std::string::npos) return std::nullopt;
  const std::string lenText = s.substr(p, lenEnd + 1 - p);  // "[18]"
  p = skipSpace(s, lenEnd + 1);
  if (p >= s.size() || s[p] != '=') return std::nullopt;
  const size_t open = skipSpace(s, p + 1);
  if (open >= s.size() || s[open] != '{') return std::nullopt;
  const size_t close = matching(s, open);
  if (close == std::string::npos) return std::nullopt;
  const size_t semi = skipSpace(s, close + 1);
  if (semi >= s.size() || s[semi] != ';') return std::nullopt;
  const uint32_t declLine = var.loc.line, endLine = text.lineOf(semi);
  {
    const size_t after = skipSpace(s, semi + 1);
    if (after < s.size() && text.lineOf(after) == endLine) return std::nullopt;  // more code on the line
  }

  // The elements: [start, end) of each expression in the braces.
  std::vector<std::pair<size_t, size_t>> elems;
  {
    size_t q = open + 1;
    while (q < close) {
      const size_t a = skipSpace(s, q);
      if (a >= close) break;
      size_t b = a;
      int depth = 0;
      while (b < close) {
        if (s.compare(b, 2, "//") == 0 || s.compare(b, 2, "/*") == 0) {
          b = skipSpace(s, b);
          continue;
        }
        const char c = s[b];
        if (c == '(' || c == '[' || c == '{') ++depth;
        else if (c == ')' || c == ']' || c == '}') --depth;
        else if (c == ',' && depth == 0) break;
        ++b;
      }
      size_t e = b;  // trim trailing space / comments of the element
      while (e > a && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
      elems.push_back({a, e});
      q = b + 1;
    }
  }
  if (elems.size() != t.array_length) return std::nullopt;

  // The scope: up to the brace that closes the block holding the declaration.
  size_t scopeEnd = std::string::npos;
  {
    int depth = 0;
    for (size_t i = semi + 1; i < s.size(); ++i) {
      if (s.compare(i, 2, "//") == 0 || s.compare(i, 2, "/*") == 0) {
        i = skipSpace(s, i) - 1;
        continue;
      }
      if (s[i] == '{') ++depth;
      else if (s[i] == '}' && depth-- == 0) {
        scopeEnd = i;
        break;
      }
    }
  }
  if (scopeEnd == std::string::npos) return std::nullopt;

  SourceRewrite r;
  r.file = file;
  r.line = declLine;
  r.function = f.name;
  r.kind = "static const table";
  // The declaration line too: overloads of one function name (SHADERDECK's AtlasBlurV) got the same helper twice.
  const std::string table = "sopt_" + f.name + "_" + var.name + "_L" + std::to_string(declLine);
  std::vector<std::pair<size_t, std::string>> otherEntries;  // (index, expression)
  for (size_t k = 0; k < elems.size(); ++k)
    if (!isConst[k]) otherEntries.push_back({k, s.substr(elems[k].first, elems[k].second - elems[k].first)});

  // Uses name[i] in the scope (the same number as the loads), rewritten line by line.
  std::map<uint32_t, std::string> useLines;
  size_t uses = 0;
  for (size_t i = semi + 1; i < scopeEnd; ++i) {
    if (s.compare(i, 2, "//") == 0 || s.compare(i, 2, "/*") == 0) {
      i = skipSpace(s, i) - 1;
      continue;
    }
    if (s.compare(i, var.name.size(), var.name) != 0 || (i > 0 && identChar(s[i - 1])) ||
        identChar(s[i + var.name.size()]))
      continue;
    const size_t b = skipSpace(s, i + var.name.size());
    if (s[b] != '[') return std::nullopt;  // the array used whole
    const size_t e = matching(s, b);
    if (e == std::string::npos || text.lineOf(e) != text.lineOf(i)) return std::nullopt;
    const std::string idx = trim(s.substr(b + 1, e - b - 1));
    for (size_t c = 0; c < idx.size(); ++c) {  // side effects would run twice in the selects
      const bool assign = idx[c] == '=' && (c == 0 || std::string("=<>!").find(idx[c - 1]) == std::string::npos) &&
                          (c + 1 >= idx.size() || idx[c + 1] != '=');
      if (assign || idx.compare(c, 2, "++") == 0 || idx.compare(c, 2, "--") == 0) return std::nullopt;
    }
    std::string repl = table + "_at(" + idx + ")";
    for (auto it = otherEntries.rbegin(); it != otherEntries.rend(); ++it)
      repl = "(" + idx + " == " + std::to_string(it->first) + " ? " + it->second + " : " + repl + ")";
    const uint32_t ln = text.lineOf(i);
    std::string& line = useLines.try_emplace(ln, (*lines)[ln - 1]).first->second;
    // Positions shift as earlier uses on the line are replaced: search from the end of the line.
    const size_t lineStart = text.starts[ln - 1];
    const size_t offFromEnd = (lineStart + (*lines)[ln - 1].size()) - (e + 1);
    const size_t endInLine = line.size() - offFromEnd;
    const size_t startInLine = endInLine - (e + 1 - i);
    line.replace(startInLine, e + 1 - i, repl);
    ++uses;
    i = e;
  }
  if (uses != loads) return std::nullopt;

  // The function's first line holds its return type and name: the table goes before it.
  const std::string& head = (*lines)[f.loc.line - 1];
  const size_t fn = head.find(f.name);
  if (fn == std::string::npos || trim(head.substr(0, fn)).empty()) return std::nullopt;

  std::string tableText = "static const " + typeName + " " + table + lenText + " =";
  {
    std::string body = s.substr(open, close + 1 - open);
    for (auto it = otherEntries.rbegin(); it != otherEntries.rend(); ++it) {
      const auto [a, e] = elems[it->first];
      body.replace(a - open, e - a, zeroOf(t, typeName) + " /* " + it->second + ": picked at the use */");
    }
    // The braces may start on the next line.
    tableText += (s.find('\n', p) < open ? "\n" + indent : " ") + body + ";";
  }
  LineEdit insert{f.loc.line, f.loc.line, {}};
  for (size_t a = 0; a <= tableText.size();) {
    size_t b = tableText.find('\n', a);
    if (b == std::string::npos) b = tableText.size();
    std::string l = tableText.substr(a, b - a);
    if (l.compare(0, indent.size(), indent) == 0) l = l.substr(indent.size());
    insert.lines.push_back(l);
    a = b + 1;
  }
  // The pick per vendor (owner, 2026-10-17; TexBench, 16 entries, 8 reads per pixel, fma per pixel GTX 1660 / UHD 630:
  // local array 479 / 64, static const 464 / 313, select tree 55 / 125): NVIDIA a tree of selects on the index's bits
  // (D3D10 and newer, GL, Vulkan: D3D9's shader model has no integer bit operations; up to 32 entries), AMD and the rest
  // the static const table (RGA: the local array spilled to scratch), Intel the original local array (every edit off).
  const std::string at = table + "_at";
  if (t.array_length <= 32) {
    std::vector<std::string> v;  // the entries without comments; others are picked at the use, as in the table
    for (size_t k = 0; k < elems.size(); ++k) {
      std::string e = isConst[k] ? s.substr(elems[k].first, elems[k].second - elems[k].first) : zeroOf(t, typeName);
      for (size_t c; (c = e.find("/*")) != std::string::npos;) e.erase(c, e.find("*/", c) == std::string::npos ? e.size() : e.find("*/", c) + 2 - c);
      for (size_t c; (c = e.find("//")) != std::string::npos;) e.erase(c, e.find('\n', c) == std::string::npos ? e.size() : e.find('\n', c) - c);
      for (char& ch : e)
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
      v.push_back(trim(e));
    }
    while (v.size() & (v.size() - 1)) v.push_back(v.back());  // a power of two (indices past the end: undefined anyway)
    insert.lines.push_back(kNvTreeIf);
    insert.lines.push_back(typeName + " " + at + "(int i)");
    insert.lines.push_back("{");
    std::vector<std::string> level = v;
    for (int bit = 0; level.size() > 1; ++bit) {
      std::vector<std::string> next;
      for (size_t k = 0; k < level.size(); k += 2) {
        const std::string n = "s" + std::to_string(bit) + "_" + std::to_string(k / 2);
        insert.lines.push_back("\tconst " + typeName + " " + n + " = (i & " + std::to_string(1 << bit) + ") != 0 ? " + level[k + 1] +
                               " : " + level[k] + ";");
        next.push_back(n);
      }
      level = std::move(next);
    }
    insert.lines.push_back("\treturn " + level[0] + ";");
    insert.lines.push_back("}");
    insert.lines.push_back("#else");
  }
  insert.lines.push_back(typeName + " " + at + "(int i) { return " + table + "[i]; }");
  if (t.array_length <= 32) insert.lines.push_back("#endif");
  insert.lines.push_back("");
  insert.lines.push_back(head);
  r.edits.push_back(std::move(insert));
  r.edits.push_back({declLine, endLine, {}});
  for (auto& [ln, l] : useLines) r.edits.push_back({ln, ln, {l}});
  for (auto& ed : r.edits) ed.extra = kNotIntel;
  r.otherEntries = static_cast<uint32_t>(others);
  r.description = "local array " + var.name + lenText + " (" + std::to_string(consts) + " constants" +
                  (others ? ", " + std::to_string(others) + " other" : "") +
                  kVendorText;
  return r;
}

}  // namespace

void oneVersionForAllGpus(std::vector<SourceRewrite>& rewrites) {
  for (SourceRewrite& r : rewrites) {
    for (LineEdit& e : r.edits) {
      if (e.extra == kNotIntel) e.extra.clear();
      for (std::string& l : e.lines)
        if (l == kNvTreeIf) l = kTreeIf;
    }
    if (const size_t at = r.description.find(kVendorText); at != std::string::npos)
      r.description.replace(at, std::string::npos, ") as a select tree (D3D9: a static const table), on every GPU");
  }
}

std::string rewriteSwitch(const SourceRewrite& r) {
  std::string stem = pathFrom(r.file).stem().string();
  for (auto& c : stem)
    if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
  return "SOPT_" + stem + "_" + r.tag + std::to_string(r.line);
}

namespace {

bool isWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool isBlank(char c) { return c == ' ' || c == '\t'; }

std::string codeOnly(const std::string& s) {  // without spaces and a // comment
  std::string out;
  for (size_t p = 0; p < s.size() && s.compare(p, 2, "//") != 0; ++p)
    if (!isBlank(s[p]) && s[p] != '\r') out += s[p];
  return out;
}

// The / and % of a line, up to a // comment. False: something this rewrite does not read (a block comment, /=, %=).
bool divisionOperators(const std::string& s, std::vector<size_t>& ops) {
  for (size_t p = 0; p < s.size(); ++p) {
    if (s[p] != '/' && s[p] != '%') continue;
    const char next = p + 1 < s.size() ? s[p + 1] : '\0';
    if (s[p] == '/' && next == '/') break;
    if (next == '*' || next == '=') return false;
    ops.push_back(p);
  }
  return true;
}

// Start of the operand that ends at `end` (one past its last character): names, calls, indices, swizzles and groups, and
// only where the division really takes that operand (no a * b / c, no unary minus, no "(int) x"). npos: not readable.
size_t leftOperand(const std::string& s, size_t end) {
  size_t p = end;
  while (p > 0) {
    const char c = s[p - 1];
    if (c == ')' || c == ']') {
      int depth = 0;
      size_t q = p;
      do {
        --q;
        if (s[q] == ')' || s[q] == ']') ++depth;
        else if (s[q] == '(' || s[q] == '[') --depth;
      } while (depth > 0 && q > 0);
      if (depth != 0) return std::string::npos;
      p = q;
    } else if (isWordChar(c) || c == '.') {
      --p;
    } else {
      break;
    }
  }
  if (p == end) return std::string::npos;
  size_t q = p;
  while (q > 0 && isBlank(s[q - 1])) --q;
  if (q == 0) return p;
  const char before = s[q - 1];
  if (before == '*' || before == '/' || before == '%' || before == '~' || before == '!' || before == ')' || before == ']')
    return std::string::npos;
  if (isWordChar(before))
    return q >= 6 && s.compare(q - 6, 6, "return") == 0 && (q == 6 || !isWordChar(s[q - 7])) ? p : std::string::npos;
  if (before == '-' || before == '+') {  // only a binary one: a value has to end before it
    size_t r = q - 1;
    while (r > 0 && isBlank(s[r - 1])) --r;
    if (r == 0 || !(isWordChar(s[r - 1]) || s[r - 1] == ')' || s[r - 1] == ']')) return std::string::npos;
  }
  return p;
}

// One past the operand that starts at `begin`; npos: not readable (a unary operator, a cast, a group left open).
size_t rightOperand(const std::string& s, size_t begin) {
  size_t p = begin;
  while (p < s.size()) {
    if (s[p] == '(' || s[p] == '[') {
      int depth = 0;
      do {
        if (s[p] == '(' || s[p] == '[') ++depth;
        else if (s[p] == ')' || s[p] == ']') --depth;
        ++p;
      } while (depth > 0 && p < s.size());
      if (depth != 0) return std::string::npos;
    } else if (isWordChar(s[p]) || s[p] == '.') {
      ++p;
    } else {
      break;
    }
  }
  if (p == begin) return std::string::npos;
  size_t q = p;
  while (q < s.size() && isBlank(s[q])) ++q;
  return q < s.size() && (isWordChar(s[q]) || s[q] == '(') ? std::string::npos : p;
}

bool divisionAsUint(std::string& line, size_t index, const IntDivision& d);

// A line with float divisions too (2026-11-11: i % 3 next to i / 3.0 kept the line as it was): operators matched to
// divisions by order. Text and emission order agree unless a division is inside another's right operand (emitted
// before it, written after it; one in a left operand comes first both ways): every right operand readable and holding
// no other operator. The proven signed ones done as uint. False when nothing changed.
bool mixedAsUint(std::string& line, const std::vector<size_t>& ops, std::vector<IntDivision> divisions) {
  std::sort(divisions.begin(), divisions.end(), [](const IntDivision& a, const IntDivision& b) { return a.seq < b.seq; });
  for (size_t k = 0; k < ops.size(); ++k) {
    size_t rightBegin = ops[k] + 1;
    while (rightBegin < line.size() && isBlank(line[rightBegin])) ++rightBegin;
    const size_t b = rightOperand(line, rightBegin);
    if (b == std::string::npos) return false;
    for (size_t j = k + 1; j < ops.size(); ++j)
      if (ops[j] < b) return false;
  }
  size_t changed = 0;
  for (size_t k = ops.size(); k-- > 0;) {
    const IntDivision& d = divisions[k];
    if (d.isFloat || !d.isSigned || !d.proven || d.compileTime || d.rows == 0) continue;
    if (!divisionAsUint(line, k, d)) return false;
    ++changed;
  }
  return changed > 0;
}

// `line` with its operator number `index` done as uint; false when an operand cannot be read.
bool divisionAsUint(std::string& line, size_t index, const IntDivision& d) {
  std::vector<size_t> ops;
  if (!divisionOperators(line, ops) || index >= ops.size()) return false;
  const size_t op = ops[index];
  size_t leftEnd = op;
  while (leftEnd > 0 && isBlank(line[leftEnd - 1])) --leftEnd;
  size_t rightBegin = op + 1;
  while (rightBegin < line.size() && isBlank(line[rightBegin])) ++rightBegin;
  const size_t leftBegin = leftOperand(line, leftEnd), rightEnd = rightOperand(line, rightBegin);
  if (leftBegin == std::string::npos || rightEnd == std::string::npos) return false;
  const auto sized = [](unsigned rows) { return rows > 1 ? std::to_string(rows) : std::string(); };  // uint2(scalar) does not parse
  const std::string left = line.substr(leftBegin, leftEnd - leftBegin), right = line.substr(rightBegin, rightEnd - rightBegin);
  const bool literal = std::all_of(right.begin(), right.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
  line = line.substr(0, leftBegin) + "int" + sized(d.rows) + "(uint" + sized(d.leftRows) + "(" + left + ") " + line[op] + " " +
         (literal ? right + "u" : "uint" + sized(d.rightRows) + "(" + right + ")") + ")" + line.substr(rightEnd);
  return true;
}

}  // namespace

std::vector<SourceRewrite> intDivRewrites(const Effect& fx, const RegionOptions& opt) {
  std::vector<SourceRewrite> out;
  std::map<std::pair<std::string, uint32_t>, std::vector<IntDivision>> byLine;
  for (auto& d : intDivisions(fx, opt)) byLine[{d.file, d.line}].push_back(std::move(d));
  for (const auto& [where, divisions] : byLine) {
    const auto& [file, line] = where;
    const bool mixed = std::any_of(divisions.begin(), divisions.end(), [](const IntDivision& d) { return d.isFloat; });
    const unsigned rows = divisions[0].rows;
    if (!mixed && (rows == 0 || !std::all_of(divisions.begin(), divisions.end(), [&](const IntDivision& d) {
          return d.isSigned && d.proven && !d.compileTime && d.rows == rows && d.leftRows == divisions[0].leftRows &&
                 d.rightRows == divisions[0].rightRows;
        })))
      continue;
    const std::vector<std::string>* lines = sourceLines(file);
    if (!lines || line == 0 || line > lines->size()) continue;
    std::string text = (*lines)[line - 1];
    if (source::trim(text).rfind('#', 0) == 0 || text.find('"') != std::string::npos) continue;
    // A macro on the line: the text of an operand is not what gets compiled (BUFFER_SIZE / RESV_SCALE did not parse as uint2).
    const auto expanded = fx.ppLines.find({file, line});
    if (expanded == fx.ppLines.end() || codeOnly(expanded->second) != codeOnly(text)) continue;
    // Macros that expand to divisions, or float divisions on the line, make the counts differ.
    std::vector<size_t> ops;
    if (!divisionOperators(text, ops) || ops.size() != divisions.size()) continue;
    if (!mixed) {
      bool ok = true;
      for (size_t k = ops.size(); k-- > 0 && ok;) ok = divisionAsUint(text, k, divisions[0]);
      if (!ok) continue;
    } else if (!mixedAsUint(text, ops, divisions)) {
      continue;
    }
    SourceRewrite rw;
    rw.file = file;
    rw.line = line;
    uint32_t nearest = 0;
    for (const auto& f : fx.cg->functions)
      if (f->loc.source == file && f->loc.line <= line && f->loc.line >= nearest) {
        nearest = f->loc.line;
        rw.function = f->name;
      }
    rw.kind = "int to uint";
    rw.tag = "U";
    rw.description = "integer division as unsigned (both sides proven not negative; same result)";
    rw.edits.push_back({line, line, {text}, " && __RENDERER__ >= 0xa000"});
    out.push_back(std::move(rw));
  }
  return out;
}

std::set<std::pair<std::string, std::string>> usedFunctions(const Effect& fx) {
  std::set<std::pair<std::string, std::string>> used;
  if (!fx.cg) return used;
  std::set<std::string> names;  // unique names (overloads share them)
  std::vector<std::string> todo;
  for (const auto& [name, type] : fx.cg->entryPoints) todo.push_back(name);
  while (!todo.empty()) {
    const std::string name = todo.back();
    todo.pop_back();
    if (!names.insert(name).second) continue;
    for (const auto& f : fx.cg->functions)
      if (f->uniqueName == name) {
        used.emplace(f->loc.source, f->name);
        todo.insert(todo.end(), f->calls.begin(), f->calls.end());
      }
  }
  return used;
}

std::vector<SourceRewrite> sharedRewrites(std::vector<EffectRewrites>& effects, std::vector<std::filesystem::path>& effectOf) {
  auto sameEdits = [](const SourceRewrite& a, const SourceRewrite& b) {
    return std::equal(a.edits.begin(), a.edits.end(), b.edits.begin(), b.edits.end(), [](const LineEdit& x, const LineEdit& y) {
      return x.first == y.first && x.last == y.last && x.lines == y.lines && x.extra == y.extra;
    });
  };
  auto holdsIn = [&](const SourceRewrite& rw, const EffectRewrites& e) {
    if (!e.used.count({rw.file, rw.function})) return true;
    return std::any_of(e.found.begin(), e.found.end(), [&](const SourceRewrite& o) {
      return o.file == rw.file && o.tag == rw.tag && o.line == rw.line && sameEdits(o, rw);
    });
  };
  std::vector<SourceRewrite> out;
  std::set<std::pair<std::string, std::string>> seen;  // (file, switch tag + line)
  for (const EffectRewrites& e : effects)
    for (const SourceRewrite& rw : e.found) {
      if (!seen.insert({rw.file, rw.tag + std::to_string(rw.line)}).second) continue;
      if (!std::all_of(effects.begin(), effects.end(), [&](const EffectRewrites& o) { return holdsIn(rw, o); })) continue;
      effectOf.push_back(e.effect);
      out.push_back(rw);
    }
  return out;
}

std::vector<SourceRewrite> tableRewrites(const Effect& fx) {
  std::vector<SourceRewrite> out;
  if (!fx.cg) return out;
  for (const auto& f : fx.cg->functions)
    for (const auto& s : f->stmts)
      if (s.kind == Statement::Kind::Init)
        if (auto r = tableRewrite(*fx.cg, *f, s)) out.push_back(std::move(*r));
  return out;
}

}  // namespace sopt::fx
