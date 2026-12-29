# Project history (moved out of CLAUDE.md on 2026-10-09)

The full CLAUDE.md as it stood on 2026-10-09: decisions, measurements and reports in the order they happened. CLAUDE.md now keeps only the rules, commands, layout and open items and points here. Search this file (grep) for a topic before re-deriving it.

## Working with the owner
- No personal data in the repository (owner, 2026-10-05: GDPR): no names, handles or other details of testers or
  other people next to reports, results or notes; a report is described by its hardware and driver only.
  Owner (2026-10-06): telling him in chat who uploaded a report (name, email) is welcome, so he can thank them; never
  outside the chat (repo, commits, notes, site).
- Owner's principle (2026-09-26): fewer instructions at equal measured speed are still
  better (less power; faster once the bottleneck moves). Timings (M4 harness) inform, they
  do not veto such variants. ReShade's own performance statistics need a look too (owner is
  not sure they are consistent).
- Christian (CeeJay, SweetFX/ReShade). Communicates in Danish; prefers brief, direct answers.
  Hardware (owner, 2026-10-01): NVIDIA GTX 1660 and an Intel NUC; no AMD card (AMD numbers come
  from RGA / ACO only).
- PNGs (owner, 2026-10-06): run every PNG sent to the owner or committed through ECT -5 first (scratchpad ect/build/ect
  -5 -strip -quiet; oxipng -o 4 as fallback): a ShaderLab render went from 8.3 MB to 13 KB. Costs no tokens (one quiet
  local command); image tokens depend on pixel size, not file size.
- When asking the owner to do or download something, repeat the links/files in that message
  (resend packages, give the CI run link) so nothing has to be searched for in the thread.
- Versions (owner, 2026-10-05): raise the last digit of `project(sopt VERSION ...)` in every build sent to the
  owner or testers (0.5.0 -> 0.5.1 -> ...), so each report's header names the build that made it; the release
  then sets the next minor version.
- Do not implement your own improvisations or design changes without asking first.
  Implementing the agreed milestone plan is fine; flag anything beyond it.

- Cost models (owner, 2026-10-03): make a new cost model as OpBench reports come in and update existing
  ones when new data shows they are off; cards with identical costs share a model, cards that differ get
  their own. AMD models (2026-10-03, ops.cpp): scaled so one plain VALU instruction (the card's measured
  add) = 4, since OpBench's mad base carries extra issue cost on AMD (two scalar constants: 8-byte VOP3 fma
  on RDNA, an extra v_mov on GCN); amd-rdna2 (680M + RX 6950 XT; the 680M rerun with OpBench 0.3.0, amd-radeon-680m-rembrandt-v3.csv, equals the 6950 XT within ~0.2 on every tput test despite 45% reference drift: the v1 680M run was clock-distorted), amd-rdna4 (RX 9070 XT,
  units as measured: its fma base dual-issues and add also measures 4), amd-gcn5 (Renoir), amd-terascale2
  (HD 7400M, VLIW: abs not free, no folds). CostModel::sameMinMaxOnly (rdna2, gcn5): only max(max) /
  min(min) fold (v_max3 / v_min3), min(max) is an instruction (measured: max3 ~1, minmax ~3 units).
  Targeted searches (ff/amd, 20 s, the four AMD models): sign -> the mad_sat form (cost 9) on all four (rdna2 19,
  rdna4 38, gcn5 20, terascale2 17), lerp -> mad(t, b - a, a) (rdna2 9 -> 8, gcn5 12 -> 8, rdna4 10 -> 9); round /
  floor / ceil / frac / clamp / select / pow / exp: nothing cheaper.

## Commands
- Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`
- Tests: `ctest --test-dir build --output-on-failure` (or `build/sopt-tests [filter]`)
- CLI: `build/sopt examples/screen.sopt --stats`
- Library: `build/sopt --check-library [--library-file F]` checks every rule (used by default, `--no-library`)
- FX: `build/sopt-fx -I <reshade-shaders>/Shaders -o out <dir or .fx>... [--isa --sass]`
  (`--list --skips` shows regions, facts and why statements were skipped)
  (`--region F[:L]` searches only matching regions, e.g. long runs: `--region ASCII.fx:254 --time 600`;
  the report's "search limit hit (levels complete to X of Y)": exhaustive up to order-model level X of Y)
- Bench: `build/sopt-bench --examples examples [--cost-model rdna3]` and
  `build/sopt-bench --planted 12 --size 3 --inputs 3 --time 30`
- ISA ranking: `SOPT_FXSTAT=... SOPT_RGA=... build/sopt examples/factor.sopt --isa`,
  Backend normalization (M4): `sopt-fx ... --backends` ($SOPT_FXSTAT; $SOPT_FXC =
  sopt-fxc.exe, tools/fxc, run under Wine with Microsoft's d3dcompiler_47.dll off Windows).
  NVIDIA: `SOPT_PTXAS=... SOPT_NVDISASM=... build/sopt ... --sass` (pip:
  nvidia-cuda-nvcc-cu12 for ptxas, nvidia-cuda-nvdisasm for nvdisasm).
  Harness (M4, Windows): `sopt-host --api dx11|vulkan --bench` with ReShade (full add-on
  support) and `sopt-timer.addon64`; one click: `run-bench.bat` (tools/windows/README.md: ReShade64.dll or
  the ReShade add-on setup exe + a test package next to it; DX11 + Vulkan, screenshots, results zip);
  CI artifact Test-Host.
  Tools: ReShade-Testing-Initiative (`build_reshade_testing_initiative.sh`, needs
  spirv-tools, flex, bison) and RGA 2.14 (`rga-linux-2.14.tgz` from GitHub releases).

## Layout
- `src/ir`: op table (`ops.cpp`: exactness, base set, Shape, cost models generic/rdna3/
  nvidia/search, `CostModel::opCost` per width), float32 evaluator (`evalNode` is the one
  vector-aware node evaluation), hash-consed Expr DAG (Node: type, swizzle, up to 4
  operands, vector constants; `inferType`), `.sopt` parser (floatN inputs, swizzles,
  constructors), printer.
- `src/verify`: test/sample point generation (vector inputs as scalar slots, see
  `slotDecls`/`PointSet::slotOf`), block evaluation (component columns), metrics and
  budget checks per component, V2 exhaustive verification (`compareExhaustive`).
- `src/search`: `enumerator` (bottom-up by cost, observational equivalence on
  fingerprints; affine (default, `--no-affine`): outer p * v + q solved by least squares
  at the goal check, affine chains / two-constant mad, lerp / sign flips / c / v not
  stored; `--order-model`: levels by one cost model, hits/ranking by the objective,
  entries with objective cost >= target not stored, level lists sorted by objective;
  inner (default, `--no-inner`): target ~ p * u(v + c) + q for u = rcp/sqrt/rsqrt, c
  from a linear reparametrization + Gauss-Newton, then the affine fit; pure helpers
  lerp/step not enumerated unless `--helpers`, see `isPureHelper` in ops.hpp) and `driver` (CEGIS loop, stage-2 filter, V1 verification, grouping).
- `src/measure`: `isa` emits a candidate as a ReShade FX effect, runs fxstat + RGA and
  parses the pixel shader's ISA cost; `sass` emits a PTX kernel (inputs loaded and
  stored back so they live in registers), runs ptxas + nvdisasm and counts SASS.
  `backends` (M4 normalization): the same effect through fxstat's optimized SPIR-V
  (pixel "alu" count, canonical spirv-dis text) and ReShade's HLSL through Microsoft's fxc
  -O3 (sopt-fxc; instruction lines of the disassembly); identical code to the original =
  "same" (the compiler already does it on that backend). sopt-fx report columns spirv / dxbc
  and variant comments. Corpus 2026-09-26 (45 regions, 87 variants): DXBC after fxc
  identical to the original for 16 (Daltonize's 0 * x / 1 * x terms, PerfectPerspective
  y * 16 / 9 folding, qUINT_dof floor: fxc does them, they only help the SPIR-V path),
  fewer for 58, more for 2 (Temporal_AA rational forms, faster in AMD/NVIDIA ISA). SPIR-V
  identity is too strict (inputs read from the test texture differently, e.g. Daltonize
  folds to 0 alu in both): counts only; DXBC identity is meaningful.
- Test Host (owner, 2026-10-06: "one test host to rule them all", ease of use): `Test-Host.bat` menu (IEEE 754 test on
  every / one API, an Effects\ effect on every API, the host with ReShade on a chosen API by hand, the benchmark,
  Results\ / Effects\ / guide); scripts bin\run-test.ps1 / run-bench.ps1 / common.ps1 (ReShade per API: d3d9.dll,
  dxgi.dll for dx10-12, opengl32.dll, Vulkan layer env); package staged as Test-Host\ (CI artifact Test-Host
  (owner, 2026-10-06: three downloads, SweetOpt / GPU Blueprint / Test Host; was sopt-windows-tools; sopt-fxc.exe moved to SweetOpt's bin\, sopt-fx finds it next to itself when $SOPT_FXC is unset: executableDir()), release Test-Host-<v>.zip; docs/TestHost.html = README.html; run-bench.bat gone).
  sopt-host `--api dx9|dx10|dx11|dx12|vulkan|gl` (d3d12.dll loaded at run time; depth pass on all but GL: depth9.hlsl
  float math vs_3_0 + ps_3_0, depth.hlsl as vs_4_0 / vs_5_0). sopt-timer shot mode (ShotAfter / SOPT_TIMER_SHOT=N: N
  frames with a rendered technique and 7 s for ReShade's banner, save_screenshot, WM_CLOSE 3 s later; 60 s timeout).
  Checked under Wine (mingw ReShade, Microsoft d3dcompiler_47, WINEDLLOVERRIDES dxgi=n,b etc.): host alone all six APIs;
  with ReShade + IEEE test screenshots for dx9 / dx10 / dx11 / gl; dx12 crashes in Wine's vkd3d with ReShade loaded
  (also without the add-on), Vulkan layer does not load under Wine: both need the owner's Windows run. PowerShell parse
  checks and a stub-host dry run with pwsh 7 (scratchpad pwsh/pwsh).
  Owner's first Windows run (0.6.2, GTX 1660, 2026-10-06): all six APIs ran and saved screenshots; Vulkan loaded the installed
  ReShade (implicit layer VK_LAYER_reshade in C:\ProgramData\ReShade, limited add-on build: sopt-timer skipped, no auto shot,
  window not closed): our layer is now VK_LAYER_sopt_reshade and DISABLE_VK_LAYER_reshade_1=1 keeps the installed one off
  (0.6.3); run-test.ps1 flags "Skipped loading add-on". Results in tools/reshade/IEEE754.md (+ results/*.png): D3D10/11/12
  identical; fxc rewrites !(x < 1) to ge (NaN wrong; IEEE strictness keeps lt + movc), NVIDIA GL / Vulkan too; Vulkan run-time
  inf comparisons fail (no SignedZeroInfNanPreserve: the driver may assume no inf / NaN) plus the ordered != bug; the effect's
  totals line disagrees with its cells on D3D (fxc compiles the loop differently: context-dependent folding).
  Fixed (owner's go): pass 1 runs every test once into a 62 x 1 RGBA8 texture, cells and totals read it (0.6.4). Owner: D3D9 not
  following IEEE 754 is a ReShade issue (effects should behave the same on every API; ReShade has built-in workarounds,
  more may be needed), not a sopt issue.
  Owner's 0.6.4 run (GTX 1660): all six APIs OK and closed by themselves (Vulkan with our layer); totals = cells (D3D 7 / 21 / 5);
  Vulkan / GL / D3D9 identical to the first run; D3D's `inf - inf is NaN` (Literal) flipped to FAIL in the first pass (fxc
  folds by context). Task 76 waits only on showing crosire (IEEE754.md + results/).
  DX9 text (owner, 2026-10-06: only if a DX9 test is needed again): CeeJay's ASCII.fx stores 5x5 glyphs in floats (24 mantissa
  bits + the sign bit, pixel = frac(abs(n * exp2(-x - 1))) >= 0.5), usable to give the IEEE test's SM3 path real text (7x13 font =
  4 floats per glyph, ~60 used glyphs + text 3 chars per float, fits ps_3_0's 224 constant registers).
- `tools/windows` (Windows bench, owner 2026-10-01: one folder, documented in its README.md;
  `run-bench.ps1` / `.bat`: own run folder and ReShade.ini, ReShade as dxgi.dll for DX11 and as a
  Vulkan layer via VK_ADD_LAYER_PATH / VK_INSTANCE_LAYERS, sopt-timer Screenshots=1).
  `tools/windows/timer` (sopt-timer, ReShade add-on): passive per-technique GPU timestamps (median,
  p10-p90, 60-frame mean like ReShade's statistics); bench walks the bundle's sopt-*.ini
  presets, renders each X_orig / X_sopt pair itself on the frame before any effect (A B B A /
  B A A B, per-frame paired difference), writes sopt-timer.csv. ReShade does not send an
  add-on the events its own render_technique causes: validity = the chain rendered the
  technique this frame. D3D11 frames bracketed by TIMESTAMP_DISJOINT (ReShade never checks).
  `tools/windows/host` (sopt-host): DX11 / Vulkan window, fixed image, vsync off; Vulkan loaded at
  run time; synthetic depth (owner's go 2026-09-27): z prepass of a procedural scene,
  reversed Z, 256x144 grid in 144 draws (generic depth skips <= 3 vertices / <= 8 draws),
  shaders depth.hlsl -> depth_dxbc.h (Microsoft D3DCompile) and depth.vert -> depth_spv.h;
  D3D11 SV_VertexID excludes the start vertex, so ids come from a vertex buffer. Checked
  under Wine with ReShade + DisplayDepth (DX11) and a Vulkan run. CI builds sopt-timer.addon32 too. Headers vendored: third_party/reshade-addon (ReShade 6.8.0 API, ImGui 1.92.5),
  third_party/vulkan. Add-on must be built with MSVC (member functions returning small
  structs differ between MSVC and mingw ABIs); tested under Wine/DXVK/lavapipe with a mingw
  ReShade (DX11 end to end; Vulkan host presents; ReShade Vulkan layer untested there).
- `third_party/reshadefx`: ReShade 6.8.0 FX lexer/preprocessor/parser, unmodified
  except `symbolic_macros`, `\` -> `/` and case-insensitive lookup for #include names off Windows (built as C++17). `src/fx/codegen`: its codegen interface recorded as a dataflow graph
  (values with seq/block, statements Init/Store/Return, loops, samplers, uniforms).
- `src/fx/frontend`: `loadEffect` (ReShade's predefined macros; `ppLines` maps source
  lines to preprocessed text), `extractRegions`: pixel-reachable functions, statement
  text checks (alone on its lines, no macros outside fetch calls), IR building (leaves =
  variable + member chain with used components, or texture fetch call text in current
  syntax: `modernFetch` turns deprecated tex2Doffset/tex2Dlodoffset/tex2Dgather(s, c, n)
  into tex2D(s, c, o)/tex2Dlod(s, c, o)/tex2DgatherR..A (owner via crosire)), windows
  (single-use temporaries inlined), ranges (`Range`, reaching definitions, loops),
  budget from use, and a second parse at 5120x1440 (32:9) to drop resolution-dependent ones.
- `src/fx/variants`: `compiledCost` (contraction, modifiers, swizzles free), variant
  files (switch per region, `SOPT_ALL`, overlap resolution), Markdown report.
  `src/cli/fx_main.cpp`: sopt-fx (parallel search, filters, --isa/--sass, re-parse).
  `src/cli/console`: terminal output of sopt / sopt-fx (owner, 2026-10-04): title box "sopt-fx <v>  -  by
  CeeJay.dk", section headings, progress bars with a percentage scale and time left (search: per unique
  region; measurement: per region with variants); colors / UTF-8 blocks only on a terminal (isatty, Windows VT
  mode; NO_COLOR, TERM=dumb off), block characters as explicit UTF-8 bytes (MSVC without /utf-8).
- `bench/bench.cpp`: example suite + planted problems. `examples/*.sopt` with `# expect:`.

## Invariants (do not break)
- CPU evaluation is the float32 reference. Never enable FP contraction or fast-math
  (`-ffp-contract=off`, MSVC `/fp:precise`). Use `f` suffixes; never promote to double
  inside evaluation.
- `eval_golden_exact_ops` hashes must match on MSVC, GCC and Clang. If an exact op's
  semantics change intentionally, regenerate the hashes and say so.
- All non-leaf op costs >= 1 in every cost model, fusedAdd included (levels are
  well-founded). Bank entries are appended in
  cost order; operands always have lower index.
- Undefined inputs are don't-care: points where the target is not finite are skipped.
- Accuracy rule (owner): besides the budget vs the float32 original, a candidate passes
  a point if at least as close to the exact value as the original (or within the budget
  of it). Exact values: `verify/exact` (double, only for metrics; never mixed into the
  float32 evaluation). Not for Exact budgets. Less accurate candidates (`--loose`, owner:
  "list them with their accuracy, the user decides") are Klass::LessAccurate; the
  enumerator accepts them as hits, the driver caps them at maxLoose. Bench: same
  results and first-hit times with and without the rule (examples + 12 planted);
  verification ~9% slower (exact evaluation).
- GPU approximations (owner, 2026-09-26): profiles `gpu+` / `gpu-` (Profile::ulpStep) move
  every inexact op's result (rcp, rsqrt, div as a * rcp(b), exp, log, sin, cos, pow; not
  sqrt, which the op table counts exact) one float step up / down; verification runs 6
  profiles. Rel budgets are relative to |t| itself (`relBase`: max(|t|, 1e-30); the old
  max(1, |t|) floor made them absolute below 1). Both together reject the partial fraction
  depth rewrite (cancellation near t = 1).
- Accuracy variants (owner, 2026-09-26; `Options::accuracyVariants`, default on,
  `--no-accuracy-variants`): `Accepted::moreAccurate` = error vs exact at most 1/4 of the
  original's (rel, and abs not worse), needs the accuracy rule. Kept up to
  `accuracySlack` (8) above the target's static cost; sopt-fx keeps them when not faster if
  at most 1 instruction slower per measured vendor (`Variant::accuracyOnly`, listed last,
  "more accurate (not faster)", max 2 per region, never SOPT_AUTO). Search side:
  `SearchConfig::rational` emits the inner rcp fit p / (v + c) + q also as
  (v - r) * rcp(mad(v, 1/q, c/q)) (no final cancellation; r snapped to a zero of the target,
  near-integer constants rounded). Found: ReShade depth (t - 1) * rcp(mad(t, 1 - F, -1)).
  Bench (examples + 12 planted, vs the day before): same results and first-hit times except
  depth_far (best 28, the accuracy variant, instead of the rejected 24) and planted_1 (its
  cost-13 candidate is now "less accurate": near the target's zeros its relative error is
  3e-4 where the original's is float precision; the old floor hid it); verify ~1.5x (6
  profiles). sopt-fx (ReShade.fxh, facts file): the depth variant is written as "as
  accurate, more accurate (not faster)", amd 7 -> 8, nv 12 -> 12.
  Corpus (12 packages): 45 -> 35 regions with variants. Rightly lost: MXAO x2, Tonemap
  (partial fractions), ColorIsolation x2 (dropped a divide-by-zero guard, abs(d) < 1e-6 ?
  1e-6 : d), Flashlight x2 (were less accurate); by the rule, likely harmless: BloomingHDR,
  Flair, EyeAdaption (t * (1 - t) -> t - t * t loses relative precision near t = 1 without
  fma); falsely lost: Vignette x2 (XOR x + y - 2xy: zero crossing, both cancel). New: PD80
  Bloom 342-343, iMMERSE FILMGRAIN 287 (faster and more accurate), AstrayFX Smart_Sharp 538.
  Then (owner's go) error-scale floor: Rel budgets relative to max(|t|, S), S = the target's
  running rounding-error bound / unit roundoff (ExactEvaluator::withScale, relBase(t, s)):
  absolute-like where the original itself cancels (Vignette XOR back), relative where the
  small value is exact (depth partial fraction, MXAO, t - t * t stay rejected). Bench: examples
  identical, planted_1 recovered (0 not recovered, 1 needs-sharing).
  Noise guard (2026-09-27, found in the corpus; owner: fine for now): hashes like
  frac(sin(dot(uv, k)) * 43758.5) became 0.0 / uv.x / uv.y as "less accurate" (float32 sin
  of large arguments is chaotic, the original is off by up to 1 from exact, and the
  error-scale floor made rel budgets accept anything). `followsExact` (driver): if the
  original's max error vs exact > 10% of its range (4096 random points), Budget::vsExact
  and Budget::errorScale are off (RunResult::exactOff). Corpus: 45 -> 41 regions (ASCII,
  Common GetRandom, GrainSpread, Limbo_Mod dither gone); bench unchanged. Owner (2026-09-27):
  variants should be better in some way, faster or more accurate or both; faster usually
  matters more (8-bit output hides most error); accuracy is written next to each variant
  and the user chooses. Noise (owner, 2026-09-27): A for now = the guard above (the float32
  original is the only reference, so only same-noise rewrites pass); B later = a noise mode
  (variants must stay noise: same range, similar mean/spread, uniform histogram, no
  neighbour correlation) that could swap in cheaper hashes.
- Inexact ops (rsqrt, rcp, div, pow, exp, log, sin, cos) are never classified bit-exact.
  Div is inexact because GPUs lower it to a * rcp(b) with an approximate rcp.
- Contraction (profile `gpu`, cost model `fusedAdd`) uses one rule, `fusedArg` in
  `expr.cpp`: an add/sub over a single-use mul (or div) is one fma.
- Pure helper intrinsics (lerp, step, later smoothstep/length/...) are not enumerated
  during search (owner's rule: their expansions are tried anyway). Single-instruction
  intrinsics and modifiers (mad, clamp, saturate, rcp, rsqrt, ...) are.
- Every new search technique goes behind a flag and must improve time-to-best on the
  bench (section 6 of the design) before becoming default, unless the owner decides
  otherwise (shared leaves, subtrees and cut points: default by the owner's decision, 2026-09-27;
  top-down split and library 2026-09-29, two-phase 2026-10-01). Tests that check what the bank alone
  reaches (test_rewrites expectRewrite) turn off overflow, shared leaves, subtrees, cuts, top-down,
  two-phase and the library.

## Known limitations (v1, by design)
- Bank cost is tree cost: solutions that need a shared intermediate value are missed
  (bench marks them `needs-sharing`). Planned fix: shared leaves (M7).
- Bank limit (2M entries) is reached around cost 8 with 3 inputs; ternary ops dominate.
- One output (float1..4). Vector ops are enumerated only at the target's width (and
  float1); no constructors or swizzles of computed vectors are enumerated. dot/length/
  normalize/distance are pure helpers (not enumerated): their expansions over input
  components are, so e.g. length(v) * length(v) -> dot expansion needs --max-bank 5000000.
- M2 done criteria changed (owner's helper rule): c.r*a + c.g*b + c.b*c -> dot(...) and
  sqrt(dot(v, v)) -> length(v) cost the same on GPUs; they are readability rewrites
  (optional post-search step), not search results. Real vector wins are the examples
  (normalize_length, length_squared).
- V2 checks the cheapest 20 alternatives when the domain has <= 2^24 points; elsewhere V3
  proves a bound where it can (often only part of the domain); the rest is sampled.
- `generic` costs are placeholders. `rdna3` is calibrated per op on gfx1100 but misses
  context effects (min(max()) -> med3, extra v_mov for some constants); `--isa` covers them.
- `rdna3` and `nvidia` enumerate in `search` order by default (rdna3's cheap ops,
  transcendentals at half cost). Bench (rdna3 objective, 11 examples + 36 planted): search 38 found,
  rdna3 order 37, generic order 36 (loses cheap-op planted problems). `rdna3` is the default
  objective. With a separate order, dedup keeps the order-cheapest program
  of a value, not the objective-cheapest.
- normalize_x (x * rsqrt(x*x + y*y), rdna3 cost 28, two inputs) is not reached by any
  order: the bank fills first.
- NVIDIA data is the CUDA compiler (ptxas), not the graphics driver's; the MUFU weight
  (8x on sm_86+, 4x on sm_75/80) is from memory of the CUDA guide's throughput table; 4x on
  sm_75 confirmed by opbench on the GTX 1660 (sm_86+ still unverified).
- Inner fitting covers u(v + c) for u = rcp/sqrt/rsqrt only (one inner shift, no inner
  scale: exp/sin/log need one); it costs up to ~40% generation speed on planted problems.
- Affine and inner fitting use the fingerprint points, so exact budgets rarely fit.
  With `--no-inner`, inner constants (the c in rcp(t + c)) must come from the constant pool.

- sopt-fx: statements need ops >= 2 and <= 24, <= 4 inputs / 8 components; returns only
  when `return` starts the line. Windows: single-use temporaries declared once in the
  same block, and same-variable chains (`findChain`: the root is a whole-variable store,
  chain members in its block with no other reads of intermediate values;
  `leavesUnchanged` checks every leaf reads the same value at the root). Windows across
  #if lines get `Region::guard` (`spanGuard`: the taken branch of every #if group with a
  directive in the span; variants use `#if SW >= k && guard`, removed statements
  `#if SW < 1 || !(guard)`). --max-statements / --max-ops bound regions. Fetches
  nested in another fetch's arguments, user function calls and control flow end a
  region. Ranges are per variable (one interval for all components), unions over
  branches (no path sensitivity); back buffer assumed 8-bit SDR; pixel shader inputs
  come from the passes' vertex shaders (PostProcessVS texcoord = [0, 1] by name), else
  semantic conventions (owner): TEXCOORD0..9 = [0, 1] as a fact, SV_Position = pixels [0, 7680] (8K, `--max-width`; hardware limit 16384; the texcoord
  budget is 0.01 px at the same width),
  COLOR only a suggestion [0, 1] (often abused); struct input members by their semantic. Variants of regions with assumed ranges are not written
  (sampling misses rare-event differences, e.g. CRT.fx corner()). The static cost
  model gains only survive `compiledCost`; with --isa/--sass most remaining
  single-statement gains in SweetFX turn out to be compiler-done already.
- Result on reshade-shaders + legacy + SweetFX (chain windows, accuracy rule, loose 100):
  53 effects, 0 parse failures, 731 regions, 22 with gains (new: FilmicPass.fx:87-90
  sigmoid 1 / (1 + exp(a / 2)) as a rational, less accurate 6.5e-5, amd 10 -> 7,
  nv 19 -> 13); all variants compile (231 HLSL/SPIR-V builds). With the facts file
  (depth [0, 1], FAR_PLANE [100, 10000]) sopt-fx finds ReShade.fxh's reversed depth
  rewrite itself: as accurate (1.3e-7 vs exact, original 2.3e-4), amd 7 -> 6, nv 12 -> 11.
  Earlier, slim + SweetFX: 33 effects, 283 regions, 11 with measured gains (Daltonize 0*x terms: NVIDIA only; Vignette XOR dot: AMD 3 -> 2,
  NVIDIA 4 -> 3); all variants compile to HLSL and SPIR-V (spirv-val) for every switch.

- Owner's decisions (M3 review): variants are kept if faster for any measured vendor
  (per-vendor code: `SOPT_AUTO = 1` in variant files picks per `__VENDOR__` the
  variant measured fastest, `vendorPick`; default 0 = unchanged; `__DEVICE__` later, M5;
  per API too (owner, 2026-09-27): DX9-DX12 (`__RENDERER__ < 0x10000`) skip variants fxc
  compiles to the original's code or to more DXBC, a separate line only where the pick differs); `SOPT_ALL = k` uses the
  last variant where a region has fewer; constant-input regions are skipped; assumed
  ranges: track facts further (done for vertex shaders) and ask the user for missing
  ranges (done: sopt-facts.txt + `--facts`, interactive `--ask`; user ranges apply in
  the range propagation, key "<file> <function|global> <variable>"); dataflow cut
  points to split windows: try in M7.
- Problem inputs (owner 2026-09-25: keep such variants, mark them, the user decides):
  `verify/problems` (`findProblemRanges`, run on every accepted candidate in the driver)
  finds input values where a verified variant still fails, e.g. rcp(0.01 * F - 2) at
  F = 200, which sampling cannot hit: zeros / domain edges of rcp, div, rsqrt, sqrt, log
  and pow operands that depend on one scalar input, a full check at each, widened to the
  failing interval. Shown in the report, the variant comment and `sopt` output with the
  fine ranges ("fails at F = [200, 200.00002] (NaN/inf at some), fine on ..."); never
  picked by SOPT_AUTO. Not covered: operands of several inputs or vectors.
  ui_min/ui_max stay facts (owner: values forced outside them are not guaranteed).
  FAR_PLANE stays [100, 10000] (hard limits [1, int max]; the shipped ReShade.fxh depth
  rewrite fails for F in [1, 1.2342985]).
- Preprocessor definitions (owner: compile-time constants): user-changeable numeric
  ones (`used_macro_definitions`) stay symbolic via a small hook in the vendored
  preprocessor (`symbolic_macros`: code uses become the identifier `__sopt_<name>`, a
  uniform in the parse; `#if` keeps the value). `InputDecl::compileTime` inputs: nodes of
  only constants/compile-time inputs cost 0 (`dagCost(e, m, inputs)`, enumerator
  `Entry::ctime`, `compiledCost`). Search specializes (`Options::specialize`,
  `search/generalize.cpp`): compile-time inputs set to `InputDecl::value` (the macro's
  value), normal search, then each candidate's constants are replaced by <= 4-op
  expressions of the inputs (tolerance 2e-5 rel, 12 matches per constant, <= 1024
  combos) and V1-verified over the full range (examples/depth_far.sopt). A definition
  used as a literal (uniform initializer, DisplayDepth.fx) stays a number (owner: fine,
  DisplayDepth is a setup/debug effect). ReShade.fxh: the reversed-depth chain (lines
  108-111) is a window (guard RESHADE_DEPTH_INPUT_IS_REVERSED); owner: FAR_PLANE is almost
  always 1000, realistic range [100, 10000]; RESHADE_DEPTH_MULTIPLIER stays 1.

- Test corpus (owner): not the legacy branch (deprecated). Use packages from
  https://github.com/crosire/reshade-shaders/blob/list/EffectPackages.ini (install paths
  there). 2026-09-24: slim, SweetFX, AstrayFX, Daodan, OtisFX, Fubax, brussell,
  FXShaders, qUINT, PD80, iMMERSE: 43 regions with gains; all variant files compile
  (1535 HLSL/SPIR-V builds incl. SOPT_AUTO). iMMERSE parses since 2026-09-25 (backslash
  includes): 188 regions, 4 with gains (MXAO, SOLARIS), many search-limit hits; it found
  the chain-from-declaration bug (variant lost the declaration). OtisFX parses fully
  since includes ignore letter case off Windows (owner: ReShade assumes Windows). Test packages: unique file name per package, steps inside
  TESTING.txt AND in the chat message. Owner (2026-09-25): add iMMERSE, METEOR
  and CorgiFX to future test runs, iMMERSE especially (heavy, complex code: stress test). CorgiFX: 9 effects, 148 regions, 4 variants all on assumed ranges.
  Rerun 2026-09-25 (all 12 packages): 45 regions with variants, all variant files
  re-parse, no written variant has problem inputs. Flair.fx:599-602 and BeforeAfter.fx:93-95
  dropped out versus the day before with identical code (commit 53f0285 rebuilt gives the
  same): time-limited search (BeforeAfter found again with --time 10) and measurement.
- Render check (owner's suggestion): RTI Shaderlab (`rti/shaderlab/fxrender.py`, runtime
  built with build_runtime.sh; Wine + mingw + system python3.12 for PIL). Render the
  original and the variant with SOPT_ALL = 0..3 on a test image, compare pixels. Each
  effect file name must exist once on the search path (ReShade selects by name): render
  variants from a copy of the package with the changed files laid over it. Shaderlab's
  vkd3d d3dcompiler rejects [fastopt] (ReShade's codegen emits it for loops at SM >= 4):
  patched line 1874 of its effect_codegen_hlsl.cpp to emit [loop]. This found a real bug
  (constant arrays indexed at run time got the first element's range: Fubax Waveform).
- Owner's test method (Compare.fx, SweetFX): package with <Effect>-orig.fx / -sopt.fx
  side by side (techniques and the file's own non-semantic textures suffixed _orig /
  _sopt: ReShade shares textures by name; changed headers as <H>-orig/-sopt.fxh; -sopt
  defaults SOPT_ALL 1) and one preset per effect: Capture -> orig -> Restore -> sopt ->
  Compare (compare_mode 7, difference_scale 20). Techniques from code only (strip
  comments and strings). Check renders in a full install tree (packages in their
  installer folders), else headers get included twice via different paths.
  2026-09-26 owner's DX11 test: Limbo_Mod and Temporal_AA differed, everything else matched.
  Cause: SweetFX Compare.fx Capture/Restore are float3, so back buffer alpha is not
  restored and both effects read it (identical code differs too; RGBA Capture/Restore: 0 px).
  Bundle format since then (owner): everything flat in reshade-shaders/Shaders/sopt/
  (effects -orig/-sopt, every included header, includes rewritten to bare names since
  #pragma once goes by path; clashing names get a package prefix), textures in
  Textures/sopt/, sopt_Compare.fx (float4 copy, sopt_ prefixes), sopt_TintA/B between
  BeforeAfter's Before and After, one preset per effect and SOPT_ALL step
  (PreprocessorDefinitions=SOPT_ALL=k, sopt-NN-<Effect>-<k>of<n>.ini). Shaderlab renders the
  presets as chains (scratch fxrender copy accepting Name@File.fx techniques; depth from a
  synthetic slDp chunk, or Depth Anything V2 depth: scratch depth/estimate_depth.py runs the
  ONNX export (github fabio-sim/Depth-Anything-ONNX; huggingface.co is blocked) with
  ShaderLab's pre/post-processing and embeds the slDp chunk).
  Found 2026-09-26: the shipped ReShade.fxh reversed-depth variant makes DisplayDepth's
  normals noisier on the GPU path (Shaderlab: mean |laplacian| 4.71 vs 2.96; depth view
  identical). Cause: GPU rcp is approximate and the variant ends in a cancellation
  (~0.00105 - 0.00100), so its relative error at small linear depths is ~5e-6 vs 5e-7
  (CPU with exact division shows the opposite, hence "as accurate"). The rel budget's
  max(1, |t|) floor hides it. Excluded from test packages; design fix (model GPU rcp error,
  relative budgets for small values) to be decided by the owner.
  A cancellation-free form, (1.0 - d) * rcp(mad(d, F - 1.0, 1.0)), is 160x more accurate
  than the original (max rel 2.9e-7 vs 4.6e-5 with a 1-ulp rcp) at amd 8 (original 7),
  nv 12 (12): an accuracy fix, not a speedup; the search only reports cheaper ones.
  Shaderlab: isnan now emitted as (x != x) (RTI shaderlab/patches/reshade-isnan.patch);
  PerfectPerspective renders (9 presets identical). Bundle 26c: textures named through
  macros are bundled too (blueNoise64.png, NeoBloom_LensDirt.png were missing in 26b).
  RTI fixes pushed to CeeJayDK/ReShade-Testing-Initiative branch
  claude/shaderlab-loop-attribute ([fastopt] patch, stale Xvfb lock, exec bits).

- V2 hang (2026-11-01): k + k * k * 1e-05 (k float, about 12.6M points, rel 1e-6) had not finished after 240 s: every
  less accurate V1 survivor past maxLoose still ran V2 (~5 s each, 6 profiles) and was then dropped, so neither
  accepted (v2Candidates) nor numStrict (maxAlternatives) grew. Now such a group is skipped before V2 (driver.cpp,
  RunResult::v2Checks, test v2_skips_dropped_loose). The t3 run now takes 112 s (verification 137 s, all threads): V2 is not under
  --time and costs ~5 s per candidate on such a domain, up to v2Candidates (20). Bench: examples same costs; planted_2 best 12 -> 10, not from this
  change (iter 1 both, its enumeration runs before V2 and hit the time limit: bank 5.5M vs 13.7M, a slower first run).

## Next (per docs/design.md)
0. M3 done (2026-09-26): owner's manual test of the variants in ReShade passed on DX11
   and Vulkan (package sopt-compare-2026-09-26c, all presets black; the per-step presets
   made it much easier).
1. Dropped (owner, 2026-10-06): no readability rewrites back to pure helpers (lerp etc.).
   After the 0.7.0 release (owner, 2026-10-09): code review / cleanup with the ponytail plugin (not loaded in the
   session it was asked in: plugins load at session start).
2. M4: backend normalization done; harness written (sopt-timer + sopt-host + one-click
   run-bench.bat), waiting for the owner's first runs on Windows (AMD/NVIDIA, DX11/Vulkan;
   owner, 2026-10-01: remind them to test it, resend the artifact link and a test package). Then: new test package
   (bundle presets double as bench presets), merge sopt-timer.csv results into the report.
3. M5 rest: probe effect, facts database, `__DEVICE__` paths.
4. M7 search scaling (owner's go 2026-09-27). Default since 2026-09-27 (owner: "not too much
   extra time; we want the search that finds the best variants"), off with --no-...:
   `--shared-leaves` (SearchConfig::sharedLeaves: the target's own subexpressions, up to 16,
   are free level-0 leaves; `upgradeShared` swaps in a cheaper program of the same value;
   hits not below the target's DAG cost dropped) and `--subtrees` (Options::subtrees,
   search/subtrees.cpp: when the search hits a limit, subexpressions of cost <= 64, max 24,
   1 s each, cached per run, searched with rel 1e-6 + accuracy rule; each cheaper form put
   back and the best disjoint ones combined become candidates, verified as usual).
   Bench (examples + 12 planted, time 30), shared leaves vs none: normalize_x found (28,
   never before), rsqrt_affine 24 -> 21, planted_7 found, needs-sharing 0 (was 1), first
   hits faster; lost: length_squared (at the bank's edge anyway) and planted_1 13 -> 16
   (the extra leaves fill the bank sooner). Subtrees alone: normalize_x 44, rest the same.
   Tonemap.fxh:109 (cost 121): both 121 -> 71 (pow(abs(u), 2.0) -> u * u, mads).
   Corpus (12 packages, --isa --sass --backends --time 3), both flags vs none: 72 regions
   with variants instead of 41 (none lost; all 350 variant files parse; 49 min vs 34).
   New e.g. PD80 Sharpening x4 (saturate chains, bit-exact, amd 10 -> 7), FXShaders
   Convolution gaussian (nv 27 -> 19), Tonemap 109/173, CinematicDOF 587-588, Flair
   599-602 (back), GloomAO/RadiantGI 2 * abs(x), SnowScape, Technicolor, EyeAdaption.
   The run found two old bugs: affine hits on vector values built scalar constants
   (now typed), and a UTF-8 BOM ended up after the generated header (DisplayDepth.fx).
   Cut points (2026-09-27, default by the owner's decision, `--no-cuts`; search/cuts.cpp):
   nodes v that the rest reads the inputs below v only through (dominators); top(cut,
   other inputs) is searched over v's sampled range (box domain exact), sub as in the
   subtree search (`searchPart`, shared cache), combinations verified as candidates.
   Survey: 369 of 2365 corpus regions have such cuts (>= 2 ops each side), 202 of them
   hit the limit. Bench (time 30): identical except rsqrt_affine 21 -> 20. Corpus (same
   run settings, current defaults vs + --cuts): 72 -> 73 regions (ArtisticVignette
   153-154 2 * max(abs(uv - 0.5).x, ...), bit-exact, amd 5 -> 3), better variants in PD80
   Sharpening 246 (amd 13 -> 11), ColorIsolation / CBS (static 17 -> 14, assumed ranges),
   AspectRatioSuite, Flashlight, Limbo_Mod, ColorfulPoster (static -1); none worse;
   45 -> 47 min.
   Quantized OE (2026-09-27, flag `--quant-oe N`, off: not better): fingerprints compared
   after rounding away the low N mantissa bits (SearchConfig::quantBits); a merged value
   that is not bitwise equal is still goal-checked but not an operand. N = 8: ~10% of new
   values merge, no deeper level (levels grow 3-5x), generation ~15% slower. Bench:
   identical except planted_2 12 -> 10. Corpus (vs a baseline rerun on the same, by then
   slower machine): 73 regions either way, 8 variants worse (TripleMonitor 412 20 -> 28,
   ColorLab 118 / PD80 Color_Spaces 142 5 -> 8, ...; the stored first program of a merged
   value is often not the useful one), 2 slightly better. Corpus timings vary ~30% between
   runs on this machine: compare only runs made back to back.
   V3 (2026-09-28, default by the owner's decision, `--no-v3`; verify/bound.cpp): formal
   bound on |candidate - original| by interval subdivision. Exact difference: naive,
   first-order and second-order centered forms (interval gradients and Hessians, forward
   mode; the Hessian difference is exactly 0 for identities, so the remainder ~ width^3),
   a shared saturate/abs/neg root peeled (1-Lipschitz). Rounding: mean value theorem over
   the widened arguments, op model as the profiles (u per exact op, 2 ulp inexact, div
   4 ulp, FTZ 2^-126). A box passes within the budget of the float32 original or
   (accuracy rule) of the exact value; Rel uses |t| only (no error-scale floor, so
   stricter). Adds a proof, rejects nothing. Driver (`sopt`): cheapest 3 accepted, 2 s /
   200k boxes each; sopt-fx: only written variants, after measurement; not inside subtree /
   cut searches. Examples: rsqrt_affine, rational, sqrt_product proven; normalize_x 99.6%;
   factor not (x * (a + b) -> mad(a, x, b * x) really is outside rel 1e-6 near a + b = 0;
   sampling missed it); depth_far not (rel 1e-6, structurally different, compile-time F).
   Corpus: 126 variants checked in 63 s: 11 proven, 30 more on > 99.99% of the domain,
   42 partly, 43 not at all (2 more exhaustive by V2); same regions and variants.
   M7 done.

## Under discussion (not decided — ask before implementing)
- Speed / RAM round 2 (owner, 2026-09-28: profile, then safe changes; disk-backed bank as a
  non-default option for single regions): done hash / prefilter / fit speedups (-8..-14%
  instructions, identical results) and 20-byte entries + freeing the bank before part
  searches (peak 619 -> 383 MB at a full 2M bank); details in docs/performance-ideas.md.
  Then (owner): 16-byte packed entries (op/type codebook byte, flag bits incl. isHit,
  28-bit indices); bank sized by memory (SearchConfig::memBudget; default = RAM available
  at start minus max(1 GB, 5%) and 256 MB per concurrent search, shared by sopt-fx's
  parallel regions; --max-mem MB, --max-bank N an extra cap); bank / offsets /
  fingerprints in fixed chunks (no big reserve, which Windows would commit, no copying);
  hash table grows. 24 test points instead of 32 (same RAM: 2.48M entries): bench
  identical, corpus 74 -> 71 regions (Vignette XOR x3 lost, ~11 worse, 6 better): stays
  32. Fingerprint compression study (3 banks of 1M): delta vs an operand 72-84%, value
  codebook 75-100%, per-position codebook (owner's idea) 79-98% (only corner test points
  compress), lz4 per entry 83-93%, zstd per 64 KB block 39-58%: not worth it in RAM
  (owner agreed: skip fingerprint recompute too), zstd for the disk option.
  Disk-backed bank (`--disk DIR`, option, not default; search/diskstore.cpp): fingerprints
  beyond an eighth of the budget go to zstd tiles in a temp file; dedup by two 64-bit
  hashes; lists split into a RAM segment + per-tile segments at each level's end; tiled
  unary/binary/ternary loops with <= 4 resident tiles (LRU). normalize_x, 150 MB, 30 s:
  2.1M entries vs 936k, one more level, 53% compression, same best.
  Bench (time 30), RAM-budget default vs the old 2M-entry bank: identical results; only
  normalize_x's first hit later (5.7 s vs 4.4 s: storing more costs time per candidate).
  30-second searches are rarely memory bound; the bigger bank pays off in longer runs.
  Deep runs (owner, 2026-09-28): run nothing else heavy at the same time; every sopt
  process sizes its bank from the RAM free when it starts (two 20-minute --disk runs were
  OOM-killed next to test runs). Several processes at once: give each --max-mem.
- Search/verification speed (owner: explore all; order A1-A3, A4, B6/B7): profile,
  proposals and status in docs/performance-ideas.md. Done: inner-fit monotonicity
  prefilter (`innerPrefilter`), compare() stops at a rejected candidate's first failure (and, owner's go 2026-10-06,
  the other threads stop too: a shared lowest-failing-index, so the merged result is unchanged; bench identical, no
  measurable gain: stage 2 already rejects nearly everything (depth_reversed: 798 at stage 2, 0 in V1) and verify time
  is V2 / V1 over accepted candidates, which must see every point),
  sopt-fx maxAlternatives 20 and one search per distinct region. 2026-10-06 (owner's go, identical results):
  prepare() unpacks operands once, dedup reads only the type byte, and an affine pre-check (SearchConfig::
  affinePrecheck, `--no-affine-precheck`: three test points' accepted intervals, pairwise slope test; ~99.5% of failing
  affine fits fail at test point 0, so point order does not help) skips fits that cannot pass: -4..-10% instructions,
  details in docs/performance-ideas.md. Overflow (default,
  owner; `--no-overflow`): when the bank is full, keep combining stored entries and only
  check new values as hits; bench +2 found (length_squared, planted_1), none lost; every
  search runs to --time, which now covers all CEGIS iterations together (tests that
  check bank-limited behavior set overflow = false). A4 done: enumerator batches
  (`flush`: parallel prepare + lookup, serial ordered dedup/store, parallel
  goalCheck/fits, serial ordered commitHits); same results as one thread;
  `SearchConfig::threads`. Next: B6 top-down split or B7 shared leaves.
  Owner: less accurate variants stay in SOPT_ALL; --loose 100 is fine for now.
- Next (owner, 2026-09-28: "your order is fine, as long as we try them all at some point"):
  1. top-down split B6 (done, default), 2. snippet library (--library, default) /
  lerp-step rewrites before the search, 3. long --disk runs on hard regions (running),
  4. M5 rest (probe effect, facts database, __DEVICE__ paths).
- Best-so-far bound (owner, 2026-09-28: compare against the best candidate so far, not the
  original; keep only hits as fast or faster, or as fast and more accurate; the original
  only for presentation; design.md 4.3). Default, `--no-best-bound`: objLimit_ =
  min(target, best + slack + 1), `--slack` 1, 0 when the bank is full, -1 (drop ties with
  the best) when full past half the time; the best is lowered only by hits plausible on
  512 extra points, at max(obj, DAG cost); a full hit list is pruned (cheapest half kept)
  instead of ending the search. sopt-fx drops written variants that another variant of the
  region matches or beats on every measure (Pareto). Top-down split (default since
  2026-09-29 by the owner's decision, `--no-top-down`):
  sorted index of stored values at one test point; add/sub/mul/div inverted against the
  target, second-point filter, then the goal check; only strictly cheaper than the best.
  Bench (time 30): bound = none except planted_2 12 -> 10; + top-down: length_squared found
  (16), normalize_x first hit 0.002 s, step_lerp faster. Corpus (12 packages, --isa --sass
  --backends --time 3, back to back): none 71 regions / 85 variants (68 min), bound 74 / 89
  (69 min; + Smart_Sharp 479, Vignette 73-75 / 82-84), + top-down 79 / 94 (76 min; + Vignette
  101, EyeAdaption 155, PD80 Film_Grain 230 / 234 / 240, Flashlight nv -1 x2); Pareto drops
  121-136 variants per run; all variant files parse. Single-region reruns: DepthAlpha
  146-150 (44 in the unbounded corpus run, 47 in both others) gives 47 alone in all three
  modes, and Vignette 73-75 (19 bound, 20 top-down) gives 20 in both: timing noise of
  parallel runs, nothing lost.
- Rewrite library (owner, 2026-09-27 / 09-29: verified rewrites that the program, people and
  AI use; the program adds what it finds): `library/rewrites.txt`, one rule per line,
  `pattern -> replacement   where x const, t in [0, 1], x >= 0, v : float3   # comment`
  (names = pattern variables, the same name = the same subexpression, commutative operands
  either order; search/library.cpp). `sopt --check-library [--library-file F]` and the tests
  check every rule (rel 1e-6 or at least as close to exact, all 6 profiles, variables in
  [-100, 100] narrowed by the conditions); the check rejected 3 of the first 36 (lerp forms
  that cancel). Built in via cmake/embed_library.cmake; at run time $SOPT_LIBRARY or
  library/rewrites.txt next to the executable (or up to two directories up) wins.
  `--library` (default since 2026-09-29 by the owner's decision, `--no-library`; `Options::library`): up to 4 rule applications, 256 forms (constants
  folded, identities removed); forms cheaper than the target are candidates, the cheapest
  that passes stage 2 sets SearchConfig::seedBound (start of the best-so-far bound), its
  subexpressions are extra shared leaves (SearchConfig::seeds) and subtrees / cuts also
  run on it. sopt-fx writes every faster variant (written or assumed-range, not
  accuracy-only) to sopt-found.txt in the library format (inputs that are not plain
  names become in1.. with a legend; ranges as `where`); it parses and checks as a library.
  Owner: start by collecting all found variants there, then study, generalize and add.
  A seed also makes subtrees / cuts run when the search ends without a limit (the seed's
  bound can end it early; MartysMods_FILMGRAIN 451 13 -> 5 needs the subtree search).
  Bench (time 30): examples identical except length_squared 16 -> 12 (2.7 s instead of 75 s)
  and step_lerp (0.4 s instead of 34 s); planted identical. Corpus (back to back, before the
  seed / part-search fix): 78 -> 91 regions with variants, 93 -> 106 variants, 70 -> 80 min;
  new e.g. MultiTonePoster x3, EyeAdaption 148 / 167, Monochrome 115-118, PiecewiseFilmic x2,
  PD80 Color_Gamut 182 / Color_Balance 176 / Color_Spaces 56, qUINT_lightroom 717; better:
  Tonemap.fxh 109 / 173 nv 129 -> 81, PD80 Sharpening 244-246 57 -> 54; lost only FILMGRAIN
  451 (fixed since).
- Back buffer formats (owner, 2026-09-30: the buffer format gives the range; RGBA8 / RGB10A2
  sample [0, 1], scRGB FP16 goes to 80+ and below 0): sopt-fx (default, `--no-format-checks`)
  checks variants of regions that read or write the back buffer again: 10-bit (back buffer
  inputs on grid 1023; a back buffer output, budget reason "back buffer", counted in 10-bit
  codes) and scRGB (inputs from a second extraction with RegionOptions::hdrBackBuffer, back
  buffer [kScRgbLo, kScRgbHi] = [-0.5, 125]; a back buffer output within rel 2^-11). Failing
  variants get Variant::formatGuard (`BUFFER_COLOR_BIT_DEPTH == 8` / `BUFFER_COLOR_SPACE <= 1`)
  in the variant's #if; inlined statements come back under the negation of all variant
  conditions. Corpus: 44 variants checked, none 8-bit only, 5 SDR only, all rightly (they drop
  a clamp that only [0, 1] makes redundant): EyeAdaption 167 pow(saturate(c), 1/2.2), Tonemap.fxh
  173 abs(...), PD80 Color_Gamut 182 max(..., 0), PD80 Film_Grain 427 x2 saturate.
- Two-phase search (owner's idea, 2026-09-29; SearchConfig::twoPhase, default since 2026-10-01 by
  the owner's decision, `--no-two-phase`): phase 1 slack -1 (only strictly cheaper hits); once there is a hit, from the end of
  the levels or 75% of the time on, phase 2 goes over the levels again with the slack, trying
  only candidates phase 1 pruned (`p1Level_` / `p1Limit_`), plus `refitPass` (fitted hits of
  stored entries that phase 1's bound rejected); top-down and the bank-full pressure are off in
  phase 2. Bench (time 30): identical bests, searches end sooner. Corpus (library default,
  run package by package, each package with and without back to back): 94 -> 95 regions (+
  Fubax Waveform 224-226), 88 -> 84 min (enumeration -10%, subtrees -12%); worse: PD80
  Film_Grain 230 / 234 / 240 (20 -> 23) and FILMGRAIN 287 (amd 2 -> 3). Film_Grain 230 alone:
  default 20 in 2 of 2 runs, --two-phase 20 in 1 of 2 (timing dependent). Rerun after the
  top-down time check and boundBy fixes (12 packages, same build, back to back per package):
  93 / 93 regions, 105 / 108 variants, 116 / 114 min; only Vignette 73 / 82 differ (static
  14 -> 15), and Vignette 73 alone gives 14 in both modes in 3 of 3 runs (timing noise).
  Container note (2026-09-30): the cloud container restarts when the session is idle and a
  background task hits its time limit; long corpus runs go in chunks of ~20-30 min
  (scratchpad tp2/pair.sh), one background task each.
- Full corpus run (owner, 2026-10-01, not urgent): later, every package the installer can
  install (EffectPackages.ini, 45 entries; we use 12), to collect as many new variants as
  possible in sopt-found.txt for improving the library. Run in chunks (container note above).
  Done 2026-10-08 (0.6.4, --isa --sass --backends --time 3, GShade-Shaders skipped by the owner; scratchpad corpus/):
  43 packages, 441 effects parsed, 4 failed (BX_XIV_ChromakeyPlus #error needs FFXIV's REST add-on; BFBFX AO / GI /
  ZenWork headers missing in the tree layout), 8010 regions, 477 with variants, 2311 distinct found rewrites, 10.3 h;
  most variants in RSRetroArch (127 of 930 regions), Depth3D 38, Barbatos 27, FXShaders 27, METEOR 25.
  library/found/corpus-2026-10-08.txt (every package's sopt-found.txt, not loaded by sopt). It showed a library parser
  bug: a range condition outside the default [-100, 100] gave "empty range" (now a condition's bound replaces the
  default on its side).
  Rotation (owner, 2026-10-01): smaller tests should use other installer packages each time
  (both arms of an A/B comparison on the same set), so new packages get checked as a bonus and
  may turn up bugs. Fixed core in every test (owner): ReShade.fxh (used by nearly every effect:
  depth handling, the standard vertex shader) and DisplayDepth.fx (the tool for checking the
  depth buffer setup), both the owner's, from reshade-shaders; and SweetFX (popular, the
  owner's). The rest of reshade-shaders matters little.
- DXC review (owner, 2026-10-01; sparse clone of microsoft/DirectXShaderCompiler, lib/HLSL/
  HLOperationLower.cpp, DxilExpandTrigIntrinsics.cpp): intrinsic lowerings give the semantics and
  cost of ops sopt lacks. Corpus skips (12 packages, `--list --skips`): smoothstep 223, exp2 145,
  mul (matrix) 101, all 94, radians 76, ddx 51, tan 37, log2 34, cross 33, round 20, fwidth 13,
  isnan 12, atan2 10, log10 8, ceil 6, atan 6, asin 6. DXC: exp(x) = exp2(x * log2 e), log =
  log2 * ln 2, log10 = log2 * ln2/ln10, smoothstep = s * s * (3 - 2s) with s = saturate((x - a) /
  (b - a)), pow = exp2(y * log2 x) except pow(x, 2) = x * x (fxc compat mode: integer exponents as
  multiply chains), atan/asin/acos/tan as polynomial expansions. Done (owner's go "1, 2, 3"):
  ops exp2 / log2 (inexact, gpu+/- step them; rdna3 16, nvidia 32: exp = 20 = mul + exp2),
  round (to nearest even; GLSLstd450Round leaves ties to the driver) / ceil (exact), all non-base
  (enumerated only when in the target); smoothstep a pure helper evaluated as DXC lowers it
  (s * (s * (3 - 2s)), the division as the profile divides); radians / degrees / log10 / tan /
  cross written out at parse time (`buildSugarCall`, expr.cpp; parser and sopt-fx). Library:
  exp / log / pow -> exp2 / log2 with a constant folded into the multiply, exp2 / log sums, the
  smoothstep expansion. Corpus (SweetFX + 10 packages, --list): 2328 -> 2487 regions. Open: the
  exp rules need range conditions (rel 1e-6 vs the accurate CPU exp: the error grows with the
  exponent), so exp(x * 2.0) on [-4, 4] is not rewritten; the search cannot find exp2(x * c)
  itself (no inner scale fit).
- Mesa review (owner sent nir_opt_algebraic.py, nir_opcodes.py, nir_search_helpers.h,
  aco_optimizer.cpp, 2026-10-01; gitlab.freedesktop.org is blocked here): the rule file run with
  stub modules (scratchpad mesa/dump.py, translate.py) gives 3461 rules, 188 float rules in
  sopt's ops, 169 pass `--check-library`, 117 cheaper in rdna3; 57 curated (not trivial, not
  already in the library) in scratchpad mesa/curated.txt, all pass: waiting for the owner.
  Failing ones are the add reassociations and lerp <-> a + t(b - a) (the mix profile).
  ACO (RADV's AMD compiler) context effects the rdna3 model lacks: output modifier omod
  (x * 2, * 4, * 0.5, also negated, folded into the producing VALU op, needs FTZ and no
  signed-zero preservation; rcp(x) * 0.5 too), v_max3 / v_min3 (max(max(a, b), c) one
  instruction), GFX11 v_minmax / v_maxmin (min(max(a, b), c)), v_med3 (clamp to constants),
  (cond ? 1 : 0) * a -> one cndmask, clamp and neg / abs modifiers free. Owner (2026-10-01): add
  the 57 curated rules (done) and context costs in rdna3 as the default (done:
  CostModel::amdFolds, `amdFoldedNodes` in expr.cpp, Enumerator::amdFolds for the objective,
  compiledCost; `--no-amd-folds`): a mul by +-2 / +-4 / +-0.5 over a single-use, same-width
  instruction result (not contracted into an fma) and a min / max over a single-use min / max
  (not itself folded) cost 1 per component. Assumes FTZ fp32 (ACO needs it for omod). Bench (time
  30, folds vs --no-amd-folds): examples identical; planted_1 16 -> 13, planted_10's target 17 -> 14
  (same best 4); rsqrt first hit 1.4 -> 3.1 s; generation speed unchanged (rational, 1 s runs).
  ReShade internal shader patch (tools/reshade, owner's go 2026-10-01): CI workflow `reshade`
  builds ReShade 6.8.0 64-bit unchanged and patched (copy_ps Load, GL bilinear mipmaps), checks
  the patched DLL, artifact reshade-6.8.0-sopt with TESTING.md and sopt_MipTest.fx. Owner's test 1
  (sopt-host --api dx11 --msaa 4, 1920x1080, GTX 1660): screenshots SHA256-identical with Vibrance +
  Curves and with Vibrance alone; no visible performance difference (expected: a bandwidth-bound
  full-screen copy, the saving is issue slots / helper lanes, microseconds; not a technique, so
  sopt-timer does not see it; PIX / Nsight would). OpenGL mipmaps, sopt DLL (owner, GTX 1660,
  sopt_MipTest vs the 2x2 average of the level above, levels 1-5): red disappears at tolerance
  0.501 (RGBA8), 0.125 (RGB10A2), 0.063 (RGBA16F), 0.001 (R32F) 8-bit steps = half a step of each
  format (correct rounding; R32F differs only in the last bits). Unchanged DLL: the same except
  RGBA16F 0.109-0.117 (level 3 / level 1), just under one fp16 ulp near 1 (0.125): the old shader
  averages in fp32 and imageStore converts to fp16 by truncation on this driver, while the
  bilinear fetch already returns a correctly rounded fp16 value. So the patch is equal or more
  accurate. Both parts tested; reported to crosire by the owner (2026-10-03). Copy test also identical on the Intel Iris 540
  (owner, 2026-10-01). Write-up for crosire: tools/reshade/UPSTREAM.md. Owner: removed the info log line
  and the copy sampler (pipeline layout with only the SRV; sampler state, push and destroy gone);
  re-tested by the owner (D3D11 --msaa 4, GTX 1660): SHA256-identical again.
  2026-10-08 (owner: integer formats, a D3D12 suggestion patch, the * 0.25 pattern): sopt_MipTest.fx got an RGBA8 256x32
  texture (levels 6-8 have a 1 texel high parent), new sopt_MipTestInt.fx (R32U / RGBA32I classification). Wine / Mesa GL:
  unchanged DLL wrong on 256x32 levels 6-8 (reads past the edge = zeros), patched none (clamp; mirror would be the same);
  integer formats zeros with both (the old shader's float sampler2D / image2D are undefined for them), so the bilinear
  shader could replace the old file; llvmpipe's RGBA8 filter is within 1 step (GTX 1660: 1/2). tools/reshade/
  d3d12-mipmaps.patch (on top of internal-shaders.patch, a suggestion: crosire writes his own code): SRV + static
  sampler, per-pass descriptor blocks, per-level transitions, integer formats keep the old pipeline; compiles with
  mingw, untested on hardware; owner's go: reduce_clamped (levels 2-6 of a pass: neighbours past a 1-texel parent's edge
  replaced by the texel inside); tools/reshade/d3d12_mipmap_model.py (CPU model of both shaders vs a box filter): original
  wrong on non-square textures (256x32 levels 6-8 ...), patched none. CI reshade.yml builds ReShade64-6.8.0-sopt-d3d12.dll
  too. Owner's mad-chain point (LumaSharpen): weighting each sample as it arrives shortens the tail after the last load
  (RGA: 4 fmas vs 4 adds + 4 muls after vmcnt(0)), same count. (v0+v1+v2+v3)*0.25: fxc keeps source order (the
  * 0.5 form 5 DXBC ops vs 4); RGA (AMD Vulkan) rewrites every add form to 3 adds + mul (folds the halves back, no
  omod); ptxas * 0.5 form 5 vs 4: the current form is fine. sopt-fx on the internal HLSL shaders: imgui_hdr needs float1
  (parser gap: `#define float1 float` works), mipmap_cs_5_0 has a resource array (unsupported); nothing compiled-cheaper.
  Owner's idea (go 2026-10-01): sopt-opbench (tools/windows/opbench, measure-gpu.bat, in the
  sopt-windows-tools artifact): D3D11 compute tests, HLSL generated and compiled at run time with
  D3DCompile -O3 (the ReShade D3D path), steps x = mad(f(x, c), c.x, c.y) in long chains with
  per-step cbuffer constants (nothing folds; checked in the DXBC: fxc writes x * 2 as add x, x),
  cost = (time - base test's time) / mad time * 4; configs tput (8 chains, 1M threads), dep,
  lat; single ops plus omod / max3 / minmax / satmad / contract. Results in docs/opbench/.
  Intel Iris 540 (Gen9, NUC, 2026-10-01), tput, extra cost over the base (mad = 4): add / sub /
  mad / floor / ceil / round / frac / step ~4 (one op), min / max 4.5, neg / abs / saturate ~0
  (modifiers, satmad 0.0), clamp 8.3 (no med3), max3 / minmax +3 (no 3-operand form), select /
  lerp 7.4 (two ops), sign 14, rcp / sqrt / rsqrt / exp2 / log2 / cos ~11.9 (3x an fma), sin 13.4,
  exp 14.3, log 12, pow 29.7; omod2 (x + x after rcp) +2.3, x * 0.5 / x * 3 after rcp +0.8 (the
  mul pairs with the math op); a mul by a uniform before a mad was free in tput (the driver
  reassociates x * c1 * c2 with loop-invariant constants) but one op in dep / lat. Latency (lat):
  simple ops like mad, math ops ~2.9x. The fma rate was 0.31 TFLOPS (~40% of the nominal peak).
  Owner's go: cost model `intel-gen9` (`--cost-model intel-gen9`, ops.cpp kIntelGen9, search order;
  owner: Iris 540 / Gen9 differs a lot from Arc, so it is named for Gen9 only). Not used by sopt-fx's
  measured columns or SOPT_AUTO (no Intel ISA tool). GTX 1660 (Turing, owner, 2026-10-01; docs/opbench/nvidia-gtx-1660.csv), tput, extra over the base:
  add / sub / mad 4, neg / abs / saturate ~0, rcp / rsqrt / sqrt / exp2 / log2 / sin / cos / div / exp /
  log 12 (quarter rate; exp / log / div's mul hides under it), floor / ceil / round / frac 12 too
  (quarter rate on Turing), pow 28, lerp 8, sign 8.4; min / max / step ~0.6 and clamp / select / a second
  max ~4: FP32 min / max / compare / select run on the ALU pipe beside the FMAs (one is free next to a
  mad, two cost one op). Owner (2026-10-01): one profile per family / generation where results group,
  not one per vendor. Cost model `nvidia-turing` (ops.cpp kNvidiaTuring, search order): measured values,
  min / max / step / compares / select 2 each (additive approximation of the dual pipe). Community runs (owner's call
  for tests, 2026-10-02; docs/opbench/): RTX 2060 Super = GTX 1660 (nvidia-turing holds for RTX 20 too);
  RTX 5080 (DXGI reported a 4090 ID, spoofed: its fma rate 57 TFLOPS is a 5080's) and RTX 5090
  practically identical (Blackwell: MUFU and floor / ceil / round / frac ~23, add 3.4, min / max / step
  3.3, clamp / select ~8, lerp ~8, sign 18, pow 50); RTX 3050 (Ampere) close except min / max 4.5,
  clamp / select ~10, sign 28; Intel UHD 630 (Gen9.5, owner's iGPU) = Iris 540 within ~0.5 (intel-gen9 holds
  for Gen9.5); RTX 2070 = Turing; RTX 4070 (Ada) is unreliable: its mad base ran slow (neg / abs
  came out -1.8, mul -1.4) and exp2 / log2 / sin / exp doubled while cos did not, i.e. the GPU clock changed
  during the run; rescaled to neg it matches the RTX 3050 (min 4.5, clamp 9.9, floor / rcp 23.6, sign 31).
  Rerun with locked clocks (2 runs, nvidia-rtx-4070-locked*.csv): tput = RTX 3050 within ~0.6 on every
  test (add 3.4, min 4.5, clamp 10, select 11, lerp 7.9, MUFU / floor 23.6, sign 27.7, pow 52), so Ada
  groups with Ampere (nvidia-ampere covers RTX 30 / 40); run to run tput within 0.2 except single spikes
  (sqrt 2.2, omod3 2.2, max3 1.1, min 0.55); dep / lat noisier (up to 3.8). Groups follow the
  architecture names. GT 1030 (Pascal, GP108, ~1.2 TFLOPS from the mad rate): MUFU / floor / ceil / round /
  frac ~10, add / sub 3.5, min / max / step 6.8 (no free ALU-pipe min / max as on Turing), abs and -abs
  3.5 (not free here, neg is), saturate 0.2, clamp 14, select 12, lerp 7.6, sign 10.5, pow 24, max3 /
  minmax +7.1: its own group, no model yet. GTX 1060 6GB (nvidia-gtx-1060-6gb.csv, GP106, v1, clean: neg 0.00) =
  the GT 1030 within ~0.3 (add 3.5, min / max 6.7, abs 3.5, saturate 0.2, clamp 13.7, select 12, lerp 7.4, MUFU /
  floor 10, sign 10.3, pow 24, max3 +7.05): Pascal group confirmed (2 cards). Second RTX 4070 (nvidia-rtx-4070-b.csv,
  0x2786, v1, clean without locked clocks: neg 0.00) = the locked 4070 runs / Ampere (add 3.4, min 4.5, clamp 9.9,
  select 11, MUFU / floor 23.7, sign 27.6, pow 52). Owner's go (2026-10-03): cost model `nvidia-pascal`
  (ops.cpp kNvidiaPascal, search order): MUFU / floor / ceil / round / frac / exp / log / div 10, add / mul / mad 4,
  abs 4 (not free on Pascal; compiledCost still treats abs as a free source modifier for every model), neg /
  saturate 1, min / max / step / compares 7, clamp 14, select 5 (compare + select 12), lerp 8, sign 10, pow 24.
  Targeted searches (ff/, 15 s): sign 10 -> 9 (mad_sat form), round 10 -> 8 (add form), signed pow 42 -> 41;
  floor, clamp, lerp nothing cheaper.
- Other shader languages (owner, 2026-10-03: "at some point sopt should also work with HLSL and GLSL; I doubt we
  have to change that much"; "start with HLSL", "pixel shaders first ... and the planned for later": compute /
  SM6 later, GLSL later). HLSL SM5 pixel shaders done (compute since 2026-10-03, below): sopt-fx reads `.hlsl` / `.hlsli` (or `--hlsl`), entry
  point `--entry NAME` (default main). The vendored parser's `sopt_hlsl` mode rewrites HLSL constructs to FX
  text and re-lexes it in place (`sopt_parse_text`): cbuffer / tbuffer members become uniforms, register /
  packoffset skipped, SamplerState (+ Comparison) declarations dropped, Texture1D/2D/3D/Cube/2DArray[<T>]
  become textures (Format = RGBA32F: unknown) with an implicit sampler `__sopt_smp_<tex>`, methods
  (Sample, SampleLevel, SampleGrad, SampleBias, SampleCmp[LevelZero], Load, Gather[Red..Alpha]) map to texND*
  calls (only for the dataflow: fetches are leaves); fetch leaves keep the HLSL call text (`fetchOpen`). No ReShade macros, no BUFFER_* inputs or second
  parse, no `__VENDOR__` auto picks (vendorPick 0). Textures have no range from a format: fact key
  `<file> texture <name> = [lo, hi]` (`textureFactKey`, applied in samplerRange to every read, also values
  stored from one; HLSL fetch leaves use it; sopt-facts.txt lists such textures). Test tests/fx/sopt_hlsl.hlsl.
  Compute shaders (owner's go 2026-10-03: "HLSL + FX", resource stores as regions, ranges as proposed): extraction
  reaches pixel and compute entry points. Thread IDs (uint params with SV_DispatchThreadID / SV_GroupThreadID /
  SV_GroupID / SV_GroupIndex, read through a cast to float, possibly after a component pick) are float inputs named
  `float2(id.xy)` (Leaf::intSource; unsigned arithmetic would wrap): dispatch / group ID [0, --max-width], group
  thread ID [0, max(numthreads) - 1], group index [0, x*y*z - 1], grid 1 (`computeInputRange`; Function::numThreads,
  max over the passes). Statement::Kind::Write / Region::Kind::Write: the value of tex1D/2D/3Dstore(s, c, value)
  (Codegen records it; lhs "tex2Dstore(s, c," rhs ")"), budget color8 for an RGBA8 / R8 / RG8 storage texture, else
  rel ("stored to a resource"); isTexFetch / fetchOpen exclude *store. Groupshared memory: user range by
  `<file> groupshared <name>` (globalSourceName), listed in sopt-facts.txt. Windows: a storage read is not moved
  past a Write or an atomic (leavesUnchanged). HLSL (parser sopt_hlsl): `[numthreads]` entry = compute;
  RWTexture1D/2D/3D/2DArray, RWBuffer, RWStructuredBuffer of scalar / vector T = storage Name on texture
  __sopt_rwtex<rows>_Name (element scalar or 4-wide, float2 / float3 widened by .xyyy / .xyzz, which Codegen strips
  from the stored value); `Name[i] = v` / `op=` -> texNDstore, `Name[i]` reads -> texNDfetch (fetch leaves in the HLSL
  text: fetchOpen knows Name[ via Effect::hlslFetchNames, thread-local while extracting); Buffer / StructuredBuffer of
  scalar / vector T = 1D texture + sampler (key `<file> buffer <name>`, Effect::hlslBuffers); struct structured buffers,
  Append / Consume, ByteAddressBuffer = static globals (parse only); GetDimensions = assignments (parse only);
  GroupMemoryBarrier* / DeviceMemoryBarrier* / AllMemoryBarrier* -> barrier / groupMemoryBarrier / memoryBarrier,
  Interlocked* -> atomic* (storage overload for Name[i] destinations). Texture2D<float2 / float3> now use a float4
  sampler + swizzle (FX fetch overloads are scalar / 4-wide). Tests fx_compute (tests/fx/sopt_compute.fx),
  fx_hlsl_compute (tests/fx/sopt_compute.hlsl); the HLSL test's original and SOPT_ALL = 1 variant compile with
  Microsoft's fxc cs_5_0 (Wine). Not yet: SM6 / DXC syntax, groupshared stores as regions (store to a global).
  GLSL fragment shaders (owner, 2026-10-08, for a trial on CeeJayDK/pinball-fantasies-encore's shaders/): `.frag` / `.fs` /
  `.glsl` or `--glsl` (LoadOptions::glsl; Effect::hlsl is set too = "plain source": no ReShade macros, no second parse, no
  auto picks, no classical rewrites). Parser mode `sopt_glsl` (vendored reshadefx, beside sopt_hlsl): #version / #extension
  ignored, GLSL types (vecN / ivec / uvec / bvec / matCxR kept transposed as float{C}x{R}; matrix products error out),
  `layout(...)` / flat / smooth / noperspective / centroid / precision skipped, `in` / `out` globals become the entry
  point's parameters (inputs TEXCOORD<n> when a vec2 is named *uv* / *coord* / *tex*, else GLSLIN<n>; outputs SV_TARGET<n>;
  gl_FragCoord = SV_POSITION, gl_FragColor when there is no out), sampler2D X = texture __sopt_tex_X + sampler X
  (textureFactKey strips the prefix: key "<file> texture X"), uniform blocks = uniforms, intrinsic renames (fract, mix,
  inversesqrt, dFdx, roundEven, fma, bit casts) and special forms (atan(y, x), mod, lessThan ..., texture / texelFetch /
  textureLod / textureGrad / textureOffset / textureSize / textureGather -> tex2D* calls); one-scalar and truncating
  constructors (vec3(s), vec3(v4)). Frontend: GLSL lookups are fetch leaves in their own text (tlGlslFetches). Printer
  `toGlsl` (expr.cpp; mad -> a * b + c, rcp -> 1.0 / x, saturate -> clamp(x, 0.0, 1.0), vecN(s) where GLSL has no scalar
  overload); sopt-fx prints GLSL regions' variants with it; the variant header goes after #version / #extension; precise vecN.
  Test fx_glsl (tests/fx/sopt_glsl.frag). Variants of a variant file with SOPT_ALL 0..3 pass glslangValidator.
  Pinball trial (6 shaders, 5 .frag; facts for uSceneSize [1, 4096], textures [0, 1], ...; --time 20 --isa --sass): all parse,
  24 regions; static finds (crt-lottes ToLinear1 div -> mul 126 -> 76, hd.frag mix expansion 31 -> 26) are already done by
  the AMD / NVIDIA compilers; only crt-lottes Dist `-(pos - floor(pos) - 0.5)` -> `-(fract(pos) - 0.5)` survives (amd 7 -> 5,
  nv 8 -> 8, bit-exact). Owner (2026-10-08): measure GLSL faithfully: IsaConfig::glsl (sopt-fx sets it per GLSL region)
  emits a GLSL 4.50 fragment shader (emitGlsl, toGlsl syntax) and runs RGA's offline GLSL mode (`rga -s vk-offline -c
  gfx1100 --frag`, glslang + LLPC; no fxstat), parsed like fxstat (parseRgaIsa: cost = VALU + 3 * trans). Pinball: the same
  numbers as the FX route (both end in AMD's LLPC). NVIDIA stays ptxas (language independent). Owner's go: the Dist change
  was pushed to the owner's fork CeeJayDK/pinball-fantasies-encore, branch sopt/crt-lottes-dist (`0.5 - fract(pos)`, one
  commit). The add-round / uint fract forms were not used: slower than fract on Turing, AMD and Intel (only Ampere /
  Blackwell gain ~3 units).
  Found with it: variants printed identically to the original (a - c vs a + -c: rdna3 sub 5, add 4) were written; now
  dropped (fx_main: a.text == targetText).
  First AMD (amd-radeon-vega-renoir.csv, device 0x1636 = Renoir APU, Vega / GCN5):
  the base step mad(x, c.x, c.y) is 2 instructions there (GCN's constant bus takes one SGPR per VALU op, so
  one constant needs a v_mov), so 1 instruction = ~2.1 units: add / sub / min / max / floor / ceil / round /
  frac 1 op, neg / abs / saturate / satmad free, omod2 / omodhalf 0.0 (output modifier confirmed), omod3
  1 op (control), step 2, select / lerp 3, sign 5, rcp / sqrt / rsqrt / exp2 / log2 4 (quarter-rate
  transcendental), exp / sin / cos 5, pow 9, clamp / max3 / minmax 1 op + the v_mov (med3 / max3 one op),
  mul before a mad folded by the driver (-1.4). GCN, not RDNA (the rdna3 model is from RGA on gfx1100).
  Owner's parents' laptop (amd-radeon-hd-7400m-as-intel-hd-3000.csv): with
  switchable graphics on "high performance" DXGI still names the Intel HD 3000 (0x8086 / 0x0116), but the
  work ran on the Radeon HD 7400M: feature level 11_0 succeeded (HD 3000 has 10_1 only), and the numbers
  are VLIW (TeraScale 2): add / mul / min / max / floor / abs 2.6, rcp / sqrt / exp2 10.6 tput but 2.5 dep
  (the transcendental slot runs beside the chain), sin 16, sign 11, pow 24; omod2 / omod3 0.2 alike.
 GTX 1660 Ti (nvidia-gtx-1660-ti.csv): unreliable like the
  first RTX 4070 run (neg -1.82, satmad +6.8: the clock changed during the run); the rerun
  (nvidia-gtx-1660-ti-2.csv, new driver, "Prefer maximum performance") still is: neg -0.55, add 2.9, MUFU
  14.2, satmad +2.2 (boost / temperature still move the clock; v1 cannot correct it): v2 run wanted.
  First RDNA (amd-radeon-rx-9070-xt.csv, 0x7550, RDNA 4, clean: neg 0.03): the mad base runs at the
  dual-issue rate (~46.7 TFLOPS from it, spec ~48.7), so ops that cannot dual-issue show as 2 mads:
  add / mad2 / contract 4, min / max 4.7, floor / ceil / round / frac / clamp 7.9, select 11.7, step 12.2,
  lerp 9.7, rcp / rsqrt / sqrt / exp2 / log2 / sin / cos ~26, pow 58, sign 38 (slowest sign so far; the
  mad_sat form ~8), omod2 / omodhalf ~0 (output modifier on RDNA too), omod3 2.8, max3 / minmax +3.1,
  satmad -0.45, mul folded (0.38). No RDNA 4 model yet (owner's go needed).
  First RDNA 2 (amd-radeon-680m-rembrandt.csv, 0x1681 = probably Radeon 680M / 660M, Rembrandt iGPU, v1): neg / abs /
  saturate -0.5 (the reference ran ~0.5 slow: small drift), so +0.5: add / sub / min / max / floor / ceil / round / frac
  ~2.4 (as on Renoir, the base mad is ~2 instructions: 1 instruction ~2.2 units), mad2 / contract 3.4, step / select
  4.3, clamp 5, lerp 5.9, MUFU (rcp / sqrt / exp2 / sin ...) ~6.5 (~3 instructions), sign 12.5, pow 16.5, max3 1.3
  (v_max3), minmax 2.9, omod2 / omodhalf ~0.3 (output modifier), omod3 1.2, mul folded (-0.9). v2 run wanted.
  RX 6950 XT (amd-radeon-rx-6950-xt.csv, 0x73A5, Navi 21, RDNA 2 discrete, OpBench 0.3.0, clean: drift 0.45%, all
  consensus in 2 passes): one VALU instruction ~3 units (add / sub / min / max / floor / ceil / round / frac 2.97, mad2
  4.0, mul before a mad folded -0.98, as on the 680M), saturate 0.2, satmad 0, omod2 / omodhalf 0.0 (output modifier),
  omod3 1.4, max3 1.06 (v_max3), minmax 2.94, clamp 5.9 (max + min, no med3 for uniforms), step / select 5, lerp 7,
  MUFU (rcp / sqrt / rsqrt / exp2 / log2) 7.8, exp / log / sin / cos ~8, pow 19.5, sign 14.1 vs signmad 5.8 /
  signclamp 5.9 / signbits 5.9 / signsel2 4.9, roundadd 7.7 vs round 3 (worse), flooradd 16.6; int: iadd / iand /
  imin / ishr / irot / bitrev / utof / ftou ~2.95 (one op), imul 11.7 (quarter rate), popc 0 (v_bcnt_u32 adds its
  second operand: countbits + add is one instruction), fbh 11.8; half: mad16 -2.5 (packed fp16, 2x rate), add16 /
  mul16 1.5, rcp16 10.3. = the 680M (RDNA 2 iGPU, ~1.2x scale): two RDNA 2 devices agree.
  RTX 4090 Laptop (nvidia-rtx-4090-laptop.csv, Ada): tput / dep unreliable (neg -2.6, add / mul / min
  negative: laptop power management), only lat plausible (rcp / floor ~18, add 4): v2 run wanted. Two more v1 runs (same driver
  32.0.16.1714): nvidia-rtx-4090-laptop-hybrid.csv ("iGPU + dGPU" mode) is clean (neg -0.03, saturate -0.02) and
  groups with Ampere / Ada (= RTX 4070 b: add 3.45, min 4.49, clamp 9.1, select 10.1, floor 21.9, sign 25.5), except the
  MUFU ops ~7% lower (21.9 vs 23.7, pow 48.5 vs 51.8; v1 has one reference per run, so a clock rise mid-run makes later
  tests look cheaper); nvidia-ampere unchanged. nvidia-rtx-4090-laptop-dgpu.csv ("only dGPU, maybe") is unreliable
  like the first (neg -2.4, max3 16). An OpBench 0.3.0 run (fresh reference per test) would settle the MUFU gap. Waiting for more reports (AMD, Intel Arc wanted). Vulkan / SPIR-V path not covered (would need SPIR-V compiled in CI).
- Fast forms of expensive ops (owner, 2026-10-02: "put sopt and you to the task"; go for all five: Ampere /
  Blackwell models, targeted searches, library rules, opbench tests, precise in sopt-fx).
  sign: fxc lowers it to lt, lt, iadd, itof (the int->float conversion is quarter rate on Ampere /
  Blackwell: sign 18-28). Conversion-free exact forms (fxc output checked): saturate(x * 1e38) -
  saturate(x * -1e38) (mul_sat + add), clamp(x * 1e38, -1, 1) (mul, max, min; AMD med3),
  x > 0 ? 1 : (x < 0 ? -1 : 0) (lt, lt, and, movc); exact given FTZ (D3D10+ flushes fp32 denormals).
  x >= 0 ? 1 : -1 (ge + movc) is NOT sign (1 at 0); owner: check it as a context-dependent
  replacement when sopt runs (exact where the result is multiplied by something 0 at x = 0, e.g.
  sign(x) * pow(abs(x), g)). round: (x + 12582912.0) - 12582912.0 (RNE, |x| < 2^22) but fxc -O3 folds
  (x + c) - c to x, even with a uniform c; `precise` (supported by ReShade FX) keeps it ([precise]
  adds in DXBC). So fxc reassociates float math: sopt variants relying on rounding need `precise`.
  Done: cost models `nvidia-ampere` / `nvidia-blackwell` (provisional, kNvidiaAmpere / kNvidiaBlackwell,
  search order); library rules (sign x5 incl. sopt's own find mad(saturate(mad(x, 1e38, 0.5)), 2, -1) =
  mad_sat + mad, the signed-pow two-way select, the add-round with |x| < 2^22); opbench tests signmad,
  signsat, signclamp, signsel, signsel2, roundadd (roundAdd helper with precise); `needsPrecise` (expr.cpp:
  (v + c) - c, (v + c) + -c, mad(a, b, c) - c with |c| >= 2^22): sopt-fx writes such variants as
  `precise floatN __sopt_p<line>_<k> = ...;` and the measurement effects (emitEffect) as precise. fxc
  checked: without precise it folds mad(uv.x, 1000, 1.5 * 2^23) - 1.5 * 2^23 to uv.x * 1000 (wrong);
  precise propagates backwards to the ops feeding the value (no contraction there). Targeted searches
  (scratchpad ff/, 20 s, 5 models): round 24 / 23 / 12 -> 8 (library); sign: rdna3 16 -> 8 (clamp),
  intel 14 -> 10 (mad_sat form); floor / frac / ceil: nothing cheaper; signed pow: Turing finds the
  two-way select. Then floor / ceil / frac rules from the add-round (r - saturate((r - x) * 1e38), r +
  saturate((x - r) * 1e38), d + saturate(d * -1e38); 5 instructions as precise, fxc checked): Ampere /
  Blackwell 23-24 -> 20-21. Batch 2 (sign rerun, ceil, clamp, select, lerp, pow, exp, sin): sign 28 / 18
  -> 10 (mad_sat form) on Ampere / Blackwell; clamp, select, lerp, pow, exp, sin: nothing cheaper
  (Blackwell min / max raised 3 -> 4 so clamp = min + max: fxc writes clamp as max + min).
  Exhaustive float check (scratchpad ff/exh.c, every float in [-2^22, 2^22], FTZ): the round, floor,
  ceil, frac and mad_sat sign forms are exact; sopt's own Blackwell ceil x + C - (x + C - (x + 0.5)) was
  wrong for x in (0, 6e-8) (x + 0.5 rounds to 0.5, the tie goes to even) but passed sampling: a
  verification gap. Fix: specialValues adds tiny magnitudes (+-FLT_MIN, 1e-30, 1e-20, 1e-10, 1e-7, 1e-4)
  inside the range, not for compile-time / library `const` variables; it rejects that ceil; it also
  showed frac(frac(a)) -> frac(a) (Mesa) wrong for tiny negative a (now `where a >= 0`). Bench (examples,
  time 30): identical.
- docs/inexact-tricks.md (owner, 2026-10-02): every not-exact or conditional trick we find, with what is
  wrong with it and when it is safe (to avoid them when found again, and for programmers who can rule
  the limitation out). Add new ones there as they turn up.
- opbench version 2 (owner, 2026-10-02: "make v2 now" with the signing work, no v1 update; built as
  0.1.0 = `project(sopt VERSION 0.1.0)`, items 1-7 below all done; mingw cross-build and a Wine run checked;
  CSV readers must skip '#' lines (scratchpad opt/table.py does)). Release / signing (owner's go, plan
  2026-10-02): `.github/workflows/release.yml` (tag v* or manual = draft: Windows build, version-info check,
  sopt-opbench-<v>.zip + sopt-windows-tools-<v>.zip + SHA256SUMS.txt; SignPath step only when the secret
  SIGNPATH_API_TOKEN exists), VERSIONINFO (CompanyName CeeJay.dk, `sopt_version_info` in CMakeLists.txt,
  tools/windows/version.rc.in) and tools/windows/app.manifest on the exes, README code signing policy +
  privacy sections, docs/signing.md (the owner's SignPath steps, artifact configuration XML). Was the
  WISHLIST: (1) warm-up before measuring and a fresh mad base right before every test, so a GPU clock change
  only hits one test, with a warning when the base drifts (the RTX 4070 run); (2) the new
  fast-form tests (signmad, signsat, signclamp, signsel, signsel2, roundadd, flooradd, fracadd, already
  in the code); (3) CSV: gpu / vendor / device / driver once in header lines at the top instead of on every
  row (owner; the table script must read both formats); (4) a VERSIONINFO resource (product, version, description) and a manifest for
  sopt-opbench.exe: Windows 11 Defender flags the static-CRT build as Trojan:Win32/Sabsik.FL.A!ml (an ML
  heuristic false positive on an unsigned exe); the dynamic-CRT build is not flagged (owner, 2026-10-02:
  keep that one; CMake back to the default runtime, README names the VC++ redistributable). Report false positives at microsoft.com/en-us/wdsi/filesubmission (per
  build); code signing (Azure Trusted Signing, or SignPath if the repo is public) is the real fix, later.
  (5) (owner) after the run, print a readable summary in the console: tput cost per op ("rcp costs 23.6 =
  ~6 mads"), grouped (free / cheap / one op / expensive), with colors (ANSI via
  ENABLE_VIRTUAL_TERMINAL_PROCESSING, plain text fallback) and some ASCII / terminal art; warnings for a
  drifting base shown there too. Layout (owner): header banner with program name and the measured card,
  below it "Also detected in system:" with the other adapters (as --list shows them); then one row per
  test in aligned columns: test name, cost, bar, comment (free / cheap / one op / expensive, "≈6 mads").
  Each other adapter gets "Use --adapter N to test this" on its right; colors that fit. Display order is
  fixed, the same on every card: from cheapest to most expensive as expected on most cards (not sorted by
  the measured card's costs). Measuring order is free; with a fresh base per test it hardly matters.
  (6) (owner's go) every test twice, forward then backward through the list, averaged: slow drift
  cancels, and spikes (RTX 4070 sqrt +2.2) show as a disagreement between the two passes (flag it);
  about double the run time.
  (7) (owner's go) export `NvOptimusEnablement = 1` and `AmdPowerXpressRequestHighPerformance = 1` from
  the exe so laptops with switchable graphics hand it the discrete GPU (owner's parents' laptop: Radeon HD
  7400M + Intel HD 3000; --list showed only the Intel GPU, which is feature level 10_1 and cannot run it).
  0.1.0 released 2026-10-02 (PR #2 merged; this session cannot push tags: release.yml run manually on main
  makes a draft, the owner publishes it, which creates the tag). Owner's first v2 run (GT 1030): every box /
  bar character printed as '?': MSVC compiled the tools without /utf-8, so "█" went to the ANSI code
  page (one '?' each; a console code page problem would show 3 characters each); the mingw / Wine build
  looked right. 0.1.1: /utf-8 /we4566 on the Windows tools, "~N.N mads" with one decimal. The run itself:
  reference drift 48% (tput) / 30% (dep), yet results = the clean v1 GT 1030 run (min 6.8, abs 3.5, MUFU
  ~10, pow 24): the fresh reference per test works.
  Second RTX 5080 (nvidia-rtx-5080-b.csv, v1, real device ID 0x2C02, clean: neg -0.1) = the first 5080 and the
  5090s (add / min / max 3.2, clamp 8, floor / MUFU 22.4, sign 18.3, pow 52): Blackwell group confirmed.
  opbench version 3 = 0.2.0 (owner, 2026-10-03: testers are the hard part, a test takes seconds, "include a
  lot"; all four groups): Test::type (float, float2..4, uint, min16float; uint constants are random 32-bit
  patterns with c.x odd), vector tests vs mad2v..mad4v (dot2..4, cross, length, distance, normalize,
  reflect: fxc writes dp3, the driver splits it), fxc-expanded intrinsics (smoothstep, fmod, sincos, tan,
  atan, atan2, asin, acos), integer chains (x ^ a) * b (iadd, iand, imin, ishr, irot (fxc: bfi), imul,
  popc, fbh, bitrev, unitf, utof, ftou), ftoitof (with | 1: fxc writes float(int(v)) as one round_z),
  bitor, signbits (fxc: and + iadd), half precision (mad16 ... exp2_16; CSV header says whether the driver
  reports 16-bit min precision). Layout (owner): other adapters right after the GPU line, verbose mode
  headings, capitalized table headings, summary in sections; TESTS.txt (zip) explains every test.
  0.3.0 (owner, 2026-10-03, after his 0.2.0 run: the 1/8 blocks showed as boxes in the Windows console
  font): renamed OpBench (target opbench, OpBench.exe, OpBench-<v>.zip); only full / half blocks (CP437):
  bars with 4 levels per cell from bright / dark color pairs (owner's design), a title box (owner, after a block
  logo round: "we are overthinking the logo": "OpBench <v> - by CeeJay.dk" in a cyan double-line box, the same
  printBox as the summary banner; preview renderer for ANSI output: scratch logo/render.py), a 6-level progress
  bar, Ops column (Cost / 4, one decimal: owner ok); extra passes (owner's redundant-sensor idea): tests
  whose readings disagree are measured again (alternating direction) until > half agree, max 6 passes
  (`consensus`, kMaxPasses), CSV columns passes / consensus / readings.
- OpBench 0.3.0 on the owner's cards (2026-10-03; docs/opbench/intel-uhd-630-v3.csv, nvidia-gtx-1660-v3.csv): both
  = their v1 runs within 0.1-0.3 on every old test (the 1660 despite 60% reference drift in tput: the fresh
  reference per test works), all tests consensus in 2-3 passes. New tests, tput: GTX 1660 (Turing): signsel2 -0.2
  (free), signbits 0.6, signclamp 3.8, signmad 7.7 vs sign 8.2; roundadd 8.0 vs round 12, flooradd / fracadd 20 (worse
  than floor 12); dot2 / dot3 / dot4 7.6 / 12.5 / 15.9 (= 2 / 3 / 4 fma: no hardware dot), cross 24, normalize /
  length 24, distance 37; int: ixmul 0.1 over the mad base, iadd 0.6, imul 0.8, iand / imin / ishr 4, irot 8, popc /
  fbh / bitrev / utof ~12 (quarter rate), ftou 8, ftoitof 27, bitor / signbits 0.6; half: mad16 0, add16 / mul16 2,
  rcp16 / sqrt16 / exp2_16 16 (vs 12 in fp32); atan 50, atan2 59, asin 36, acos 32, tan 44. UHD 630 (Gen9.5): signmad
  7.2 / signsel2 3.6 / signbits 7.2 vs sign 14.4; roundadd 7.7 vs round 3.9 (worse), flooradd / fracadd 18.5; dot3 14.4,
  dot4 18.3, cross 22, length 32; int: ixmul 7.5, imul 7.3 (32-bit mul = 2 ops), ishr 7.3, irot 18, popc / bitrev 4.7,
  utof / ftou 3.6, ftoitof 15; half: mad16 -1.9 (fp16 faster than fp32), add16 2.6, mul16 0.6, rcp16 12.8; atan 64,
  atan2 78. omod tests sit under the rcp's issue rate on both (NVIDIA 0, Intel 0.8 for omod2 / half / 3 alike).
- OpBench output modifier scales (owner, 2026-10-03: "test whether x8 and x0.25 are free ... I expect them NOT
  to be free on modern hardware, but we want to know"): tests omod4 (AMD's third scale), omod8, omod0.25, omod0.125
  (DX9-era _x8 / _d4 / _d8), base rcpmax like omod2; with the trunc test released as OpBench 0.4.0 (2026-10-03).
  Owner's 0.4.0 runs (docs/opbench/intel-uhd-630-v4.csv, nvidia-gtx-1660-v4.csv; old tests = 0.3.0 within 0.6): trunc =
  round = floor (UHD 630 3.96, one op; GTX 1660 12.0, quarter rate; lat identical to round): not faster. Every omod
  scale (2, 0.5, 4, 8, 0.25, 0.125) = the x3 control on both (tput: the mul hides beside the rcp, NVIDIA 0, Intel
  ~0.75; lat: one dependent mul, Intel ~4.4, NVIDIA 4.8): no output modifier on Intel Gen9 / NVIDIA Turing. Whether
  x4 / x8 / x0.25 are free on AMD (the only one with omod) needs an AMD 0.4.0 report. First AMD 0.4.0 report:
  RX 6700 XT (amd-radeon-rx-6700-xt.csv, Navi 22, 0x73DF, drift 0.1%, all consensus): = the RX 6950 XT within 0.6 on
  every tput test (only length / atan / atan2 0.6-1.2 lower): third RDNA 2 device, amd-rdna2 unchanged. omod2 /
  omodhalf / omod4 0.0 (free), omod8 / omod0.25 / omod0.125 = the x3 control (tput 1.2, lat 3.1): exactly AMD's
  output modifier set (x2, x4, x0.5), as CostModel::amdFolds assumes. trunc = round = floor (one op, 2.97).
  Two cards, stock and undervolted (OpBench 0.4.0, 2026-10-04; nvidia-rtx-4090-laptop-v4-stock / -undervolt,
  nvidia-rtx-2060-stock / -undervolt): reference drift 13-128% in every run, yet every test reached consensus (the
  fresh reference per reading works) and undervolting changes no cost. RTX 4090 Laptop = RTX 4070 (Ada / nvidia-ampere)
  within 15% on every tput test (MUFU 23.7, add 3.5, min 4.5, clamp 9.9, sign 27.4-28.2, pow 52): the earlier v1 hybrid
  run's 7% lower MUFU was drift, nvidia-ampere unchanged. RTX 2060 (0x1F15) = GTX 1660 v4 (Turing) on every test except
  iand: 1.05 tput / 0.3 lat (~free, like iadd) vs 4.0 / 3.8 on the 1660; driver 32.0.16.2002 vs the 1660's
  32.0.15.6614, so most likely the newer driver fuses the step's xor and and into one LOP3 (3-input logic op): a
  driver difference, not hardware.
- TexBench (owner, 2026-10-04: texture costs next to math, "when to use math and when to use lookup tables";
  do not assume R8 / RG8 / RGB10A2 / RG11B10F / the other ReShade formats perform as expected, test them; a
  separate exe since it doubles the run time): tools/windows/texbench/texbench.cpp (target texbench,
  TexBench.exe, measure-textures.bat, TexBench-<v>.zip in release.yml, TexBench.exe in the tools artifact);
  OpBench's console / statistics / adapter / timestamp code moved to tools/windows/benchkit.hpp (shared;
  OpBench checked under Wine after the move). Tests: 19 formats (18 ReShade + RGBA8 sRGB) coherent bilinear
  (1024^2, 8 x 8 thread tiles, int formats Load) and random Load (4096^2); RGBA8 access / filtering; LUT 256x1,
  LUT 32^3, random 512^2..8192^2; pixel shader ddx / ddy / fine / coarse / fwidth and Sample bilinear /
  trilinear (1.5 texels per pixel) / aniso 4:1; render target writes per format (GB/s, 3840 x 2160). Each read's
  coordinate depends on the previous result; bases compute the same coordinate without reading. Runs under
  Wine (xvfb-run, lavapipe: functional only, timestamps meaningless there).
  First runs (owner, GTX 1660, 2026-10-04, 2 runs agree; docs/texbench/nvidia-gtx-1660*.csv; units: mad = 4):
  coherent bilinear ~39 (~10 mads) for every format up to 32 bits (R8 = RG8 = RGBA8 = RGB10A2 = RG11B10F = sRGB =
  R16F = R32F), 64-bit and RGBA32F ~102 (half rate), int Load ~35; Load = point = bilinear = gather; trilinear 104,
  aniso 8:1 485; latency bilinear ~113. ddx / ddy (= coarse) 28, ddx_fine / ddy_fine 12, fwidth 44. LUT 256x1
  (random) 193, LUT 32^3 1080, random over 512^2 885 .. 8192^2 7740. Two test flaws: (1) "random" format reads:
  the next coordinate depends only on the value read, so the chain collapses onto as many addresses as the format
  has distinct values (R8 256 -> cached, 115; R16 / R32F -> DRAM, ~6000): measures data entropy, not the format;
  (2) writes reach ~300 GB/s (> the 1660's 192 GB/s peak): the smooth gradient compresses (DCC); R8 74 / R16 155
  GB/s = ROP fill rate. Fixed (owner's go): random 2D reads use x = (t.x + uv.y) * c.z + c.w (int: low 10 bits
  of tu.x plus uv.y; same op count as the bases), writes run twice per format with one shader (U[0].x picks):
  noise (integer hash of the pixel) and the smooth gradient, summary Noise / Smooth / Gain. OpBench rerun
  (nvidia-gtx-1660-v4-2.csv, driver 32.0.15.6614) = v4, iand 3.99 again: the RTX 2060's 1.05 is likely its newer
  driver; owner will update his driver and rerun.
  Progress scale (owner): the marking digit of each label (0 of 0%, 5 of 25%, 0 of 50%, 5 of 75%, first 0 of
  100%) on cell round((cells - 1) * q / 100) (benchkit scaleLine, console Progress).
  Cache and compression tests (owner's go, 2026-10-04, for topt, the owner's texture sampling optimizer):
  "Cache sizes" (random Load from RGBA8 textures of 4 KB .. 256 MB in 2x steps), "Cache use" (spread N: random
  within N x N texels around the thread's pixel, N = 1 .. 256, kSpread with the cbuffer scale, base addr.spread;
  row / column 32 / 256; group 8x8 / 16x4 / 32x2 / 64x1 via Test::tileW; texel size: R8 / RGBA8 / RGBA16F /
  RGBA32F random over 1024^2), writes noise / smooth / flat (U[0].x 1 / 0 / 2) with two Gain columns.
  Intel UHD 630 (docs/texbench/intel-uhd-630.csv, the pre-fix build): unlike NVIDIA, formats differ: bilinear
  ~35 for R8 .. RGBA8 / R16F / RG16F / R32F, ~93 (half rate) for RGBA8 sRGB, RGB10A2, RG11B10F and the 64-bit
  formats, RGBA32F 211 (quarter); int Load 22; writes (shared DDR4, ~38 GB/s): RGBA8 / RGBA16F / R32U 38 but
  RGBA16 / RG16 / R32F / RG32F / RGBA32F ~20-23, sRGB / RGB10A2 / RG11B10F 26-28; ddx / ddy / ddx_fine 5.6,
  ddy_fine 12.5, fwidth 15.
  Blending (owner's go): Stage::Blend, RGBA8 / RGB10A2 / RG11B10F / RGBA16F / RGBA32F, plain + add (ONE, ONE),
  lerp (SRCALPHA, INVSRCALPHA), multiply (DESTCOLOR, ZERO), min (OP_MIN) by blend state vs a shader reading the
  content texture (blendSource); every pass restores the target from a noise texture by CopyResource, copies
  timed alone right before and subtracted (blendPass); CSV config "blend" (ms per pass). B/op column (owner:
  "bandwidth per performance"): texel bytes / Ops for Test::perByte (format coherent / random, texel size).
  Polish (owner): "(shorter / longer / lower is better)" under every graph / table (OpBench too); B/op became
  GB/s (texel bytes / (Ops x the reference fma's ns per step)); kFormats ordered by texel size; ddy_coarse and
  "Sample point" added to the pixel shader section; GPU names in vendor colors (benchkit vendorColor: NVIDIA
  bright green, AMD bright red, Intel bright blue).
  Everything ReShade FX / HLSL can do (owner's go 2026-10-04, after a gap list against the parser's
  intrinsics): OpBench + cosh / sinh / tanh / log10 / radians / ldexp / frexp / modf / isnan / isinf / f16round
  / bitcast / refract / faceforward / det3 / matmul4 / transpose / fbl / icmpsel / udiv / umod / idiv / imod /
  itof. TexBench "Texture functions" (offsets, gather G/B/A, Load mip 1, grad, aniso 2/4/16, trilinear in 5
  formats, real 1D, 3D 1024x1024x2 (Tex::Vol), size queries with an x-dependent mip level (the plain query is
  hoisted), address modes on kCoherentWide), "Color lookup tables" (Tex::Lut2D N slices side by side, 2 reads +
  lerp, vs 3D N^3, N = 32 / 64, kLutColor from the pixel position), compute (storage stores per format via
  Tex::Storage / Test::uav, formats without typed UAV store support skipped; groupshared read / write / stride 32
  / barriers: fxc drops groupshared writes nothing reads, so computeSource reads GS at the end; 8 atomics on
  groupshared and R32U storage, own address vs 64 threads on one (not a dispatch: TDR risk); local array
  (indexable temp), const array (icb), select vs uniform / divergent [branch]), "Pass states" (Stage::Pass: 1-8
  RGBA8 targets, clears, GenerateMips, heavy 32-sin shader vs stencil 50% / discard tiles / discard pixels).
  Progress bars: at most benchkit::kMaxCells (70) cells (stepsPerCell).
  First full run (owner, GTX 1660, 2026-10-04, docs/texbench/nvidia-gtx-1660-v5.csv, docs/opbench/nvidia-gtx-1660-v5.csv):
  random reads now ~6400-7500 for every format (DRAM bound: the fix works); cache sizes: <= 32 KB ~100, 128 KB -
  1 MB ~450, 2 MB 940, 4 MB 2640, >= 16 MB ~6000-7400 (texture cache ~64 KB, L2 1.5 MB); spread <= 8 texels ~35,
  16-32 ~80, 64+ 280-470; row = column (tiled layout); offsets, size queries, address modes, 1D = 2D free; grad 1:1 =
  aniso 2:1 = trilinear 104, aniso 4:1 231, 16:1 992; trilinear R8 / RGB10A2 / RG11B10F 104, RGBA16F 167, RGBA32F
  232; tex3D linear 112; LUT 32: 2D (2 reads) 108 vs 3D 104, LUT 64: 187 vs 146 (3D wins); storage stores
  coherent RGBA8 53, other 32-bit ~67, 64-bit 140-164, 128-bit ~400, random ~7400-8300; groupshared read 1.7 /
  write 3.8, stride 32 ~460-500 (bank conflicts), barrier 18, groupMemoryBarrier 48, memoryBarrier 66; gs atomics
  ~1 (CAS 16), 64 on one address 155-545 (CAS 1020); storage atomics ~250-280 (CAS 532), one address ~1000-1240;
  local array read 40, write + read 848, const array (divergent index) 239; derivatives as before. OpBench: cosh /
  sinh 28, tanh 44, log10 12, radians ~0, ldexp 7, frexp 26, modf 12, isnan 4, isinf 7, f16round ~0, refract 45,
  faceforward 23, matmul4 68, transpose free, det3 32, fbl 27, icmpsel 8, udiv / umod ~67, idiv / imod ~82, itof 12,
  iand still 4.0 (driver 32.0.15.6614). Flaws found and fixed: CSV test names with commas were unquoted; the heavy
  pass shader folded to a constant in fxc (now cbuffer constants); the branch tests were flattened by the driver
  (sides now 4 sin / 4 cos); writes measured above the 1660's 192 GB/s (230-300: back to back full-screen draws
  stay in NVIDIA's on-chip tile cache) - writes and draw pass tests alternate between two targets; blend results
  were two-valued (~0.42 / ~0.74 ms, copy-based restore) - restore by plain draws, two targets; summary lines fit
  the console (consoleColumns, names <= 24, CmpXchg), numbers keep their width.
  Restructure (owner, 2026-10-04: "OpBench for ops, TexBench for texture operations", pixel shader ops stay):
  groupshared read / write / stride 32 / barriers, groupshared atomics (aAdd .. aCmpXchg, "1" = 64 threads on
  one address), local / const arrays, select vs branches moved to OpBench (Test::setup kGroupshared /
  kLocalArray; a step with ';' is statements). TexBench keeps storage stores and storage atomics (aAdd (1) ...).
  Formats x filtering matrix (owner: point vs bilinear differ in some formats): every format x Load, point,
  bilinear, gather, trilinear, aniso 2x / 4x / 8x / 16x (MaxAnisotropy on a 16:1 footprint; Test::maxAniso;
  integer formats Load + gather), one summary table (printMatrix) with the bilinear GB/s; replaces the coherent
  format list, the RGBA8 access section and the per-format trilinear / aniso tests. Test::needs (format support
  bits) leaves out what a GPU lacks (storage, gather, mip autogen) and lists it. CSV column "seconds" per test
  and "# run time" (owner: shrink texture sizes where they do not matter, tune as we go). Graphs grow to 40
  characters in wide consoles.
  Maxwell (2026-10-04, OpBench 0.4.0, clean): GTX 860M (GM107, nvidia-gtx-860m.csv) and Quadro M5000M (GM204,
  nvidia-quadro-m5000m.csv) = Pascal except min / max / step 4.6-4.9 (Pascal 6.8), clamp 11.5 (13.7): cost model
  `nvidia-maxwell` (kNvidiaMaxwell). The 860M (driver 32.0.15.8278) measures sqrt 24 (rsqrt + rcp), the M5000M
  (32.0.15.8194) 10: another driver difference. Maxwell integer: imul slow (ixmul base 10, XMAD), utof / ftou ~free,
  bitrev 3.5, popc 7, fbh 14; min16float runs at 32 bits.
  GTX 1660 Ti (nvidia-gtx-1660-ti-v4.csv, driver 32.0.16.1714, clean tput) = GTX 1660 except iand 1.1 (1660 on
  32.0.15.6614: 4.0): with the RTX 2060 (32.0.16.2002: 1.05) the third card where a 32.0.16 driver makes the
  xor + and one instruction: a driver improvement, not hardware.
  Confirmed by the owner (2026-10-04): his own GTX 1660 after a driver update measures iand ~1 like the others (same
  card, only the driver changed; most likely LOP3 merging the and + xor). measure-both.bat (owner): OpBench, then
  TexBench, no pause in between, pause at the end (tools artifact / zip).
  Run time (owner: TexBench "takes forever" on the UHD 630): calibrate (Plan) starts at one iteration and, when a
  compute run still takes > 8 ms, halves the thread groups down to kMinGroups (1024 = 64K threads); texelData uses
  splitmix64 instead of mt19937 + uniform_real_distribution; "Compiling N shaders ... k" before "Warming up"
  (TexBench compiled its ~1000 shaders after printing the 2-second warm-up message; OpBench gets the counter too).
  Run time vs accuracy (owner: "good numbers first, but do not keep users longer than needed"): reps 7 -> 5 in
  both programs; cache-use tests on 2048^2 (reads stay within 1408 texels), coherent storage writes into 1024^2
  (random stay 4096^2). Pending the owner's next runs (seconds column): whether the matrix keeps dep / lat
  (owner: they stay only if we learn something from them).
  Intel UHD 630 full run (docs/texbench/intel-uhd-630-v5.csv; the build before the write / blend fixes, names with
  commas unquoted): formats: 8 / 16 / 32-bit bilinear ~35 except sRGB / RGB10A2 / RG11B10F / 64-bit ~93, RGBA32F
  209, RGBA32U/I Load 86; trilinear R8 93, RGB10A2 / RG11B10F / RGBA16F 209, RGBA32F 441; grad 1:1 79; aniso 2:1 93,
  4:1 209, 16:1 905; tex3D linear and tex3Dfetch both 93 (3D loads slow); size queries NOT free (tex2Dsize 26,
  tex3Dsize 77); offsets / gathers / address modes free; LUT 32 2D = 3D 89.6, LUT 64 2D 168 vs 3D 128; cache
  sizes <= 32 KB ~100, 64 KB 204, 128 KB - 512 KB ~380-520, 1 MB 700, 4 MB 1680, 256 MB 4240 (L3 + shared LLC:
  gradual); spread <= 4 ~20, 8 30, 16 60, 128+ 290-370; row 256 118 vs column 256 291 (columns cost more here);
  group shapes equal (29.5); stores coherent 70-72 (R8 114), 64-bit 137, 128-bit 256, random 3400-3900; gs read
  1.7, write 11.4, stride 32 ~30 (mild bank conflicts), barrier 35, groupMemoryBarrier 4, memoryBarrier 62; gs
  atomics ~30 (CAS 40), one address 224; storage atomics 94 (CAS 242), one address ~1710; array read 27, write +
  read 116, const array 94; branch uniform 15.5 vs divergent 31.7 vs select 29.8 (branches work here);
  derivatives as before. Writes / blending / pass states were shader bound: the 4-hash noise (integer
  multiplies are slow on Gen9) capped an RGBA8 write at ~11.5 GB/s, linear in bytes per pixel (R8 2.9, RG8 5.7),
  while the folded "heavy" constant pass wrote at ~40 GB/s (the DDR4's bandwidth). Fixed: kNoise = one Load per
  pixel from a 128 x 128 noise texture (TN RGBA32F / TNU RGBA32U at t4 / t5, bound once) for writes, blending
  and pass states. discard per pixel cost 3x there (2.98 vs 0.83 ms).
  measure-all-gpus.bat (owner): OpBench + TexBench for every GPU in the PC, each once (`--adapters` prints the
  hardware adapter indices, one per LUID and per vendor / device / subsystem / revision / memory (owner: the GTX 1660
  was listed twice with different LUIDs, so --adapters printed 0 1 2), no software adapter; the batch loops over them with
  for /f "usebackq" ... (`call "%~dp0OpBench.exe" --adapters`)); checked under Wine (cmd).
  Pixel shader order (owner's go 2026-10-04: atomics show how the GPU schedules pixels; runOrder, not a timing,
  after the measurements, `--filter order`): one full-screen draw into 1024^2, each pixel InterlockedAdd on one
  counter and stores the number at its position (R32_UINT UAV, read back). Blocks: runs of N numbers (N = 4 ..
  256), share whose bounding box is exactly N pixels ("compact") + the most common shape; the largest N with >= 75%
  compact = "pixels shaded together". Tiles: aligned B x B squares, B^2 / (max - min + 1). PNGs (WIC, owner) next to the CSV
  (order gradient; middle 64^2 8x with block colors and lines). CSV config "order".
  Results per section (owner, 2026-10-04: "hide the run time" by showing each section as it completes): benchkit
  Progress::start / pause (erases the bar, scale and blank line) / resume (redraws them filled to the current step);
  OpBench measures in display-order sections (Group: shown tests + bases / solos with the first section needing them;
  leftovers last; all 3 configs per section, fwd / bwd within the section), graph scale fixed at 100 units; TexBench
  prints a section when its last test is done (`left` counts; printMatrix / printTable / printWrites / printBlend /
  printPass). Final summary = GPU box, warnings, footer.
  Score boxes (owner, 2026-10-04: "a number users can brag about", spec-list units): benchkit printScore (double-line
  cyan box, headline in large yellow block digits, bigNumber / threeDigits / visibleColumns). OpBench: fp32 TFLOPS
  (mean reference fma), fp16 TFLOPS (mad16, only with 16-bit min precision), special functions Gops/s (rcp step).
  TexBench: texture rate GTexels/s (RGBA8 bilinear whole step time: tex and ALU overlap, so vsBase understates the
  texture time; spec-like), pixel fill rate (max write GB/s / bytes), memory bandwidth (max noise write). Also as
  "#" CSV header lines. CSV rewritten at every section display (GPU idle then; owner: not during measurements).
  Pixel shader order timed too (owner): plain / store / counter + store draws, units per pixel over plain.
  TexBench 0.5.0 full runs (owner, 2026-10-04; docs/texbench/*-v6.csv): run time 211 s (GTX 1660) and 178 s (UHD 630; the
  earlier builds took "forever" there). Scores: GTX 1660 165.8 GTexels/s (spec 157 at 1785 MHz: boost above it), 63.5
  GPixels/s (spec 85.7), 154 GB/s writes (spec 192); UHD 630 15.4 GTexels/s, 9.7 GPixels/s (8 px/clk x 1.2 GHz = 9.6),
  25.6 GB/s (dual DDR4-2400 peak 38.4). Pixel shader order, GTX 1660: runs of 32 numbers are 4 x 8 pixel blocks (100%
  compact; a warp = 8 quads), 64 not (0.7%: the next warp lands elsewhere); 512 x 512 tiles 72% contiguous. UHD 630: no
  numbers at all (all pixels "without a number"; the store itself ran: it costs time) - counter switched from a
  RWStructuredBuffer to a 1 x 1 R32_UINT texture, counter / missing pixels now CSV rows; rerun wanted.
  That changed the GTX 1660's result (owner's 0.5.0 run: blocks 0% compact, counter + store 0.75 ms vs 0.04): NVIDIA
  merges a warp's buffer atomics into one (consecutive numbers per warp: the 4 x 8 blocks), texture atomics are per
  lane (interleaved, 18x slower). Now: structured buffer first, texture only when the buffer gives no numbers
  (OrderResult::counterKind, CSV row "counter kind"). Real cause on the UHD 630 (owner's next CSV: counter 2097152 = 2x the pixels):
  the counter cleared while bound to OM was not reset between the warm-up and the measured draw; now cleared while
  unbound, and the numbers are taken relative to the smallest one read back. OpBench score: fp16 / rcp from their costs relative to the
  reference (raw timings came from other moments: 1660 fp16 showed 3.7 vs fp32 4.7 TFLOPS at the same cost, 45% drift).
  Stall on the owner's UHD 630 (TexBench, after the random section, 2026-10-04): a disjoint timestamp reading (-1)
  counted as "faster than 2 ms", so calibration doubled the run length blindly (up to 2^20 iterations). Fixed:
  Timer::time retries disjoint readings (4 tries), calibrate / draw-count loops stop on -1; a query that fails
  (device removed) or takes > 60 s ends the run with a message naming the test (benchkit gCurrent).
  Owner confirmed: Windows logged event 4101 (display driver reset, TDR) at the stall. Caret hidden while running
  (ESC[?25l, restored atexit / Ctrl+C). Scrolling (owner: every update snapped the console to the bottom): option 2,
  progress only in the window title between sections, the bar redrawn when a section prints (Progress::draw).
  Title (owner): "<program> - <GPU> - <pct>% <test>" (benchkit gGpu / setTitle), "done" at the end, "stopped (error)"
  in fail(). Live bar (owner): Progress::live until the first section prints; compiling shows a 30-cell bar + % (and in
  the title). Background shader compiling per section: owner agreed to wait until after the 0.5.0 release (driver-side
  compilation beside the measurements needs a test round on real cards).
  ShaderInfo (owner's go 2026-10-04, after the iand driver finding: the real graphics driver's view instead of
  ptxas; tools/windows/shaderinfo, ShaderInfo.exe + shader-info.bat in the tools artifact): Vulkan at run time,
  per GPU: VK_KHR_pipeline_executable_properties (statistics + internal representations of two compute shaders,
  int.comp / float.comp -> shaders_spv.h; `--spv` adds one), VK_AMD_shader_info (VGPRs, disassembly),
  VK_KHR_performance_query counters (owner's mention; listed only), yes / no for VK_AMD_gpa_interface (counters, thread
  traces, PROFILING clock mode: stable clocks for OpBench on AMD later?) and VK_INTEL_performance_query, all device extensions in the file. Report shaderinfo-<gpu>.txt. Lavapipe has none
  of them (Wine check: runs, reports "nothing"); waiting for the owner's GTX 1660 / Intel reports to decide.
  First reports (owner, 2026-10-04; docs/shaderinfo/): GTX 1660 (driver 617.14): pipeline executable properties yes but
  statistics only (Register Count 16, Binary Size 1280 / 768 bytes ~ 16 bytes per SASS instruction, Local Memory Size
  garbage 2^36), no disassembly, no performance query. UHD 630 (101.2141): Instruction Count (25 / 39 GEN instructions),
  Cycle Count estimate (87 / 152), SEND count, spills, loops; no disassembly; VK_KHR_performance_query with 195 counters
  (EU active / stall, FPU0 / FPU1, sampler busy / bottleneck, L3 / GTI bytes, ...) and VK_INTEL_performance_query.
  So: an Intel instruction / cycle count source (sopt has none) and NVIDIA register counts / binary size from the real
  drivers; using them in sopt is a design decision for the owner.
  Owner (2026-10-04): if useful, driver shader statistics could also be a ReShade feature (not this project's scope;
  a ReShade add-on like sopt-timer would be the natural route).
  Release 0.5.0 (owner, 2026-10-05: "release tonight so people can use them while I sleep"; one zip for testers):
  release.yml builds GPU-Bench-<v>.zip (OpBench, TexBench, ShaderInfo, GPU-Bench.bat menu (owner: number keys, colors), measure-main-gpu
  (renamed from measure-both, owner) / measure-all-gpus run ShaderInfo
  first, README.txt = tools/windows/GPU-BENCH-README.txt, <Program>-README / <Program>-TESTS) instead of the separate
  OpBench / TexBench zips; sopt and sopt-windows-tools zips unchanged. The footers name OpBench-TESTS.txt /
  TexBench-TESTS.txt. Process: PR merged to main, release.yml run manually on main = draft, owner publishes.
  0.5.0 released 2026-10-05 (PR #11 merged; final runs of both owner cards in docs/opbench/*-v6.csv and
  docs/texbench/*-v7.csv: order test counter 1048576 via the structured buffer on both, NVIDIA 4 x 8 warp blocks,
  Intel 4 x 4 (SIMD16); all tests consensus; fp16 = fp32 on the 1660). Release notes (owner): CHANGELOG.md, one
  `## <version>` section per release (add to the top one as things land); release.yml copies that section into the
  draft as "What's new" above the downloads list (this session cannot edit releases: the owner pastes otherwise).
  Next version (owner, 2026-10-05): (1) TexBench matrix without dep (dep = tput within ~5% on both cards, saves
  ~25-30 s; lat stays: 1660 latency ~3x the tput cost for small formats, Intel's format cost is tput only); dep stays
  in OpBench; (2) headings "Cost, many in parallel" / "Cost, one dependent chain" / "Latency, one at a time" instead
  of "Throughput" (the number is a cost, lower is better; CSV codes tput / dep / lat unchanged); (3) background
  shader compiling per section.
  Next version work (owner, 2026-10-05, "time to work on the next version"; CHANGELOG.md ## 0.6.0, bump
  project(VERSION) at release): testers' notes: GPU-Bench.bat is the only batch file (menu: main card, another
  card picked from OpBench --list, every card, one program, open Reports, open README.html); the programs write
  to Reports\ (benchkit reportsDir; dumps Reports\Shaders\<Program>\), the menu zips Reports\*.* (files only)
  into GPU-Bench-Reports.zip with PowerShell Compress-Archive after every run; docs as HTML (owner: a hub in the
  main folder, the rest in Docs\): tools/windows/docs/README.html -> zip root, OpBench / TexBench / ShaderInfo
  .html + style.css -> Docs\ (the txt READMEs / TESTS and measure-*.bat / shader-info.bat are gone); beep (raw
  BEL byte in the .bat) before the final pause; the programs flush console input at exit (keys typed during a
  run made choice beep afterwards). TexBench matrix without dep (runsIn), headings "Cost, many in parallel" /
  "Cost, one dependent chain" / "Latency, one at a time". Background compiling: benchkit BackgroundJobs (Win32
  worker thread below normal priority; fail() on it throws via gWorker and the main thread reports the error at
  wait()), OpBench one job per section (Group), TexBench one per test, in measuring order; CompileCounter
  removed. sopt-menu.bat (owner: a menu helps users; sopt and sopt-fx have
  many options): folder / file dialogs (PowerShell WinForms, typed path as fallback), time 5 / 20 / 60 s, cost
  model by family, start, --list quick look, open results, value ranges (sopt-facts.txt next to the menu, used
  via --facts once it exists); settings in sopt-menu.ini; in the sopt release zip and CI artifact sopt-windows.
  Checked under Wine (cmd: the menu's run / zip / beep paths, sopt-menu look + start + settings round trip;
  OpBench / TexBench with background compiling; lavapipe too slow for TexBench texture tests past 60 s).
  Owner (2026-10-05, not now): prune sopt / sopt-fx options some day ("lets discuss this one day"). Not
  decided: AMD driver ISA (ShaderInfo on the RX 9070 XT) as a measured vendor in sopt like Intel's counts.
  Testers: Windows Defender quarantined sopt-fx.exe 0.5.0 on the owner's PC (submitted to Microsoft); owner
  will apply for SignPath (steps in docs/signing.md).
  First community 0.5.0 reports (2026-10-05): RX 9070 XT (RDNA 4; docs/opbench/amd-radeon-rx-9070-xt-v5.csv,
  docs/texbench/amd-radeon-rx-9070-xt.csv, docs/shaderinfo/): all tests consensus despite 57% / 97% reference drift;
  = its v1 run within ~5% (MUFU 24.6 vs 26: v1 drift); omod2 / omod4 / omodhalf free, omod8 / 0.25 = control (AMD's
  set, as on RDNA 2); iadd / iand ~8 (2 dual-issue mads), imul 28.5; fp16 50 vs fp32 45 TFLOPS (packed fp16 ~ the
  fp32 dual-issue rate). TexBench (75 s run): 784 GTexels/s, 205 GPixels/s, 655 GB/s; RGBA16F bilinear full rate
  (= RGBA8, NVIDIA half rate), RGBA32F / trilinear half, aniso 16x ~24x; pixel order: 8 x 8 blocks of 64 (wave64
  pixel shaders), the 1024^2 target shaded as four 512^2 quadrants in parallel. ShaderInfo: the AMD Windows driver
  (LLPC 2.0.395) gives VK_AMD_shader_info + executable properties with full RDNA 4 ISA disassembly (VGPRs / SGPRs):
  max(max()) -> v_max3_num_f32, saturate folds into the producing fma's clamp bit, saturate(x) * 2 stays a separate
  v_add (omod applies before clamp, so no omod over a saturate; sopt's amdFolds already excludes Saturate from
  takesOmod), GLSL sign -> 2 x (v_cmp + v_cndmask), integer mul + add -> v_mad_co_u64_u32; VK_AMD_gpa_interface yes.
  RTX 4060 Ti (Ada, driver 32.0.16.1656; docs/opbench/nvidia-rtx-4060-ti.csv, docs/texbench/): ShaderInfo statistics
  only, like the GTX 1660; OpBench = RTX 4070 b within 0.05 on every shared test (nvidia-ampere holds), drift 3-15%,
  all consensus; iadd 0.9 / iand 2.1 / imul 1.4, f16round 5.2; TexBench 77 s, 381 GTexels/s, 124 GPixels/s, 281 GB/s,
  RGBA16F / RGBA32F / trilinear half rate (AMD RDNA 4: RGBA16F full); pixel order 4 x 8 warp blocks like Turing.
  GTX 1050 (GP107, driver 32.0.15.7652; docs/opbench/nvidia-gtx-1050.csv, docs/texbench/): = GTX 1060 / GT 1030 on every
  tput test within 0.2 (third Pascal card: nvidia-pascal holds); no 16-bit min precision reported; TexBench 356 s, 69
  GTexels/s, 27 GPixels/s, 61 GB/s, RGBA16F / RGBA32F / trilinear ~2.7x RGBA8; pixel order 4 x 8 warp blocks.
  Vega 8 (Raven Ridge, GCN5, 0x15DD, driver 27.20.22002.57; amd-radeon-vega-8-raven.csv): = Renoir within ~1 unit
  (transcendentals 7-8 vs 8.5; tput drift 99%, all consensus): amd-gcn5 holds; mad16 -2.7 (packed fp16, 2x). TexBench:
  RGBA16F bilinear ~5x RGBA8 and RGBA32F ~13x (GCN filters wide formats slowly; RDNA 4 RGBA16F full rate); pixel order
  8 x 8 (wave64), quadrants like RDNA 4. Score caveat (both GCN APUs): fp32 0.365 TFLOPS vs ~1.1 spec, because the
  reference mad with two scalar constants is 2 instructions on GCN (an extra v_mov); fp16 1.1 is the real rate. Fix
  (e.g. a score from a mad with one constant) needs the owner's go.
  GTX 1660 Ti (TU116, driver 32.0.16.1714; docs/opbench/nvidia-gtx-1660-ti-v5.csv, texbench, shaderinfo): OpBench 0.5.0 =
  the owner's GTX 1660 v6 within 0.8 on every simple test (long composites like udiv / matmul4 / refract 2-10% lower),
  all consensus at 37% drift: nvidia-turing holds; fp32 4.96 / fp16 4.94 TFLOPS; TexBench 259 s, 189 GTexels/s, 68
  GPixels/s, 244 GB/s (GDDR6; the 1660's GDDR5 154); ShaderInfo statistics only; pixel order 4 x 8 warp blocks.
  fp32 score test (owner's go, 2026-10-05, for 0.6.0): OpBench `fma1` = mad(x, x, c.x) (one constant; x converges to
  -0.37); score fp32 = the faster of the reference and fma1 (fp16 / rcp stay relative to the reference). Lavapipe
  under Wine shows fma1 absurdly slow next to an absurdly fast reference (its timings are meaningless); real cards to
  confirm (GCN should show fma1 ~2, NVIDIA ~4).
  OpBench first compile batch (owner, 2026-10-05: sources are already written / compiled per section; make the first
  batch small): job 0 = the reference mad alone, so the warm-up starts at once and section 1 compiles during it.
  RTX 3050 Laptop (0x25A2, driver 32.0.16.1088; docs/opbench|texbench|shaderinfo/nvidia-rtx-3050-laptop.*): unreliable
  like the other laptops (drift 160-240%; add 6.0, sub readings 4.2-7.5, min 9.8, 5 tests without consensus), only the
  MUFU ops match Ampere (rcp 23.5); TexBench 479 s, pixel order 4 x 8 warp blocks; ShaderInfo statistics only. Its
  Iris Xe (Gen12 / Xe-LP, driver 101.7084, docs/shaderinfo/intel-iris-xe.txt; OpBench / TexBench not run): Instruction
  Count (57 / 74) but no Cycle Count (the UHD 630's driver gives one), 181 performance query counters.
  Names (owner, 2026-10-05): the benchmark suite GPU-Bench is now GPU Blueprint (GPU-Blueprint.bat,
  GPU-Blueprint-<v>.zip, GPU-Blueprint-Reports.zip; OpBench / TexBench / ShaderInfo keep their names); sopt is now
  SweetOpt (owner: one name, "the super sweet shader optimizer" as the tagline): title boxes, --version ("sopt-fx
  (SweetOpt) <v>"), SweetOpt.bat / SweetOpt.ini (was sopt-menu), SweetOpt-<v>-windows-x64.zip / -linux-x64.tar.gz, docs,
  version resources (ProductName per target: SweetOpt / GPU Blueprint), release titles "SweetOpt <v>" (owner, from 0.6.0). Kept on purpose: program names sopt / sopt-fx,
  SOPT_* switches, output files (sopt-out, sopt-report.md, sopt-facts.txt, sopt-found.txt), the repo name, CI artifact
  names. GPU Blueprint menu (owner): key 1 = every card, 2 main, 3 another; after a run it offers to send the reports
  (Y opens the upload page); key 9 blinks (ESC[5m) while the zip has not been sent (hidden marker Reports\.sent, made
  when the page is opened, deleted by the next run).
  Reports zip name (owner, 2026-10-05: after the cards, "less verbose"): bin\zip-reports.ps1 makes Reports-<models>.zip
  from the report file names without brand words (GTX-1660, UHD-630, Iris-Xe, RX-9070-XT, RTX-3050-Laptop; all brand
  words -> AMD-Radeon), several cards joined by '+', one zip only (older Reports*.zip removed); the menu finds it with
  `for %%z in (Reports*.zip)` (Wine's cmd does not expand a quoted wildcard). Dropbox prefixes the uploader name.
  Web page (owner, 2026-10-05: the rounded cost model numbers online for developers, the pixel order pictures, no personal
  data): `sopt --cost-models-json` (src/cli/main.cpp: the OpBench models + rdna3, quarter units, flags contraction /
  output modifier / max3 / minmax, vector helpers at float3), tools/site/build.py (cards per model from docs/opbench
  report headers: NAME_BY_FILE / NAME_BY_DEVICE fixes, MODEL_RULES regexes, Microsoft WARP skipped; pictures from
  docs/texbench/*-order*.png), site/ (architecture chips, bars per op group in fma units
  with modifiers shown as free, one-operation comparison, card table, picture gallery; light / dark). .github/workflows/
  pages.yml builds it on GitHub (PRs: build only; main: deploy to GitHub Pages) with the PNGs as they are. PNG optimization
  (owner, 2026-10-05: it held up the release, 20+ min; optimize in the background, never twice, ECT, file and image
  fingerprints): optimize-pngs.yml (push of docs/texbench/*.png to main, weekly, manual) runs tools/site/optimize_pngs.py:
  docs/texbench/png-optimized.txt lists <git blob id> <SHA-256 of the RGBA pixels + size> <name>; a file whose blob is
  listed is done; one showing an image already optimized gets that file back from git history (fetch-depth 0); the rest
  go through ECT (v0.9.5, built and cached on the runner, ECT_LEVEL in the workflow, provisionally 5); every result must
  keep the original's pixels (Pillow), else the original stays. Commits to main as github-actions[bot] about every 10 min
  and at the end, then starts pages.yml (GITHUB_TOKEN pushes start no workflows, so no loop). Benchmark on the 18 order
  PNGs (476 KB, 4 threads): oxipng -o 2 21.9% 4.6 s, -o 4 26.6% 11 s, -o 6 / max 26.9% 23 s, -o 2 --zopfli 27.9% 166 s;
  zopflipng -m 26.8% 305 s; optipng -o7 17.7% 83 s; ECT -3 24.2% 7 s, -4 27.9% 10 s, -5 28.1% 14 s, -6 28.2% 22 s, -8
  28.3% 76 s, -9 29.1% 109 s, -9 --allfilters 30.4% 1800 s. The owner's css-ig.net PNG benchmark (pingo's author, 1354
  files): oxipng -ao4 ~99% of -Zao6 at 7% of the time; pingo -s4 -l best overall (Windows); ECT best on gradients /
  screenshots, poor on palettes (not our case); zopflipng slowest and behind. Owner's one-time setup: Settings > Pages > Source: GitHub Actions (the user site
  CeeJayDK.github.io has the ceejay.dk domain, so this repo's site is ceejay.dk/sopt/).
  Site pages (owner, 2026-10-05: every DX11 architecture with the missing ones greyed, a TexBench page, a SweetOpt page
  and a library page, subdirectories): site/index.html (SweetOpt, sign() bars per model), library/ (`sopt --library-json`:
  rules with [lhs, rhs] dagCost per published model; build.py adds sections / comments from library/rewrites.txt),
  gpu-blueprint/ (tools/site/architectures.json: every DX11 architecture per vendor, model or null = wanted; coverage
  grid), gpu-blueprint/texbench/ (data/texbench.json from the newest docs/texbench CSV per card with order rows; matrix
  heat table, section bars, order picture gallery). Shared common.js (header / nav / footer, data loading) and style.css
  in the ceejay.dk style (dark grid, JetBrains Mono / Inter, cyan / amber). Order pictures of 8 cards recovered from the
  session's chat images (all taken after the order-test fix). build.py <models.json> <library.json> <out>.
  Download layout (owner, 2026-10-05: "only the menu and the readme start page" in the main folder):
  tools/windows/stage.ps1 stages SweetOpt\ / GPU-Blueprint\ / tools\ for CI (artifacts SweetOpt-windows,
  GPU-Blueprint, sopt-windows-tools) and release.yml (zips; Linux tarball the same: README.html, bin/, Docs/):
  launcher + README.html, programs in bin\, Docs\ (pages, style.css, LICENSE.txt). SweetOpt's guide is
  docs/sweetopt/README.html (QUICKSTART.txt removed), the bench tools' docs/Tools.html; the tools zip no longer
  carries GPU Blueprint. benchkit reportsDir steps out of a folder named bin (Reports\ next to the batch file);
  run-bench.ps1 in bin\ uses the parent for results / run / package / ReShade setup; SweetOpt.ini in bin\.
  Signing config (docs/signing.md) uses bin/ paths.
  First upload (owner, 2026-10-05, Intel NUC Iris 540, OpBench / TexBench / ShaderInfo with the 0.6.0 build; docs/opbench/
  intel-iris-540-v6.csv, docs/texbench/intel-iris-540.csv, docs/shaderinfo/intel-iris-540.txt): file name "<uploader name> -
  GPU-Blueprint-Reports.zip"; the cloud container cannot download it (*.dropboxusercontent.com denied by the network policy),
  but the Dropbox connector's fetch returns the zip's text files concatenated, each after a line with its file name (PNGs
  only as names): enough for the CSVs / txt. OpBench = the v1 Iris 540 run within 0.9 (add 7.96, rcp 16.1, sign 22.3 units
  incl. the base), all consensus; fma1 = mad (4.0, one constant costs nothing extra on Intel); TexBench 412 s, 10.7
  GTexels/s, 6.8 GPixels/s, 22.8 GB/s, pixel order 4 x 4 (SIMD16) like the UHD 630. Report uploads (owner: Dropbox, a
  separate service from his Google Drive): file request "GPU Blueprint reports" (id jmwykzlbulwo8ltkyule,
  https://www.dropbox.com/request/jmwykzlbulwo8ltkyule) into /Uploads/GPU Blueprint (one /Uploads/<project> folder per
  project); GPU-Blueprint.bat key 9 (only when picked, asks first) opens the page and shows the zip in Explorer.
  Scheduled task "GPU Blueprint report intake" (trig_01RggLdp3vQTNdxhpVXZhXFa, every 6 h, fires into this session: a
  fresh-session routine created from here gets no connectors / repo) downloads, checks and saves reports, then deletes
  everything in that folder. Owner allowed *.dropboxusercontent.com in the environment's network settings (2026-10-05):
  download_link + curl works (tested), whole zips incl. PNGs; Dropbox fetch stays the fallback.
  OpBench / TexBench 0.5.0 batch (owner sent the CSVs in chat, 2026-10-05; no PNGs): all tests consensus in every report.
  HD Graphics 4600 (Haswell, Gen7.5, 0x0416, driver 20.19.15.5171; docs/opbench|texbench/intel-hd-graphics-4600.csv): unlike Gen9
  the math unit is cheap (rcp / rsqrt / sqrt / exp2 / log2 / sin / cos / log / div ~3.4-3.6 in tput, dep and lat alike = one op;
  exp 6.8, pow 11.5), min / max / step 6.7-7.4, clamp 11.7, compare + select 7.3, lerp 6.9, sign 14.7, integer ops half rate
  (iadd 6.5, imul 23), no omod, no max3 (5.0); new cost model `intel-gen7.5` (kIntelGen75, search order, SweetOpt.bat key J;
  one card). TexBench: 9.1 GTexels/s, 2.3 GPixels/s, 23.6 GB/s; RGBA16F bilinear and trilinear = RGBA8 bilinear (~38), RGBA32F
  467 (12x), aniso 16x 957; pixel order 4 x 4 (SIMD16). Raphael iGPU (Ryzen 7000, 0x164E, "AMD Radeon(TM) Graphics", driver
  32.0.21043.10005; amd-radeon-raphael.csv) = RX 6950 XT / 680M within ~10% (one VALU op 2.72 vs 2.97, max3 1, omod2 / 4 free,
  omod8 = control, mad16 -2.5): fourth RDNA 2 device, amd-rdna2 unchanged; TexBench 8 x 8 (wave64) pixel blocks. GTX 860M and
  Quadro M5000M 0.5.0 (nvidia-gtx-860m-v5.csv, nvidia-quadro-m5000m-v5.csv) = their 0.4.0 runs within 0.05 (the 860M's sqrt
  still 24, same driver); RTX 2060 0.5.0 (nvidia-rtx-2060-v5.csv) = its v4 stock run / GTX 1660 (iand 1.06, driver 32.0.16.2002);
  RTX 4090 Laptop 0.5.0 (nvidia-rtx-4090-laptop-v5.csv, drift 168%, all consensus) = Ampere / Ada within ~3%. TexBench of the
  four NVIDIA cards: 4 x 8 warp blocks; RGBA16F / RGBA32F / trilinear ~2.7x RGBA8 bilinear; the 4090 Laptop's scores (108
  GTexels/s, 46 GB/s) are throttled (laptop power, 140% drift, 399 s run), not the card's real rates. Site: NAME_BY_DEVICE
  0x164E, MODEL_RULES Raphael -> amd-rdna2, HD Graphics 42xx-46xx / Iris 5100 / 5200 -> intel-gen7.5.
  TexBench findings (owner, 2026-10-05: "do this, not that" conclusions, universal and per family, in the repo and on
  the website; specific tests to verify them): docs/texbench/FINDINGS.md (the website's TexBench page renders it:
  build.py markdown_html -> data/texbench-findings.html). From 15 cards: one bilinear read for a 2 x 2 average (= one point
  read up to 32-bit texels; GCN 5 and RDNA 2 RGBA32F, GCN 5 RGBA16F: 4 reads win); Load cheaper than Sample on RDNA and Ada /
  Ampere for <= 32-bit texels but slower for 64 / 128-bit on Ampere / Ada (the ReShade copy Load patch: biggest win RDNA and
  RTX 30 / 40 with 8 / 10-bit back buffers, neutral elsewhere, maybe a loss with scRGB on RTX 30 / 40); 3 gathers beat 4 reads
  for RGBA8 RGB on Maxwell-Turing / Intel / GCN, not on RDNA / Ada, never for 64-bit (except HD 4600); 3D LUT >= 2D slices;
  stencil / tile discard halve a heavy pass, per-pixel discard saves nothing; ddx_fine half the cost of ddx on NVIDIA; clears
  free; Intel Gen9 filters sRGB / RGB10A2 / RG11B10F at ~1/3 rate. Test fixes for 0.6.0 (owner's go): blend source noise
  shifted + swizzled (restore pass and blended pass wrote the same noise: lerp / min blend measured free on the GTX 1660);
  "Trilinear vs anisotropic 2x" on the same SampleGrad footprints (1:1 at level 0.5, 2:1; the matrix's aniso columns use 16:1,
  a smaller mip); "Cache use, pixel shader" (ps spread N, Test::psPixel: P = the pixel's own texel); "Do this, not that: 2 x 2
  texels" (avg: 1 bilinear / 4 Load / 4 point / 3 gathers; each (max): 4 Load / 4 point / 3 gathers; RGBA8 / RGBA16F /
  RGBA32F; Test::skipDep); "Copy and downsample passes" (copy Sample / Load, half bilinear / 4 Load; RGBA8 / RGB10A2 / RGBA16F
  / RGBA32F; kPassCopySample .. kPassDownLoad, printPass per section). Website redesign (owner: readability, colors, the grid
  background distracts): left to another agent.
  First 0.6.0 TexBench runs (owner, 2026-10-05, GTX 1660 driver 32.0.16.1714 + UHD 630 31.0.101.2141; build of 988bdb3,
  headers still say 0.5.0; docs/texbench/*-v8.csv, docs/opbench/*-v7.csv, docs/shaderinfo/*-2.txt): every new test ran, all
  consensus. Measured: 2 x 2 average 1 bilinear 2-6x cheaper than 4 Loads (1660 RGBA8 11.4 vs 57.5) in every format, 3
  gathers in between; 2 x 2 each (max): 3 gathers 2x faster than 4 reads for RGBA8, still ahead for RGBA16F / RGBA32F (the
  single-read estimate said 4 reads for 64-bit: several reads do not add up, only side-by-side tests decide); point = Load;
  trilinear = aniso 2x on round footprints, aniso 2x ~2x (RGBA16F 1660 3.7x) on 2:1 footprints (the old "same cost" was the
  16:1 test's smaller mip); ps spread = compute spread within ~10% (knee 8-16 texels on both); copy passes Sample = Load on
  the 1660, UHD 630 RGBA16F Load 11% slower; half-size downsample passes bilinear = 4 Loads (memory bound); blend fix
  confirmed (lerp / min now 0.41 ms like add, plain 0.32), blend state 2-3% faster than the shader on the 1660 except RGBA32F
  (~10% slower), UHD 630 +-10%. OpBench fma1 = mad on both (4.02 / 3.98). FINDINGS.md updated (measured vs *estimated*).
  Release build check (owner, 2026-10-05, 0.6.0 from main; docs/opbench/*-v8.csv, docs/texbench/*-v9.csv, docs/shaderinfo/*-3.txt):
  headers say 0.6.0, all tests consensus; UHD 630 = the previous run within 10% on every test, GTX 1660 too except 15 of 993
  TexBench tests at 10-20% (71% reference drift); findings unchanged.
  0.6.0 released 2026-10-05 (PR #15 merged, tag v0.6.0, title renamed to SweetOpt by the owner). Next test build: 0.6.1.
  Iris 540 with the 0.6.0 release (owner's NUC, driver 31.0.101.2121; docs/opbench/intel-iris-540-v7.csv,
  docs/texbench/intel-iris-540-v2.csv + PNGs, docs/shaderinfo/intel-iris-540-2.txt = the earlier report): OpBench = its
  first 0.6.0 run within 10% except noise-level tests (omod half / 0.25 1.8 -> 0.4, transpose, barriers), all consensus,
  drift 13-26%; TexBench 348 s, 10.7 GTexels/s, 6.7 GPixels/s, 22.8 GB/s, 2 tests without consensus (copy Sample RGBA8,
  blend plain: readings falling as the GPU warmed). New tests = UHD 630 within ~2% (2 x 2 texels, trilinear vs aniso,
  ps spread): Gen9 / Gen9.5 behave alike. Passes 1.5-2.5x slower than the UHD 630 (memory), and there half-size
  downsampling by bilinear beats 4 Loads (RGBA8 1.44 vs 1.67 ms, RGB10A2 1.37 vs 1.87); FINDINGS.md updated.
  RTX 5080 (Blackwell, 0x2C02, driver 32.0.16.1714 / 617.14; docs/opbench/nvidia-rtx-5080-v6.csv, docs/texbench/nvidia-rtx-5080.csv
  + PNGs, docs/shaderinfo/nvidia-rtx-5080.txt): first Blackwell report with OpBench 0.6.0 / TexBench. OpBench = the v1 5080
  runs within ~1 unit (add 3.5, min 3.4, clamp 7.9, select 8.2, MUFU / floor 22.5-24.4, sign 17.9, pow 51), all consensus
  at 55% drift; nvidia-blackwell holds. Integer (first data; the model's integer costs were Ampere's): iadd 0.2, iand 0.7,
  imul 0.7, ishr 6.8, utof / itof 6.8, ftou 14.7 = the RTX 4060 Ti's: the Ampere values fit. fma1 3.6, mad16 -0.4 (fp16 =
  fp32), signmad 7.2 / signsel2 3.0 vs sign 17.9; fp32 58 TFLOPS. TexBench 259 s, 972 GTexels/s, 327 GPixels/s, 843 GB/s; all
  consensus. New: in compute (dependent reads) RGBA8 point 21, Load 51, bilinear 76 units (point = bilinear on every other
  card; the pixel shader's Sample point = bilinear here too); 2 x 2 each: 4 Loads beat 3 gathers for RGBA8 / RGBA16F (141 vs
  187, 207 vs 351), gathers win RGBA32F (352 vs 680), 4 points slowest; 2 x 2 average: 1 bilinear 73 vs 4 Loads 141; trilinear =
  aniso 2x round, aniso 2x 2:1 2.2x; ddx_fine 24 vs ddx 52; copy Sample = Load; blend state RGBA8 add 25% faster, RGBA32F 20%
  slower; LUT 64: 3D 8% faster; stencil / tile discard halve the heavy pass. Pixel order 4 x 8 warp blocks. ShaderInfo statistics
  only (like every NVIDIA). FINDINGS.md updated (Blackwell rows; gathers are not the 2 x 2 answer there).
  Iris Xe (Gen12 / Xe-LP, 0x9A49, driver 32.0.101.7084; OpBench / TexBench 0.5.0 sent by the owner in chat 2026-10-06,
  docs/opbench/intel-iris-xe.csv, docs/texbench/intel-iris-xe.csv; no PNGs): drift ~8%, all tests consensus in both. OpBench:
  Gen9-like for most simple ops (add / min / max / floor / round / frac 3.6-4, clamp / select / lerp 7.6, max3 / minmax
  +3.6, iadd / iand / utof / ftou ~4, imul 7.9, mad16 -1.8 = fp16 2x, fp32 1.84 / fp16 3.42 TFLOPS) but its own in 33 of
  156 tests vs the intel-gen9 family table: math unit 10.7 for all of rcp ... cos and exp / log (Gen9 12.2, exp 14.7: the
  scale mul hides), step 7.2 (Gen9 4.2), sign 17.6 (14.5), dot3 / dot4 19.4 / 25.1 (14.4 / 18.2), normalize 21.6 (28.4),
  ldexp 7.5 (14.5), f16round 4.3 (16.6), irot 11.4 (18); compute very different (groupshared reads / writes / barriers
  cheaper, groupshared atomics 18 vs 27, one address 455 vs 250, local array write 16500 vs 116: spills). The family
  rules have no Gen12 entry (no "usually" marks for it). TexBench (139 s; 56.0 GTexels/s, 25.3 GPixels/s, 26.6 GB/s):
  sRGB / RGB10A2 / RG11B10F filter at full rate (Gen9 1/3), dependent Load ~1.7x a point sample (RGBA8 Load 17 vs point 10
  fma units; Gen9 equal), 16 / 32-bit float aniso 2x Gen9's relative cost, ddx / ddy cheaper (3.5), cache knee 4 MB
  (L3) then DRAM; copy passes Sample = Load (memory bound); pixel order 4 x 4 blocks (SIMD16) like Gen9.
  RX 7900 GRE (RDNA 3, Navi 31, 0x744C, driver 32.0.32015.2008 / LLPC 2.0.406; owner sent the reports zip in chat 2026-10-06;
  docs/opbench|texbench|shaderinfo/amd-radeon-rx-7900-gre.*, order PNGs; the same zip had a ShaderInfo report of a Raphael
  iGPU (0x164E, "AMD proprietary shader compiler" 2.0.353): docs/shaderinfo/amd-radeon-raphael.txt): first RDNA 3 measured
  with OpBench (the rdna3 model is from RGA). OpBench 0.6.0, drift 21 / 39 / 12%, all consensus: = the RX 9070 XT (RDNA 4,
  amd-rdna4) within ~10% on nearly every tput test (dual-issue fma base: add 3.7, min / max 4.7, floor / ceil / round / frac
  7.8, clamp 7.8, select 10.9, step 12, lerp 9.6, MUFU 26.8-28.6, pow 57, sign 35.5 vs signmad 7.3, imul 29, iadd / ishr /
  utof ~7.2, popc free); omod2 / omodhalf / omod4 free (-0.1), omod8 = control 2.4; max3 / minmax +3; fp32 51.4 / fp16 45.2
  TFLOPS (min16float no faster). So in measured units the rdna3 model (VALU 4, MUFU 16, floor 4, step 8, select 4) is off;
  amd-rdna4's row fits it. ShaderInfo: full RDNA 3 ISA (v_max3_f32, saturate as the fma clamp bit, GLSL sign = 2 x v_cmp +
  v_cndmask, v_mad_u64_u32 for integer mul + add). TexBench 0.6.0 (86 s; 693 GTexels/s, 205 GPixels/s, 814 GB/s; 3 random
  store tests without consensus, drift 70%): RGBA8 Load 9.0 vs point 30 fma units (Load much cheaper, as on RDNA 2 / 4),
  RGBA16F bilinear 30 (~RGBA8 25), pixel order 8 x 8 blocks of 64 (wave64) like RDNA 4; 99 of 304 tput tests differ > 30%
  from the 9070 XT (memory / caches).
  Owner's go (2026-10-06, "update rdna3 too"): `rdna3` = the RX 7900 GRE's OpBench costs (kRdna3, dual-issue units like
  amd-rdna4: VALU 4, floor 8, MUFU 27, div 27 (measured c / x 25.8: the mul hides under the rcp), step 12, select 5, sign
  36, pow 57, imul 29; amd folds / max3 / minmax kept); the old RGA-based row stays as `rdna3-rga` (mechanics tests use
  it). Bench (time 30, before = old rdna3; costs in new units, planted problems differ since they are generated per
  model): examples all found except depth_reversed (goal 32 = 1000 / mad(t, 998001, 999) - c, best 35 even in 120 s and
  with any order model; old model 24 < goal 25): the inner fit emits p * rcp(v + c) + q (35), not the div form whose mul
  and add fold (32); rsqrt first hit 2.2 -> 23.5 s, step_lerp / length_squared faster; planted 0 not recovered.
  Div form (owner's go 2026-10-06; SearchConfig::divForm, default, `--no-div-form`): inner rcp fits also emitted as
  p / (v + c) (+ q), cost add + div (+ fusedAdd). Bench (time 30, on vs off): depth_reversed 35 -> 32 (goal reached
  again), rational 35 -> 32, everything else and all first hits the same; planted identical.
  IEEE 754 / NaN (owner, 2026-10-06; tools/reshade/sopt_IEEE754.fx from gen_ieee754.py, 62 tests x Folded / Literal /
  Run time, built-in DejaVu Sans Mono bitmap font, fits 1920x1080 at scale 2; findings tools/reshade/IEEE754.md): ReShade
  6.8.0 SPIR-V writes float != and float -> bool as OpFOrdNotEqual (effect_codegen_spirv.cpp 2195 / 1723: false for NaN;
  fix OpFUnordNotEqual); HLSL / GLSL write infinity literals with swapped signs (effect_codegen_hlsl.cpp 626,
  effect_codegen_glsl.cpp 536; shown by the Wine D3D11 and GL runs); SM3 rejects NaN / inf literals; FMin / FMax /
  FClamp / Round on Vulkan leave D3D's NaN / tie rules to the driver. fxc -O3 without D3DCOMPILE_IEEE_STRICTNESS
  (ReShade's flags) assumes inputs are never NaN / inf: isnan(x) and x != x on cbuffer / texture values -> false, x / x
  -> 1, x - x -> 0, isnan(inf - inf) / rsqrt(0) == inf -> false; precise keeps the checks; the strictness flag costs
  +5-60% DXBC instructions (SMAA 247 -> 310). My earlier "fxc compiles isnan and x != x alike" held only for computed
  values. Owner (2026-10-06): do not rule out variants because of a ReShade bug: !(a == b) <-> a != b back in the
  library. Signalling NaNs: no use on GPUs (no traps, payloads not preserved); (bool)-NaN = (bool)NaN.
  Intake 2026-10-06 (Dropbox, one zip): RTX 4090 desktop (AD102, 0x2684, driver 32.0.16.1047; docs/opbench|texbench|
  shaderinfo/nvidia-rtx-4090.*, order PNGs): OpBench 0.6.0, drift 28 / 37 / 22%, all consensus; = RTX 4060 Ti on 160 of
  163 tput tests within max(25%, 1.5) (add 3.4, min 4.5, clamp 9.9, select 11, floor 23.6, sign 27.7, pow 48.7, iand 2.1,
  imul 1.3; rcp 21.8 like the 4090 Laptop's 21.9): nvidia-ampere holds, now 5 cards (expected.hpp regenerated); fp32 83.4 /
  fp16 79.0 TFLOPS. TexBench 315 s, 1323 GTexels/s, 409 GPixels/s, 904 GB/s, all consensus; pixel order 4 x 8 warp blocks.
  ShaderInfo statistics only (Register Count / Binary Size), like every NVIDIA. AMD iGPU ShaderInfo (0x13C0, "AMD
  Radeon(TM) Graphics", likely Granite Ridge (Ryzen 9000, RDNA 2); driver 25.11.1, compiler 2.0.353;
  docs/shaderinfo/amd-radeon-granite-ridge.txt): VGPRs / SGPRs and disassembly like the Raphael report; no OpBench.
  Then its OpBench / TexBench 0.6.0 (2026-10-06, driver 32.0.21033.3005; docs/opbench|texbench/amd-radeon-granite-ridge.*,
  order PNGs; the zip's RTX 4090 files were the ones already saved): drift 0.1%, all consensus; = Raphael on all 164 tput tests
  within max(25%, 1.5) (one VALU op 2.98, max3 1.0, omod2 / 4 free, omod8 = control, mad16 -2.45, fma1 3.0 vs mad 4: the second
  constant costs extra on RDNA 2): fifth RDNA 2 device, amd-rdna2 unchanged (site NAME_BY_DEVICE 0x13C0 + MODEL_RULES, expected.hpp
  regenerated); fp32 0.53 / fp16 1.03 TFLOPS. TexBench 139 s, 17.6 GTexels/s, 16.3 GPixels/s, 62.1 GB/s, pixel order 8 x 8 (wave64).
  Intake 2026-10-08 (6 zips, all OpBench / TexBench 0.6.0, every OpBench test consensus except the second RTX 4090): reruns of known
  cards with the 0.6.0 build, each = its earlier report on every tput test within max(25%, 1.5): HD Graphics 4600 (Gen7.5,
  -v6, TexBench 274 s, 9.0 GTexels/s), GTX 860M (Maxwell, sqrt still 24 on driver 32.0.15.8278, TexBench 207 s, 49.7 GTexels/s),
  Quadro M5000M (Maxwell, 158 s, 109 GTexels/s), the Raphael iGPU (0x164E, sold as Radeon 610M; = amd-radeon-raphael, 148 s),
  RTX 4090 Laptop (0x2757, driver 32.0.16.1742, 195% drift yet all consensus, = Ampere / Ada; 338 s, 329 GTexels/s), RTX 2060
  (0x1F15, iand 1.0 on 32.0.16.2002, 183 s, 194 GTexels/s). New: Vega 7 (0x1636 Renoir, driver 31.0.21925.1001; first full
  OpBench of it: = the v1 Renoir run on all 40 shared tests; fma1 2.1 vs mad 4: GCN's constant bus, fp32 1.40 / fp16 2.67
  TFLOPS; TexBench 182 s, 38.5 GTexels/s, 8 x 8 blocks). RX 590 (Polaris 30, GCN 4, 0x67DF, driver 31.0.21925.1001; first GCN 4):
  = Vega 7 (GCN 5) on simple ops (one VALU op 2.1 units, MUFU 8.4, max3 1.2, minmax 2.1, omod2 / 4 free, omod8 = control, signmad
  4.4 vs sign 10.6) but sin / cos 16.9 vs 10.6 and no packed fp16 (mad16 0 vs -2.9; fp16 = fp32), atomics / barriers differ;
  22 of 164 tests off from Vega 7: a GCN 4 model would be amd-gcn5 with sin / cos ~1.6x and fp16 at fp32 cost (owner's go
  needed); fp32 7.03 TFLOPS (spec 7.1); TexBench 128 s, 197 GTexels/s, 49 GPixels/s, 223 GB/s, 8 x 8 blocks. Second RTX 4090
  desktop (0x2684, driver 32.0.16.1664): throttled (420% drift, 11 tests without consensus, fp32 43 of 83 TFLOPS), otherwise =
  the first 4090 (atomics noise only); left out of expected.hpp (gen_expected UNRELIABLE). UHD Graphics 770 (Alder Lake,
  Gen12): ShaderInfo only (docs/shaderinfo/intel-uhd-770.txt). Files: docs/opbench|texbench|shaderinfo, -v6 / -2 names.
  RX Vega 11 (Picasso APU, GCN 5, 0x15D8, driver 31.0.21925.1001 / Vulkan 26.5.2; owner sent the reports in chat 2026-10-08;
  docs/opbench|texbench|shaderinfo/amd-radeon-rx-vega-11-picasso.*, order PNGs): OpBench 0.6.0, drift 60 / 2 / 79%, all 164 tests
  consensus, = Vega 7 Renoir on every tput test within max(25%, 1.5) (one VALU op 2.07, max3 1.1, minmax 2.1, omod2 / 4 free, omod8 =
  control, rcp 8.5, sin / cos / sign 10.6, signmad 4.4, mad16 -2.9, fma1 2.1): amd-gcn5 holds, now 3 cards (expected.hpp
  regenerated; site NAME_BY_DEVICE 0x15D8); fp32 1.91 / fp16 3.68 TFLOPS. TexBench 193 s, drift 581% yet all consensus; 27.7
  GTexels/s, 10.5 GPixels/s, 40.4 GB/s; RGBA8 bilinear 17.7 / Load 15.8 units, RGBA16F 95 (5x), RGBA32F 270 (15x) like Vega 8;
  pixel order 8 x 8 (wave64). ShaderInfo: VK_AMD_shader_info + executable properties (compiler 2.0.279), like the other AMDs.
  Intake 2026-10-08 (Dropbox, one zip, 0.6.0): third RTX 4090 desktop report (0x2684, driver 32.0.16.1656;
  docs/opbench|texbench|shaderinfo/nvidia-rtx-4090-c.*, order PNGs): throttled again (drift 158 / 161 / 153%, fp32 40.1 of 83
  TFLOPS; TexBench 367 s, 466 GTexels/s, 108 GPixels/s, 216 GB/s vs the first 4090's 1323 / 409 / 904), yet 163 of 164 tests
  consensus (modf not) and = the first 4090 on 159 of 164 tput tests within max(25%, 1.5) (only omod2, mad3v, smoothstep and two
  atomics off); left out of expected.hpp (UNRELIABLE); TexBench all 995 rows consensus, pixel order 4 x 8 warp blocks. ShaderInfo
  of a Raphael iGPU (0x164E, driver 23.20.44, compiler 2.0.283, older than the earlier reports' 2.0.353;
  docs/shaderinfo/amd-radeon-raphael-3.txt).
  Intake 2026-10-10 (report-intake Action, 4 uploads, after the Dropbox refresh token was renewed): every OpBench report
  matches its family with nothing differing. RX 9070 XT (driver 32.0.32015.2008, OpBench / TexBench 0.7.0, *-2): fp32 50.6
  TFLOPS vs 45.3 in the 0.5.0 report (+12%, rcp unchanged 3188 vs 3177: likely clock), drift 10 / 11 / 7%; TexBench 82 s,
  789 GTexels/s, 207 GPixels/s, 653 GB/s (= 0.5.0 report), drift 118% (was 97%). UHD 630 (driver 31.0.101.2141), two runs
  (0.6.10 *-2, 0.7.0 *-3): fp32 0.443 / 0.452 TFLOPS (earlier 0.436-0.450), drift 15% / 1%; TexBench 180 / 178 s, 15.5
  GTexels/s, 9.9-10.1 GPixels/s, 29 GB/s. GTX 1660 (driver 32.0.16.1714 / 617.14), two runs (0.6.10 *-2, 0.7.0 *-3):
  fp32 4.57 / 4.55 TFLOPS (= 0.6.0's 4.55), drift high as usual (21-30 / 36 / 57-77%); TexBench 215 / 207 s, 166
  GTexels/s, 64-66 GPixels/s, 156 GB/s. Iris 540 (driver 31.0.101.2121, 0.6.10, *-2): fp32 0.310 TFLOPS (= earlier),
  drift 12 / 12 / 25%; TexBench 356 s, 10.7 / 6.7 / 22.4 (= earlier). ShaderInfo for all four.
  Default cost model nvidia-ampere (owner, 2026-10-10; was rdna3). Analysis: per-op costs (width 1, every model has
  add = 4) of the 12 family models compared as mean |log2(cost ratio)| over the float ops (0 = identical, 1 = 2x apart).
  Clusters: rdna3 ~ rdna4 0.03; ampere ~ blackwell 0.21, ampere ~ rdna3 / rdna4 0.29; rdna2 ~ gen12 0.04 ~ gen9 0.07-0.10,
  gcn5 ~ gen9 0.17; maxwell ~ pascal 0.14; turing and gen7.5 alone (>= 0.53 to all). Share-weighted distance to each
  user's own family (Steam September 2026): ampere 0.276, blackwell 0.300, rdna4 0.437, rdna3 0.449, gcn5 0.556, gen9
  0.646, ..., turing 0.718, gen7.5 1.171 (all ops incl. integer: ampere 0.259 best too). Ampere is the largest group
  (37.6%) and nearest to the second (Blackwell 23.0%). Under ampere the exact add-round frac (library) beats frac
  (24 vs 8 on rdna3): test noise_not_replaced pinned to rdna3.
  Why sub costs 5 on RDNA 3 / 4, add 4 (owner's question, 2026-10-10): OpBench's add / sub steps (mad(x + c.z, ..) /
  mad(c.z - x, ..), 8 chains x 16) compiled with RGA 2.14 vk-offline (LLPC, GLSL, gfx1100): identical code, v_add_f32_e32
  v, s, v and v_sub_f32_e32 v, s, v (VOP2, 32-bit), no VOPD (v_dual_*) in either, so not the instruction itself. fxc
  (cs_5_0) writes the sub as `add r, -r, cb` (DXBC has no sub). Likely cause, unverified (RGA's dx11 mode needs an AMD
  driver): AMD's DX11 compiler keeps the neg as a source modifier, v_add_f32_e64 (VOP3, 64-bit), which cannot dual-issue
  and doubles the code size. The ops.cpp comment "cannot dual-issue" is the measurement's reading, not proven per op.
  trunc: OpBench measures it (Rounding and sign) at floor's cost on every card (RDNA 3 11.9 vs floor 11.8 with the mad,
  GTX 1660 16.07 = 16.07, RTX 4090 27.6 = 27.6, UHD 630 7.96 vs 7.98), but sopt's IR has no Trunc op: not in the cost
  models, the site or the search.
  trunc (owner's go, 2026-10-10): Op::Trunc after Ceil (exact, Call, not enumerated unless in the target), cost = floor's
  in every model (OpBench: equal on every card), eval / exact (piecewise constant) / V3 stepOp / omod / PTX cvt.rzi /
  --cost-models-json / site group "Rounding and sign". OpBench parallel issue (owner's go, 2026-10-10): Test::chains
  (throughput run's chains per thread; ilp1..ilp6 = mad with 1..6 chains, Cost per fma: flat on scalar GPUs, higher with
  few chains on VLIW) and Test::pairCount (the last N chains run pairStep: fma4+rcp = 4 fma + 1 rcp, one VLIW5 bundle);
  the summary compares n fma + m X with them one after the other ((n + m) / m chain steps vs 4 n / m + X alone; the
  1:1 pairs read as before). GTX 1660 (Turing, scalar): ilp1..6 4.0 (ilp2 4.7, once), fma4+rcp 21.3 = 67% of 31.5.
  More intrinsics (owner's go, 2026-10-10; 75 effects in "Reshade test": all() blocked 46 statements, mul 18, fwidth 8,
  float % 7, asin / acos 4): sugar expansions in expr.cpp buildSugarCall as fxc (cs/ps_5_0) writes them, constants read
  as hex from D3DDisassemble: acos = A&S 4.4.45 (|x| -0.0187293, 0.0742610, -0.2121144, 1.5707288; p * sqrt(1 - |x|) +
  (x < -x ? pi - 2 p s : 0)), asin = pi/2 - acos; x % y = s = (x y >= -(x y)) ? y : -y, frac(rcp(s) x) s; all / any =
  component != 0 joined by && / ||; per component where a compare / select is involved (compares are scalar).
  Frontend: % and %= (assignmentOp), all / any of a float vector (through the parser's cast to boolN) or of a vector
  comparison (per component), a bool cast to float = select(b, 1, 0). Regions 1055 -> 1097; left: mul, fwidth.
  ReShade 6.8.0 intrinsics (104, effect_symbol_table_intrinsics.inl) = REFERENCE.md's list except ddx_coarse / ddx_fine /
  ddy_coarse / ddy_fine (in the source, not documented). Not in ReShade but in HLSL: fmod (the % operator does it),
  isfinite, clip; in GLSL: mod (floor-based), fma, asinh / acosh / atanh, packUnorm4x8 / unpackUnorm4x8, inverse.
  any() from the zero-comparison trick (owner, 2026-10-10 / 11): library rules for 3 and 4 values (sum / max of abs,
  the trick on two pairs joined by ||, the trick on a max3 of the others; 213 of 213 rules pass). OpBench any3* /
  any4* tests, GTX 1660 (Turing; cost incl. the subs, mad and select around them): any3 || 16.3, abs sum 20.3, max
  18.8; any4 pairs 19.2 (fastest; the model said max3: NVIDIA folds the || into the compare), || 20.2, max3 21.1, abs
  sum 29.5. Verification hole found on the way (any3 for values >= 0 as `-y != x - z ? 1 : z`, wrong where x + y ==
  z): coincidence points in makeRandomPoints; bench identical before / after.
  Library pos(x) (owner, 2026-10-11: one side >= 0 and the other <= 0, abs only where the sign is unknown): pos(x) in
  a replacement is x, -x or abs(x) by the sign of the bound value on the samples (the form is verified afterwards like
  any candidate; -(-x) folds); --check-library tries every sign combination (3^n). The zero-comparison section rewritten
  with it (45 -> 33 rules, covering all sign mixes), plus all() via min (min3 on AMD); 211 rules pass. Rule names:
  `# [name]` at the start of a comment (site column / list; else a short replacement, else op→k).
  Flags (owner's go to try): --library-regroup (chains of || / && / min / max regrouped into pairs before matching:
  the two-value rule then meets both pairs of any(v) of 4) and --fp-coincidence (fingerprint points with every input
  and every pair of inputs at 0). Bench (examples + planted, --time 30): identical best costs and times for both (no
  bench problem has such chains); off by default. The free search reaches cost 8 of 68 for any() of 4 (bank limit):
  depth, not the fingerprints, is what stops it there.
  Fair step costs (owner, 2026-10-11: the site's comparisons and sopt's choices must be fair): `x >= e ? 1.0 : 0.0`
  compiles to what step does (fxc ge + and, AMD v_cmp + v_cndmask, NVIDIA one FSET), so a scalar comparison used only
  by a 1.0 / 0.0 select costs, with the select, exactly step's cost (stepSelectCosts in expr.cpp: comparison
  min(compare, step - 1), select the rest, each >= 1). Before, Ampere charged 2.5 vs step 1.25. Only the step / 1 - step
  rules change; 211 rules pass; bench: all recovered before / after (examples + planted, --time 30). Vector selects keep
  the old cost.
  Reports by the intake action, 2026-10-09 .. 10-11 (OpBench 0.7.0, its own "differs from the family" line):
  RTX 3060 (591.74): Ampere on all math (atomics ~3.9 vs 0.5 and arraywrite differ: memory, not math), backs the
  default model. GTX 1080 (582.28): Pascal exactly (4 cards now). RX 9070 XT, second report (26.9.2, drift 10%): RDNA 4
  exactly. Iris Xe, second report (101.7084, drift 8%): Gen12 exactly (the model had one card). RTX 3090 (610.88, drift
  178%) and RTX 3050 Laptop (617.42, drift 157%): unusable, the 3090 ~30% low across the board (clock, not chip).
  HD Graphics 520 (Gen9, driver 21.20.16.4550 from 2016, drift 3%, real): output modifiers (*2, *4, *0.5 ...) cost 3.2
  instead of ~0.5 (the old driver does not fold them), step 7.6 (4.2), fmod 37 (15.5), atomics ~4x; few players run
  drivers that old, the gen9 model stays. ShaderInfo only: AMD 0x13C0 (Granite Ridge, RDNA 2 iGPU, 26.3.1).
  Drift on the send screen (owner, 2026-10-11): GPU-Blueprint.bat shows each OpBench report's largest reference drift
  (bin\drift-check.ps1) before asking to send; above 50% it asks for a rerun (close programs, plug in, maximum
  performance). The owner's GTX 1660 drifts ~20% even at "Prefer maximum performance", more without it.
  Reports by the intake action, 2026-10-11 .. 10-12 (OpBench 0.7.0): Ryzen 7000 iGPU 0x164E (RDNA 2, 26.5.2, drift
  0.6%) and Ryzen 4000 iGPU 0x1636 (Renoir, GCN 5, 0.1%) match exactly; RTX 4090 Laptop (617.42) and a second RTX 4090
  (616.64) = Ampere/Ada; RTX 2060 (620.02, drift 65%) and RTX 2070 (616.56, drift 176% tput / 359% lat) = Turing in
  every test: high drift does not always spoil a report (the 3090 at 178% was off), so the warning says "may".
  HD 4600 second report (20.19.15.5171) = Gen7.5; GTX 860M / Quadro M5000M second reports = Maxwell with the sqrt split
  (24 / 10) unchanged; UHD 630 (101.2145) = Gen9 on math. ShaderInfo only: UHD 770 (101.6129).
  Intel Arc B580 (Xe2 / Battlemage, 101.8991, drift 4%): new family, 72 of 182 tests > 25% off Gen12. Cost model
  `intel-xe2` (owner, 2026-10-12: one model per family): step 4 (Gen12 7), sign 12 (18), math unit 12 (11), sin / cos
  24.4 (twice Gen12; tan 249, sincos 255: a slow software path), pow 28, a plain mul one op (Gen12: folded, 0), radians
  4 (0.1); integer and / or / xor ~free, shifts / iadd 4.6, imul 9, idiv / udiv half Gen12's, itof 1.7; fp16 no gain
  at all (mad16 / mad16v3 0, add16 = add). site MODEL_RULES "Arc B" / "Arc 130V / 140V", SweetOpt.bat key L,
  HalfCosts no gain. UNRELIABLE in gen_expected.py: nvidia-rtx-3090.csv, nvidia-rtx-3050-laptop-gpu.csv.
  Driver splits (owner, 2026-10-12: what newer drivers improved, narrowed down as reports come in; one family's tests
  split by driver version, memory tests left out, unreliable reports left out):
  - NVIDIA Turing iand: 4.0 on 32.0.15.6614 (566.14, GTX 1660), 1.0-1.1 from 32.0.16.1656 (616.56; RTX 2070, GTX 1660
    / 1660 Ti on 617.14, RTX 2060 on 620.02). First fast driver: between 566.14 and 616.56.
  - Intel Gen9 (HD 520 on 21.20.16.4550, 2016, against Iris 540 / UHD 630 on 31.0.101.2121-2145): output modifiers
    (*2, *4, *0.5 ...) 3.2 -> 0.7, mul 4 -> 0.1 and radians 4 -> 0.1 (folded into the next fma), step 7.6 -> 4.2,
    divxy 25 -> 11, fmod 37 -> 15, modf 11 -> 7.6, imin 7.2 -> 3.6, and fp16 began to pay (mad16v3 0.6 -> -5.2,
    mul16 3.0 -> 0.7). First good driver: between 21.20.16.4550 and 31.0.101.2121.
  - AMD GCN 5: Vega 8 (Raven, 27.20.22002.57) against Vega 11 / Renoir (31.0.21925.1001): mul 1.8 vs -1.5, normalize
    21 vs 11.4, ftoitof 6.1 vs 10. Older Windows driver branch (27.20) slower on mul / normalize; Raven vs Picasso is
    the same GPU, so the driver it is.
  - NVIDIA Maxwell sqrt 24 (GTX 860M, GM107, 32.0.15.8278) vs 10 (Quadro M5000M, GM204, 32.0.15.8194): the newer driver
    is the slow one, so it is the chip (GM107 = first Maxwell), not the driver, unless a GM20x on 8278 says otherwise.
  The compiled code behind a split: only AMD drivers give the ISA (ShaderInfo, VK_AMD_shader_info / pipeline executable
  representations); NVIDIA and Intel on Windows give counts (instructions, basic blocks) only.
  Gen9 vs Gen9.5 on the same driver generation (Iris 540 on 101.2121, UHD 630 on 101.2145): 1 of 182 tests differs
  (transpose, noise). The earlier differences were the driver: intel-gen9 rightly covers both.
  fp16 per family (median, extra cost over the fp32 test; negative = faster): AMD GCN 5 mad16 -2.9 / mad16v3 -8.1, RDNA 2
  -2.5 / -9.9 (packed, 2x), RDNA 4 -0.4 / -1.0 (barely), Intel Gen9 -1.9 / -5.2, Gen12 -1.9 / -6.1, NVIDIA Turing 0 /
  -6.1 (vec3 only; mix16 16 and max16 18 slower), Ampere / Ada -0.3 / -0.4, Blackwell -0.4; no gain: Intel Xe2, Gen7.5,
  NVIDIA Pascal, Maxwell (32-bit min precision on the last three). Transcendentals in fp16 cost the fp32 price
  everywhere (Maxwell sqrt16 = its sqrt).
  GPU Blueprint (owner, 2026-10-12): the clock drift comes last in OpBench and TexBench (printDrift / finishRun in
  benchkit.hpp; green up to 50%, yellow above with "may be less reliable" and what helps), and on the send screen for
  both programs (drift-check.ps1); the progress bar is taken off when the tests are done; every line printed (not the
  bar) is saved as Reports\Results\<report>.txt for the user (print() / saveScreen in benchkit.hpp; the zip takes only
  files directly in Reports\, so it is not sent). TexBench: "tex1D linear" (was bilinear) and "tex3D trilinear" (was
  linear): the same MIN_MAG_LINEAR_MIP_POINT sampler, the GPU blends in as many dimensions as the texture has; the site
  maps the old names (build.py TB_RENAMES). Formats and filtering table colored against its median (green <= 0.6x,
  cyan <= 0.9x, white <= 1.3x, yellow <= 2x, red). GPU-Blueprint.bat: option 1 highlighted ("recommended"), the upload
  page's name and email may be made up (light yellow).
  Site (owner, 2026-10-12): GPU Blueprint page sections "Driver improvements" and "fp16 (min16float)", built from the
  reports by build.py opbench_extras (the same split rule as above; one row per family and older driver; NVIDIA
  drivers shown as 616.56; fp16 = fp32 units / fp16 units for fma, float3 fma, add, rcp, family median of the newest
  report per card; verdict yes / sometimes / a little / no gain / runs as fp32). UNRELIABLE moved to build.py
  (gen_expected.py uses it). Ampere's radians split (RTX 3060 on 591.74 against Ada cards on newer drivers) may be
  the chip, like Maxwell's sqrt.
  OpBench scale tests (owner, 2026-10-13: suspected a bug in the * 0.5 / * 2 / * 4 tests). The omod tests sat after
  rcp (mad(max(rcp(x) * k, c.z), c.x, c.y) over rcpmax): on NVIDIA and Intel the multiply ran beside the quarter-rate
  rcp and hid under it, so even the x3 control measured ~0 (Maxwell - Ampere 0-0.4, Gen9 / Gen12 / Xe2 0.3-0.8; on AMD
  the AMD scales were right, the control too low, 1-3). Also mul (mad(x * c.z, ...)) and radians measure whether the
  driver merges x * uniform into the mad (x * (c.z * c.x)), not a multiply's cost (B580: not merged, 3.9). OpBench
  0.7.3: sqmax = mad(max(x * x, x), c.x, c.y), scaleK = max(x * x * K, x) (K = 2, 0.5, 4, 8, 0.25, 0.125, control 3;
  max with x stops max(k*a, c) = k*max(a, c/k)), mulxx = mad(x * x, ...) (a multiply nothing merges); omod* / rcpmax
  removed (new names: old and new readings do not mix). Owner's PC: GTX 1660 mulxx 4.0, scale3 3.8, scale2 3.8,
  scale4 / 8 / 0.5 / 0.25 / 0.125 0.0 (NVIDIA FMUL .M4 / .M8 / .D2 / .D4 / .D8: free scales on a multiply's result);
  UHD 630 every scale 3.6-3.7 (none free), mulxx 4.0, mul 0.06 (merged). fxc writes every * 2.0 as x + x (add, or dp2
  with a product), so on D3D NVIDIA never gets the free x2 (scale2 = what D3D shaders get; Vulkan / OpenGL keep the
  multiply). sopt's NVIDIA models have no scale folds yet (owner's go needed).
  Reports 2026-10-13 (OpBench 0.7.3): UHD 620 (101.2145, drift 21%), UHD 630 (101.2135, 23%), HD 630 (26.20.100.7986,
  7%) = Gen9; no free scale on Gen9 (scale2 / half / 4 / 3 all 3.0-3.9, mulxx 3.7-4.0, mul ~0: merged). The HD 630's
  2020 driver already has every Gen9 driver improvement: they came between 21.20.16.4550 (2016) and 26.20.100.7986.
  Owner's Tiger Lake UHD Graphics (0x9A78, 32.0.101.7085, drift 9%; OpBench + ShaderInfo, TexBench cut short) = Iris
  Xe in all 174 math tests: Gen12's second card (build.py NAME_BY_DEVICE "Intel UHD Graphics (Tiger Lake)"); no free
  scale either (all 3.9). Bug: OpBench 0.7.3 flagged ilp1-6 as "4.3, usually 0.3": chain tests show their whole cost,
  the family values are over the base; fixed in 0.7.4 (the base's cost is added to the family value before comparing).
  NVIDIA's free scales (owner, 2026-10-13: find sources, test the limits). Not documented by NVIDIA; Mesa's nouveau
  (reverse-engineered) has a 3-bit post-factor on FMUL, 2^-3 .. 2^3: emitPDIV in nv50_ir_emit_gm107.cpp (Maxwell /
  Pascal) and nv50_ir_emit_gv100.cpp (Volta onwards), TargetNVC0::isPostMultiplySupported (powers of two, |e| <= 3),
  ConstantFolding::tryCollapseChainedMULs (only a MUL's result; a negative scale via a negated source), all in
  src/nouveau/codegen (mesa-24.0.0). OpBench 0.7.4 tests the limits: scale16, scale0.0625, scaleneg4 (after x * x),
  fmamax / fmascale4 / fmascale0.25 / fmascale3 (after an fma), addmax / addscale4 / addscale3 (after an add).
  GTX 1660 (drift 35%): x4, x8, x0.5, x0.125 ~0 (x0.25 1.1), x16 / x1/16 3.8, x-4 3.8 (NVIDIA's driver does not use the
  negated source as nouveau would), after an fma x4 1.2 / x0.25 1.5 / control 1.8 (alike: not free), after an add x4
  3.7 / control 3.2 (not free). UHD 630 (drift 1%): every scale 3.6-3.7. To take out once reports confirm per family.
  Open-source driver sources (owner, 2026-10-13: mine them for clues; they say what the hardware can do and what that
  compiler does, OpBench decides for the Windows drivers):
  - NVIDIA, Mesa NAK (src/nouveau/compiler/nak): sm50.rs "SQRT is only on SM52 and later" (MUFU.SQRT): the Maxwell sqrt
    split (860M 24, M5000M 10) is the chip, not the driver. Owner's go: two models, nvidia-maxwell (Maxwell 2, GM20x,
    sqrt 10) and nvidia-maxwell1 (Maxwell 1, GM107 / GM108, sqrt 24 = rsqrt + rcp; Length 28, Distance 32); site
    MODEL_RULES by name (GTX 750 / 8xxM / 9[2-6]0M / MX110 / MX130 / Quadro K620 ... = Maxwell 1), SweetOpt.bat key M.
    MUFU.TANH from SM75 (D3D's tanh is not using it: ~80 on Ampere). sm75 / sm80 / sm120_instr_latencies.rs: latency
    classes "provided by NVIDIA" (Turing, Ampere / Ada, Blackwell): to compare with OpBench's lat. LOP3 (any 3-input
    logic function), IADD3, LEA (shift + add), IMAD.
  - Intel, IGC (github.com/intel/intel-graphics-compiler, the Windows driver's compiler):
    WorkaroundAnalysisPass.cpp puts a range reduction before every sin / cos (compare, 2 selects, mul, ftoi, itof, sub,
    mul) when the driver sets enableRangeReduce (or the EnableTrigFuncRangeReduction key): the likely reason for the
    Arc B580's sin / cos 24.4 (math unit 11.9 + ~12). Platform.hpp: native sin / cos (supportsNativeSinCos) and
    accurate log2 only from Xe3P. Mesa's Intel model (brw_analysis_performance.cpp) costs every math-unit op alike.
  - AMD, Mesa ACO (src/amd/compiler, the compiler on Linux and the Steam Deck): aco_statistics.cpp: RDNA valu 1 cycle,
    transcendentals 1 valu + 4 on the separate trans unit (OpBench's fma+rcp overlap), GCN valu 4, transcendentals and
    conversions 16 (quarter rate); OpBench measures GCN 5 rcp 8.5 and itof 2.1 (half and an eighth of that): to look
    into. aco_opcodes.py: v_bfi_b32 (bit select) on every GCN, v_lshl_add / v_add3 / v_and_or / v_or3 / v_add_lshl
    from GFX9 (Vega), v_xor3 from GFX10 (RDNA); no general 3-input logic op. aco_optimizer.cpp combines into all of
    these, and v_mad_u32_u24.
  - Others (not for ReShade's platforms, comparison only): Mesa freedreno ir3 (Adreno: ir3_delay.c), Asahi (Apple:
    agx_performance.c, Dougall Johnson's applegpu docs), Panfrost (Mali), Imagination (pco).
  OpBench 0.7.4 more tests (owner, 2026-10-13: test everything until we know what we can leave out): scaleneg0.5 /
  scaleneg8, f32tof16 / f16tof32 alone (over bitor), degrees, all3and (all() of any3or), ishl, ineg, iabs, bfe, the
  3-input set over x, x >> 7, x << 11 (xor3, or3, andor, bitsel, maj3, iadd3) and lshladd, addlshl, imad. Owner's PC:
  GTX 1660 (Turing): every negative scale 3.6 (none free, as -4); xor3 / or3 / andor / bitsel / maj3 7.8 / 7.4 / 7.0 /
  8.1 / 9.0 (alike although maj3 is 5 logic ops: LOP3), iadd3 7.7, lshladd 3.7 (LEA), addlshl 6.0 (no add + shift),
  imad 4.2 (IMAD), bfe 7.7 (shift + and, no BFE on Volta+), iabs 4.2, ineg 0.4, ishl 2.1, f32tof16 11.3, f16tof32
  2.3, degrees 0.2 (merged), all3and 12.3. UHD 630 (Gen9.5): integer ops one op each (xor3 14.5 = 4 ops, bitsel
  18.1, maj3 21.7, iadd3 14.4: no add3 / bfn before Xe-HP), bfe 4.9 (BFE), iabs / ineg 3.6, f32tof16 9.1, f16tof32
  5.5. Next (owner wants it, for odd tricks a superoptimizer finds): a cost rule for fused integer ops per vendor
  (NVIDIA: any bitwise tree over <= 3 leaves = 1 op, add of 3 = 1, shift + add = 1, mul + add = 1; AMD from GFX9: the
  ACO list; Intel Xe-HP+: bfn / add3), once reports cover the families.
  sopt knows the merged instructions (owner, 2026-10-13: "make sopt aware of all of these"): ops.hpp fuse bits per
  model (fuseBits, by name like HalfCosts), expr.cpp foldedNodes (was amdFoldedNodes) and the enumerator's folds /
  bitwiseGroupObj: a merged op costs 1 per component like an omod. NVIDIA (Maxwell+): LOP3 groups (an and / or / xor
  tree over <= 3 inputs, an all-ones constant = a not is free), IADD3 (also with subtractions), LEA; IMAD on Turing+;
  BFE on Maxwell / Pascal; the FMUL post-factor (4, 8, 1/2, 1/4, 1/8 after a multiply) up to Ampere (Blackwell until
  a report shows it). AMD: v_bfi everywhere (TeraScale too), v_and_or / v_or3 / v_add3 / v_lshl_add / v_add_lshl /
  v_lshl_or / v_bfe from GCN 5, v_xor3 from RDNA. Intel: bfe on every generation, bfn (= LOP3) and add3 on Xe2. Test
  cost_fused_instructions (incl. x2 / x16 / x-4 / after an add not free, 4 inputs no group, GCN no xor3).
  Nickname nvidia-maxwell -> nvidia-maxwell2 (owner: with a Maxwell 1 the other is Maxwell 2; the old name still
  works). Kepler counts as Maxwell 1 in the Steam shares (no hardware sqrt either).
  StageBench (owner, 2026-10-13: GPU Blueprint is architecture research, so vertex shaders too; a separate tool to
  judge before it joins the menu): sopt_opbench.cpp built with SOPT_STAGEBENCH, the same tests in a pixel shader
  (1024 x 1024 R32F target, one thread per pixel) and a vertex shader (point list, SV_VertexID, drawn off-screen),
  throughput only; without --stage it runs ps, then vs (reports stagebench-ps / -vs-<gpu>.csv, header "# StageBench",
  which the intake does not file). Compute-only tests (groupshared, barriers, atomics) are left out; pixel only: ddx,
  ddy, ddx/ddy_coarse, ddx/ddy_fine, fwidth, clip. "usually" compares with OpBench's compute family values. GTX 1660:
  vertex shader = compute (rcp 12.0, all 6 compared match), pixel shader: ddx / ddy / coarse 23.9 (6 ops), fine 8.0
  (2 ops), add / mad / iadd as compute. In StageBench.exe in the GPU Blueprint bin folder, not in the menu yet.
  Mined tables (owner, 2026-10-15: IGC, NVIDIA's guide, LLVM AMDGPU):
  - IGC visa/LocalScheduler/LatencyTable.{h,cpp}: Xe (Gen12 on) FPU latency 10, math 17, math occupancy 4x a normal op
    (OC_MATH 4 vs OC_OTHERS 1; it runs beside the FPU: OpBench's 2.75-3 ops on Gen12 / Xe2 rather than 4); fp16
    (isFastHFInstruction) twice the rate on Xe and later, Xe2 included, yet the B580 measures no fp16 gain: the D3D
    driver seems to run min16float at 32 bits there. Pre-Xe: math edge latency 22 (fdiv / pow 30), doubled from BDW.
  - NVIDIA CUDA C++ Programming Guide 12.6, "Throughput of Native Arithmetic Instructions" (per clock per SM;
    5.x / 6.1 / 7.5 / 8.6 / 8.9): fp32 128 / 128 / 64 / 128 / 128, special functions 32 / 32 / 16 / 16 / 16, int add 128 /
    128 / 64 / 64 / 64, int mul multi / multi / 64 / 64 / 64, shift and compare / min / max 64, logic 128 / 128 / 64 / 64 /
    64, bit reverse 64 / 64 / 16 / 16 / 16, BFE 64 / 64 / multi / multi / 64 (Ada has it again: nvidia-ampere covers both),
    clz / popc / conversions 32 / 32 / 16 / 16 / 16, fp16 n/a / 2 (6.1) / 128 / 256 / 128. In our units (fma = 4) the
    special functions are 16 / 16 / 16 / 32 / 32; OpBench measures 10 / 10 / 12 / 24: the cost on top of the mad, which
    runs beside them.
  - LLVM llvm/lib/Target/AMDGPU/SISchedule.td: GCN VALU 1, float conversions, transcendentals and int mul 4 (quarter
    rate); GFX10 / 11 VALU 5, conversions 5 (full rate), transcendentals 10 on HWTransVALU (separate unit), quarter-rate
    8, int mul 8; GFX12 transcendentals 9 on the VALU in LLVM's model (OpBench still sees them overlap on RDNA 4).
  - Measuring flaw found: the integer tests' base ((x ^ c) * k) has an integer multiply, which is quarter rate on GCN
    and several XMADs on Maxwell / Pascal, so cheaper ops hide under it (Maxwell / Pascal utof 0.2-0.3, ftou 0.6-0.7,
    popc 6.4 against 16 in NVIDIA's table; GCN 5 itof / utof / ftou 2.1 against quarter rate). Same kind as the omod
    tests over rcp. GCN 5 rcp 8.5 (quarter rate would be 16) is open too: RGA 2.15's vk-offline (LLPC) writes no ISA
    for gfx900 / gfx906 / gfx90c any more (gfx1100: one v_rcp_f32); needs an older RGA or a dx11 run on an AMD PC.
  Owner's go (2026-10-15): (1) the integer tests rebased on int ((x ^ c) + k: xor + add, cheap everywhere) instead of
  ixmul ((x ^ c) * k); each test ends in + k now; ixmul stays as a test of its own. Same names; build.py REDEFINED /
  reading_valid leaves the 32 changed tests out of reports before 0.7.5 (site, expected.hpp). (2) nvidia-ada (RTX 40):
  Ampere's costs (the RTX 4060 Ti / 4070 / 4090 / 4090 Laptop match the RTX 3050 / 3060 in 146 of 147 tests, radians the
  exception), plus BFE in one instruction (NVIDIA's table). Steam: RTX 40 20.2%, RTX 30 17.4% (data/steam-gpu-share.txt
  split by hand; the steam-survey workflow recomputes it); the default stays nvidia-ampere (owner's choice; the two
  differ only in BFE). SweetOpt.bat key N. Version 0.7.5.
  GCN 5 rcp puzzle solved (the owner found RGA 2.4.1.114, C:\Util\RGA-2.4.1.114, which still compiles gfx900): Vega
  compiles rcp to one v_rcp_f32, but mad(x, c.x, c.y) to v_mov + v_fma: GCN reads one scalar (uniform) operand per
  instruction (constant bus), so OpBench's reference mad is two instructions there (fma1, one constant, measures 2.1
  on Vega; the RX 7900 GRE 3.7: RDNA reads two). OpBench's GCN numbers are in half instructions: rcp 8.5 = 4.25
  instructions = quarter rate, as ACO / LLVM say. The amd-gcn5 model already counts per instruction (plain ops 4,
  transcendentals 16): no change. A refinement for later: the extra v_mov when an op reads two uniforms on GCN.
  Movs (owner, 2026-10-15: they compute nothing, sopt should avoid them). RGA (GLSL fma, 2.4.1 for gfx900, 2.15 for
  gfx1100): Vega needs a v_mov for fma(x, c.x, c.y) (two uniforms), fma(x, 0.4471, 0.2919) (two literals: GCN has no
  literal in a 3-operand instruction) and fma(x, 0.4471, c.y); fma(x, 0.5, 0.25) became v_add_f32 v1, v1, 0.5 div:2
  ((x + 0.5) / 2, inline constant + omod). RDNA 3 never: v_fmaak / v_fmamk carry a literal, VOP3 reads two scalars.
  AMD inline constants: +-0.5, +-1, +-2, +-4, 0, 1 / 2pi (0.25 is a literal). D3D's mad may use the legacy v_mad_f32,
  whose v_madak / v_madmk take a literal and a scalar: OpBench decides for D3D. OpBench 0.7.6 tests (each step
  saturate(mad(x, ., .)), slope ~2, offset -0.5 so the clamp works both ways): madsatu (two uniforms, the base),
  madlit (two literals, k = K[r] per unrolled step), madlit1 (literal + uniform), madinl (2.0, -0.5: inline).
  Getting there: plain literal chains are merged by Intel's driver (x * k1 + b1 then * k2 + b2 = one mad, even through
  abs: 0.29), and fxc tracks intervals through saturate across the unrolled steps and folds a chain whose interval
  shrinks to a point (to 0 or to 1). UHD 630: all four 4.0 (no mov on Intel); GTX 1660: too noisy in this run, the plain
  forms earlier showed no mov cost. Next (owner's go): amd-gcn5 charges a v_mov (4) for an op with two scalar operands
  (Rate::Uniform inputs or non-inline literals), once Vega reports show what D3D does.
  Windows drivers' own shader code (owner, 2026-10-16): IGC's ShaderDumpEnable / DumpToCustomDir (environment or
  HKLM SOFTWARE\INTEL\IGFX\IGC) are read only in builds with IGC_DEBUG_VARIABLES (igc_regkeys.cpp), not in the public
  drivers: nothing dumped on the owner's UHD 630 (101.2145, D3D11 OpBench and Vulkan ShaderInfo). Routes that do work on
  public drivers: Intel GPA (Graphics Frame Analyzer shows a shader's ISA), NVIDIA Nsight Graphics (SASS in the shader
  profiler, D3D12 / Vulkan), AMD RGA dx11 / dx12 and Radeon GPU Profiler (need an AMD card), ShaderInfo (full ISA on
  AMD's Vulkan driver, counts on NVIDIA / Intel).
  TexBench 0.7.7 (owner, 2026-10-16, suggested by the topt session): the "write smooth" gradient has alpha 1, what most
  effects write (float formats: float4(gradient.rgb, 1); integer formats: 1u in the 4th channel); before, alpha was a
  gradient too. build.py texbench_data skips "write smooth" rows from reports before 0.7.7. Noise and flat unchanged.
  GTX 1660 RGBA8 write noise / smooth / flat 139.9 / 140.9 / 141.0 GB/s (no compression gain there). Version 0.7.7.
  Owner (2026-10-16): flat already had alpha 1; noise now comes twice: "write noise" (all four channels, unchanged, the
  worst case) and the new "write noise rgb" (rgb noise, alpha 1: grain / dithering on an opaque image; integer formats
  1u). Summary table: Noise / NoiseRGB / Smooth / Flat with three gains. GTX 1660 and UHD 630: all four alike (no gain).
  Owner's 0.7.7 reports (2026-10-16): GTX 1660 (617.42, drift 32%) and UHD 630 (101.2145, drift 1.4%), every test in
  consensus and at the family values. Mov tests madsatu / madlit / madlit1 / madinl all ~0 over the base on both (no mov
  cost on Turing or Gen9). Free scales confirmed again on Turing (x 0.5 / 4 / 8 / 0.25 / 0.125 free; x 2 / 3 / 16 /
  1/16 and every negative one cost a mul), none on Gen9 (all 0.9). GTX 1660 writes: RGBA8 noise / noise rgb / smooth /
  flat 0.29 / 0.31 / 0.29 / 0.29 ms (bandwidth bound alike), RGBA16F 0.43 / 0.42 / 0.31 / 0.30: smooth with alpha 1
  compresses, rgb noise with alpha 1 does not. UHD 630 TexBench stopped after the formats section (lat "RGBA32I random",
  378 rows, before "bilinear offset"), the same spot as the 0.7.3 Gen9 runs (intel-hd-graphics-630, intel-uhd-630-6);
  0.7.5 ran through twice on the same driver. Cause unknown (fail() prints to stderr only).
  Owner's rerun on the UHD 630 alone (same evening, drift 1.8%): TexBench ran through (182 s). OpBench: every long test
  (udiv / idiv 34-35, atan 16, atomics 55, arrays 25-29) back at the Gen9 family values; the first run had them ~30%
  higher while its fp32 rate was higher (0.455 vs 0.402 TFLOPS) and its drift low (1.4%): the iGPU clock held on the
  short reference tests and dropped on the long ones (it shares power with the CPU, and ran right after the GTX 1660
  runs). Drift does not catch that. UHD 630 writes: RGBA8 noise / noise rgb / smooth / flat 1.53 / 1.51 / 1.09 / 1.17 ms,
  RGBA16F 2.77 / 2.77 / 1.66 / 1.65: Gen9 compresses smooth and flat, not noise (alpha 1 alone does not help).
  The zip resent the earlier GTX 1660 OpBench / TexBench and both ShaderInfo files unchanged (it holds every report in
  Reports\, not only the run's): skipped.
  Owner (2026-10-16): fxc writing every x * 2.0 as x + x (D3D never gets NVIDIA's free x2 / AMD's omod x2) is worth a
  bug report, but fxc (d3dcompiler_47) is frozen (DXC replaced it); the realistic route is the drivers (fold an add
  x + x right after a multiply into its post-scale). Checked with fxc -O3 (2026-10-16): x * 2.0 -> add x, x;
  a * b * 2.0 -> dp2 (a * b + a * b, also with a uniform); float4 a * b * 2.0 -> mul + add; rcp(x) * 2.0 -> add; * 4.0
  stays a mul. Only `precise` keeps mul l(2.0), but a trial on the GTX 1660 (scale2p / scale4p through a precise
  helper, not kept) cost 0.95 for both: precise stops the driver's free scales altogether (x4 too), so it cannot show
  the hardware x2 (nouveau says FMUL has it). fxc options (SDK fxc.exe): /O0-/O3, /Gpp, /Gfp: add / dp2; /Gis: precise
  mul; only /Od (no optimization) keeps a plain mul l(2.0). OpBench scale tests compiled with /Od (trial build, not
  kept) on the GTX 1660: scale2 0.00 like x4 / x8 / x0.5 / x0.25 / x0.125; x3, x16, x1/16 and negatives ~1: the
  driver does give x2 for free when the DXBC has the multiply. fxc's x + x / dp2 rewrite alone costs it on D3D.
  StageBench 0.7.8, owner's GTX 1660 (617.42; ps drift 35%, vs 41%; reports not kept: vs had a bug): the vertex run's
  output 4 + 1e-30 * sum let fxc fold every integer test (float(x & 1023u) is bounded) and mad16v3 / cvt1 / int into
  mov o0, (4, 4, 0.5, 1): all 0. Fixed (x = 4 + |sum|); integer tests then ~1 fma like ps / cs. Pixel against compute
  (fma units): a multiply by a uniform before an fma costs 1.0 in ps and vs, 0.12 in cs (the driver merges x * (c.z *
  c.x) only in compute; radians / degrees too), iadd 1.0 against 0.08, popc 1.0 / 1.9, fbh 2.1 / 3.0, local array
  read 0.65 / 10.8 (vs 15.5), write 42 / 171 (vs 184), static const array 13.5 / 59 (vs 58). Derivatives (ps): ddx /
  ddy and the coarse forms 6.0, the fine forms 2.0, fwidth 9.9, clip 0.6: on Turing fine derivatives are 3x cheaper
  than coarse (and than plain ddx). Everything else within noise of compute.
  Compute vs pixel (owner, 2026-10-16: find out why stages differ): the mul test's DXBC is identical in cs and ps
  (fxc is not the cause); NVIDIA and Intel drivers merge (x * c.z) * c.x into x * (c.z * c.x) only in compute shaders.
  Constant tables per pixel (owner, 2026-10-17: check sopt's table rewrite beyond AMD). TexBench pass, R8 3840 x 2160,
  16 constants, 8 reads at indices from the pixel, fma per pixel over the same pass without a table, GTX 1660 / UHD
  630 (three runs, within ~10%): local array (built per pixel, what effects write) 431-479 / 52-64, static const
  (sopt's rewrite) 417-482 / 253-313, static const + a uniform entry (i == 3 ? u : t[i]) alike, a select tree on the
  index's bits (15 selects per read) 55 / 125. So the rewrite (measured only on AMD with RGA, where it removed scratch:
  Monochrome 58 -> 15 VALU) is neutral on NVIDIA and ~5x slower on Intel Gen9; NVIDIA's best is a select tree (~8x
  faster than any table), Intel's the local array. No form wins everywhere: a per-vendor form (__VENDOR__) would.
  Table rewrite per vendor (owner's go, 2026-10-17; measurements: TexBench constant tables, PR #36): name[i] ->
  sopt_<fn>_<name>_at(i), defined before the shader: NVIDIA (D3D10+, GL, Vulkan; up to 32 entries) a select tree on i's
  bits, else the static const table; every edit has && __VENDOR__ != 0x8086 (Intel keeps the array). fxc keeps an
  all-constant local array as an indexable temporary (dcl_indexableTemp x0, movs per pixel; static const -> icb), so
  all-constant arrays are rewritten too; measured table rewrites are kept unless AMD gets worse. frontend: given macros
  now override the built-in ones (the preprocessor keeps the first definition). Checked: fx tests (27) incl. parsing per
  vendor / renderer; sopt-fx on tests/fx/sopt_table.fx in the Test Host (SOPT_ALL 1), D3D9 / D3D11 / Vulkan / GL on the
  GTX 1660: all OK, D3D11 code 5 movc and no icb.
  Owner's NVS 310 (Fermi GF119, sm_21, device 0x107D, driver 10.18.13.5362 = 353.62; GPU Blueprint 0.7.11), the
  first Fermi report: OpBench and TexBench stopped at once ("# stopped: the GPU has not finished a measurement in 60
  seconds", OpBench while warming up, TexBench at its compute mad reference): compute timing hangs on this card /
  driver; StageBench ps (drift 0.9%) and vs (drift 94%: unreliable) ran through (docs/stagebench). Pixel shaders: an
  extra independent mul / add ~0.5 fma (mulxx 0.49, scale3 0.49, add 0.06 merged), ilp1 1.19 / ilp2 0.48: GF119
  needs instruction-level parallelism (48 cores per SM, dual issue); no free scales (scale4 0.47 = scale3); rcp /
  exp2 / sin 3.1, sqrt 7.1, sign 3.1 (signmad 1.5), ddx 3.6 / ddx_fine 1.7, fwidth 5.6, arrays 5.2-5.6, udiv 11.4,
  min16float runs at 32 bits; fxc pairs: irot 3.0 = irot-od, shladd5 0.9 / 1.05. No cost model yet (Fermi).
  Second NVS 310 run (same driver 353.62): StageBench ps 0.9% / vs 0.01% drift (vs-2 is the clean vertex run);
  OpBench / TexBench stopped the same way at their first compute dispatch. Next: driver update (Fermi's last is 39x).
  HD 6450 (owner, 2026-10-16): TexBench stopped at "RGBA32F aniso 16x" (one run too long). calibrate() ran the first
  run at full size (pixel tests always 1024 x 1024; compute only shrank after a full-size run): now it starts at
  kMinGroups / kMinRows (16 rows of 1024) and grows the size up to an 8 ms run, then the iterations up to 2 ms; run()
  draws pixel tests into the top rows. GTX 1660 RGBA32F tests before / after within the usual 5%. Owner: small cards
  may also run out of memory (paging = very slow): testBytes() (texture or render targets) > half the memory leaves
  the test out, listed on screen; memory = dedicated + shared where D3D11_OPTIONS2 says unified memory (iGPUs). On
  512 MB: RGBA32F blends / copies at 3840 x 2160 go (writes 253 MB and 256 MB textures fit). Owner: scale instead of
  cutting where possible: textures halve (min 512) and writes take a smaller target (GB/s) until they fit, noted in the
  CSV ("scaled to ..."); cache / texture size sweeps (the size is the test) and blends / passes (ms at 4K) are left out.
  TEXBENCH_MEMORY_MB pretends a memory size. GTX 1660 as 256 MB: RGBA32F random at 2048 6790 against 7388 at 4096
  (-8%: more cache hits), writes at 1920 x 1080 169 GB/s = full size.
  Uniform math per pixel (TexBench pass, no loop: OpBench's loop let fxc lift uniform-only math out of it, so its
  mulpre / constuni / selectuni read ~0 for that reason and were removed). 32 fmas on a pixel value, fma per pixel
  over the plain chain, GTX 1660 / UHD 630: multipliers a * b written first (16 distinct products, each used twice)
  15.2 / 6.4, usual order (v * a) * b 31.0 / 29.7, a constant from a static const table indexed by a uniform (32
  picks) 94.3 / 23.0, a 4-way select on a uniform 64.6 / 45.3. So uniform-only math is paid per pixel (~1 fma per
  product on the 1660, ~0.4 on Gen9), not precomputed per draw; grouping uniforms wins where a product is reused
  (and a little on Intel); picking constants by a uniform costs ~3 (table) / ~2 (select) fma per pick on the 1660:
  turning uniforms into constant sets only pays where the constant saves more than that (folds, free scales).
  Owner's principle (2026-10-16): group math on values of the same class (constant / uniform / per vertex / per
  pixel) so more can be precomputed, and move values to a cheaper class where it pays.
  Owner's 0.7.11 run (GTX 1660, UHD 630; all complete): fxc pairs, compute / pixel the same: 1660 scale2 0.96 -> 0.00
  (cs) / 1.01 -> 0.02 (ps), irot 2.0 -> 1.0 (both); UHD 630 irot 4.0 -> 2.7 (cs), 3.6 -> 2.7 (ps), scale2 0.9 both
  (no free scales), shladd5 0.9 both ways (Gen9 imul = shl + add). Rotates are a measured fxc loss on both vendors.
  x2 under Vulkan on NVIDIA (2026-10-17, ShaderInfo --spv with DXC-made SPIR-V): free (x2 = x4 = 4736 bytes, x3 +512):
  NVIDIA's Vulkan compiler does not repeat nvcc's add rewrite. Owner: test, do not assume. Tested 2026-10-17:
  Vulkan x1 = x2 = x4 = 4736 bytes (x3 5248): the scales are free. OpenGL (scratch gltest, GLSL fragment shader, 32 x
  max(a * b * k, a), 2048^2 passes, GL timer queries, best of 7, twice): x2 0.1915 / 0.1888 ms = x4 0.1914 / 0.1888,
  x3 0.2548 / 0.2512, x1 0.1517 (x1 faster than x2 / x4 under GL: unexplained; Vulkan sizes are equal). NVIDIA's GL
  intermediate assembly (!!NVfp5.0 in glGetProgramBinary) keeps MUL.F32 R, R, {2} like {4}: no add rewrite in the GL
  front end. ReShade 6.8.0 effect_codegen_spirv.cpp emit_binary_op maps * to OpFMul with no special case (read in the
  source, not run). So x2 stays free on NVIDIA under Vulkan and OpenGL; only D3D (fxc) loses it.
  End to end (owner: test with the Test Host, 2026-10-17): Effects\sopt_x2.fx (max(a * b * 2 / 4 / 3, a)) run by
  run-test.ps1 on Vulkan and D3D11 (GTX 1660); ReShade's cache (%TEMP%\ReShade, reshade-<effect>-<renderer>-...cso /
  .asm = what it hands the driver): Vulkan SPIR-V has OpFMul %62 2.0 (and 4.0, 3.0); D3D11 has add r0.z, r0.y, r0.y
  for x2, mul for x4 / x3. With the driver tests above: free x2 on NVIDIA under Vulkan, lost under D3D to fxc.
  NVIDIA forum thread "The curious case of the missing multiply-by-2" (owner's find, 2026-10-16; details in the fxc
  brief): CUDA loses FMUL.M2 the same way (nvcc writes * 2 as an add, ptxas does not fold it). So the earlier note
  "Vulkan / OpenGL keep the multiply" is unverified: NVIDIA's GLSL / SPIR-V front end may do the same as nvcc.
  fxc candidates from another assistant (owner, 2026-10-16), checked with fxc -O3: (x << 2) + x -> imul x, 5 (Persson's
  DX11 talk) and rotates -> ushr + bfi are fxc's doing; a * b + a * c (dp2, not factored), bit select, min / max /
  median networks, bool arithmetic stay as written. OpBench 0.7.11 pairs shladd5 / irot (+ -od). GTX 1660: shladd5
  -0.10 / -0.03 (IMAD absorbs it), irot 1.78 / 0.88 (fxc's bfi form loses the funnel shift). Brief items 8-10.
  Owner's 0.7.10 run (2026-10-16): GTX 1660 (OpBench drift 68%, TexBench 46%) and UHD 630 (OpBench 1.5%, TexBench 9%,
  191 s): TexBench ran through on the UHD 630 (the flush). StageBench ps / vs for both (the 1660's 0.7.10 ps run has
  neg 0.32, unclean; its 0.7.8 ps run is kept as nvidia-gtx-1660-ps-2, valid there). Blur tests, 1660 / UHD 630 (ms):
  32 passes into 1/64 0.115 / 0.589 (~3.5 / ~18 us per pass), into 1/256 0.052 / 0.228; ping-pong alike; 32 dispatches
  0.073 / 0.400. Reads per pixel 1-4 flat on both (630: 2.34 -> 2.58), then ~0.05 / ~0.55 ms per read. Quad exchange
  4.6 / 8.8 fma; 4 reads + exchange 0.53 / 6.49 against 16 reads 1.00 / 8.99. Noise x8 per lookup: textures 11.4 /
  12.5 at every size, table[16] 59 / 12.5 (only NVIDIA pays for the indexed constant table), IGN 4.0 / 6.0, R2 1.6 /
  4.0, hash22 20.6 / 22.1. Fetch order: no effect on the 1660; UHD 630 81 taps Morton 4.66, row 5.18, random 5.80 (order
  matters on Gen9, 11-24%). Branches: 1660 uniform loop n 16 = unrolled (1.15), UHD 630 loop 14.96 against unrolled
  9.65 (+55%), per-pixel n (avg 8) 14.10 = the full 16 (a divergent loop pays for the longest pixel). Bands: vertex
  shader 4.62 < stencil 4.84 < discard 5.35 (630). NVIDIA PTX docs (lop3, suggested by another session): nothing new;
  OpBench xor3 / or3 / andor / bitsel / maj3 on the 1660 = 1.85-2.2 fma = the two shifts, the logic in one LOP3.
  Owner's UHD 620 (101.2145, GPU Blueprint 0.7.9, drift 29-35%): first StageBench ps / vs reports (docs/stagebench).
  Gen9 like Turing: a multiply by a uniform before an fma, radians, degrees cost 0.02 in cs, 1.0 in ps / vs; also
  higher in ps: step 1.05 -> 1.87, div 2.9 -> 3.7, fmod / modf +1, fbh +1, ftou +0.5; isnan 1.8 in cs, 0 in ps; fp16:
  mad16v3 -1.18 in cs (packed gain) but +0.25 in ps, mul16 0.19 -> 0.74 (Gen9's fp16 gain is a compute effect: check
  before fp16 variants for effects). vs = ps except arrays (constarray 23 / 51, arrayread 6.2 / 9.0) and branchdiv
  30 / 13. fxc pairs: no free scale on Gen9 either way; the rest within the 35% drift. TexBench stopped after the
  formats section again (lat "RGBA32I random", 378 rows: the third Gen9 run there). Suspect: released 4096^2
  RGBA32 textures (256 MB) piling up in shared memory (D3D11 destroys late, TexBench never flushed). 0.7.10:
  Flush after every test; fail() appends "# stopped: <reason> (while measuring ...)" to the report (gReportPath).
  GPU Blueprint 0.7.8 (owner's go): with two cards the menu names
  them on keys 2 / 3 (OpBench / TexBench --adapters print "index name", (R) / (TM) dropped); after "send" (Y) the
  reports move to Reports\Sent, so the next zip holds only new ones; report_intake.py skips reports already saved.
  TexBench 0.7.8: topt's wishlist (kept in the owner's local notes) in the normal run (owner: numbers wanted from every
  card), Stage::Blur (one runner: chain draws / dispatches of a shader, ms per unit, CSV config "pass" with the base and
  the cost per read / lookup in units_vs_base): P1 pass chains, P3 reads per pixel, P4 target size, P5 quad exchange,
  P6 noise sources, P7 fetch order, P8 branches, P9 dispatch chains; P10 bands (vertex shader / stencil / discard, 25%)
  in Pass states. Not done: P2 (Test Host), P9's groupshared float4 rate. First GTX 1660 run (92 tests, ~20 s):
  one more pass ~3.4 us at 1/64, ~1.6 us at 1/256; dispatches ~2.3 us each; reads per pixel 1-4 flat (0.42-0.45 ms),
  then ~0.06 ms per read; target size 1/4 0.26, 1/16 0.23 (source reads at stride 4 bound), 1/64 0.10, 1/256 0.026,
  1/1024 0.011 ms; quad exchange 6.3 fma (float3), 4 reads + 12 exchanges 0.64 ms against 16 reads 1.14; noise x1 all
  free (the R8 pass is fill bound at 0.11 ms), x8 per lookup: textures 10.5-11.8 fma at every size 4^2-512^2 (R8 / RG8),
  RGBA8 / two 4-bit / Load ~15, table[16] 74 (an indexed constant array), IGN 5, R2 2, Hoskins hash22 26; fetch order
  within 2% except 81 random +7%; loop uniform n 16 1.01 ms < unrolled 1.15, n 8 0.87, per-pixel n (avg 8) 0.95;
  bands: vertex 0.407 = stencil 0.409, discard 0.491 ms.
  Owner's go (2026-10-06): cost model `intel-gen12` (kIntelGen12, search order, SweetOpt.bat key K, site Xe-LP + MODEL_RULES
  "Iris Xe | UHD Graphics 7xx", expected.hpp family regenerated): gen9's row with math unit / exp / log / div 11, pow 25,
  step 7, sign 18, imul 8. Targeted searches (ff/, 15 s): sign 18 -> 9 (mad_sat form); round / floor / frac / ceil / lerp /
  clamp / select nothing cheaper.
  Owner's decisions (2026-10-06): ECT level 5 stays (best ratio in the benchmark; -4 is close and faster, but the
  optimizer runs in the background); ShaderInfo as a measured source: wait for more reports; integer / bit tricks and
  casts in the search: yes (plan first); expected costs per cost model in OpBench / TexBench: yes, if it does not bloat
  the programs; pruning sopt / sopt-fx options: only after much more experience.
  OpBench parallel issue (owner's go, 2026-10-04: VLIW slots / scalar designs / co-issue): Test::pairStep /
  pairType / solo: odd chains run the pair step, so a throughput run interleaves 4 mad chains and 4 X chains;
  summary Cost = 2 x the pair's units (one fma + one X), comment = % of 4 + X alone ("in parallel" below 85%):
  fma+fma (control), fma+int, fma+minmax, fma+cvt, fma+rcp, fma+half; solo tests int, minmax1, cvt1, rcp1,
  half1. dep / lat are meaningless for pair tests (one chain = the mad chain).
  Expected costs (owner's idea 2026-10-04, go 2026-10-06 "if it won't bloat the benchmarks"): OpBench only so far
  (TexBench costs follow memory / clocks too much for a 25% rule; not done). tools/windows/gen_expected.py ->
  tools/windows/expected.hpp (~22 KB source; RERUN IT WHEN OPBENCH REPORTS ARE ADDED): families = cost models by
  tools/site/build.py MODEL_RULES / NAME_BY_DEVICE / NAME_BY_FILE, expected = median tput units_vs_base over the
  family's cards (newest report per card, clean ones only: |neg| <= 0.3, not in UNRELIABLE; readings with consensus;
  transpose left out as noise). OpBench (familyOf: device table, then regex on the name without (R) / (TM)) marks a
  test "usually N" (magenta) when |measured - expected| > max(25%, 1.5 units), pair tests and no-consensus tests not
  compared; summary "Compared with other cards" (family, cards, "matches them in all N tests compared" or the list,
  "please send this one"; no family: "especially interesting"); CSV "# family:", "# differs from the family:" and an
  `expected` column (last). Checked against every report in docs/opbench: clean in-family runs flag 0-2 tests (the
  GTX 1660's iand on the old driver, Maxwell's sqrt driver split, Iris 540 / UHD 630 groupbarrier), the clock-distorted
  runs 15-33. Driver recommendations (owner's idea) need more data first.
  Owner's 0.7.14 runs (2026-10-17), UHD 630 (101.2145) + GTX 1660 (617.42), full set (OpBench, StageBench ps / vs,
  TexBench; ShaderInfo resent): repeats of the 0.7.13 numbers. Families match (gen9 / turing, nothing differs); OpBench
  drift 1660 30-47% (usual for it), UHD 630 ~2%. fxc pairs (tput, plain / -od): 1660 scale2 12.5 / 8.0, scale4 8.7 / 8.0,
  irot 16.0 / 12.0; UHD 630 irot 24.0 / 18.9, fmod 19.5 / 23.3; the rest equal. TexBench tables (fma per pixel, local /
  static / select tree): 1660 470 / 471 / 56, UHD 630 64 / 312 / 126; chains (uniforms first / usual / table / select):
  1660 15 / 31 / 95 / 65, UHD 630 7 / 30 / 23 / 46. Run time 178 s / 151 s, no stops.
  Owner's second 0.7.14 runs the same day: UHD 630 again clean (drift ~2.5%, nothing differs; TexBench 155 s). GTX 1660
  OpBench noisy (drift 84-115%, 60+ tests off the family, fp32 4.1 of 5.0 TFLOPS: something else used the GPU or the
  clock moved): in UNRELIABLE, so expected.hpp keeps the earlier run. Its StageBench / TexBench (192 s) saved as usual.
  NVS 310 (same day, 0.7.14): OpBench, StageBench ps and TexBench all stopped at their first GPU work (OpBench / StageBench
  in the 2 s warm-up, TexBench at the compute mad reference), "not finished in 60 seconds"; the CSVs held only the
  "# stopped:" line (no header: the header is written with the results), so junk. StageBench ps ran on 0.7.11 on this
  card and its code has not changed since: the card or driver state, not the tool.
  0.7.16 runs (owner, 2026-10-17): UHD 630 + GTX 1660 clean (nothing differs; 1660 drift 32-49%, fp32 4.7 TFLOPS;
  TexBench 174 / 169 s). NVS 310 on driver 392.68 (23.21.13.9268): OpBench and StageBench ps stopped in the 2 s warm-up,
  TexBench at its compute mad reference (docs/stopped, the first reports with card and driver): the newest Fermi driver
  hangs on the first timed work, where 353.62 still ran StageBench ps (0.7.11).
  NVS 310 investigation (2026-10-18, driver 392.68): 0.7.17 OpBench --filter mad --groups 64 and full-size StageBench
  ps reset in warm-up (device removed reason 0x887A0006). One-group compute returned ~0.0001 ms at 1,048,576 iterations,
  then reset later. ShaderInfo found no Vulkan GPU; a standalone Direct3D 11 probe verified compute output by readback.
  Events completed, but timestamps around compute were only 32-64 ns apart even with Disjoint == FALSE. Calibration
  trusted them and doubled the work until Windows reset the driver: the earlier card / driver-state-only claim was
  incomplete (Windows Display event 4101 confirms nvlddmkm recovery). The exact driver-internal fault is unknown.
  Serial compilation, post-dispatch flush / copy / event, and start-only synchronization (0.7.19) did not fix all cases.
  Synchronizing both timestamp boundaries (0.7.20) completed the narrow runs, but 0.7.21 still timed out in OpBench
  (reported madlit, latency), with device removed reason 0x00000000: an outstanding query without a driver reset.
  Timestamp workarounds are therefore unreliable. The standalone probe's full-size 16-iteration mad took 55.77-56.17 ms
  with synchronized timestamps, agreeing with independent event completion (55-69 ms, same output).
  0.7.22 uses NO timestamp queries on NVIDIA device 0x107D: drain earlier uploads with an EVENT, then time CPU elapsed
  until the work's EVENT completes. Console / HTML / CSV explicitly label CPU/event timing, including stopped reports.
  This includes submission / polling overhead: discard first-dispatch driver setup and calibrate to 20 ms on this card
  (the shorter synchronized run once calibrated lat mad3v at two iterations, giving bogus cost ~1697). Independent
  CPU/event probe: full-size single-chain mad 32 / 128 iterations 23.18 / 88.41 ms; one-group 131072 iterations 39.63 ms.
  Other GPUs keep their timestamp commands, 2 ms target, no priming, and unchanged shaders / scoring. GTX 1660 / UHD 630
  are not present, so no new on-card comparison was possible. No reference reports / model added; no settings changed.
  Validation filters: OpBench / StageBench --filter mad; TexBench --filter "RGBA8 Load" (--filter mad selects no work).
  0.7.22 on-card validation (default groups / five repetitions): all four runs exited 0 (17 OpBench tests in three
  configurations, 17 StageBench tests each in ps / vs, TexBench texture test plus references). CPU/event labels are
  present in CSV and HTML. OpBench mad tput / dep / lat: 28.55 / 23.20 / 37.82 ms at 8 / 32 / 131072 iterations.
  Cold runs were noisy (OpBench drift 70%, ps 245%); repeated OpBench / ps both exited 0, drift 0.64 / 0.37 / 0.26%
  (tput / dep / lat) and 0.40% (ps), scores 0.090 / 0.092 TFLOPS. Lat mad3v now uses 65536 iterations, 27.52 ms,
  cost 5.82 instead of ~1697. Vertex / TexBench initial drift 31 / 4%; no further resets or query timeouts.
  0.7.23 (owner, 2026-10-18: for every card, not one device id): Timer::checkTimestamps before the warm-up. n units of
  the mad reference (1 iteration) double until CPU / event time >= 5 ms (honest, so never long), then the same run
  with timestamps: under 25% of the CPU time, or no timestamp in 5 s, switches to CPU / event timing (the 0.7.22
  path) with a note on screen (results page) and "# timing:" in the report (stopped ones too). Disjoint keeps the
  timestamps. Not yet run on any card.
  0.7.23 on the NVS 310 (agent's PR comment): OpBench / TexBench switched to CPU and completed; StageBench ps / vs
  passed the one-reading check and reset in the warm-up (0x887A0006), and a timed-out probe left a flag set that
  skipped later event waits. 0.7.24: the check takes 3 readings each way at n and 2n units (medians; the
  timestamps must reach 25% of the CPU time and grow >= 1.3x with the work), its numbers always go into the report
  ("# timestamp check:"); every timestamp reading is also guarded (CPU time from submission: two readings in a row
  under 25% at >= 5 ms, or a timestamp missing after 5 s, switch to CPU time for the rest of the run, noted with
  where). Not adopted from the comment: disjoint-only means CPU (Intel iGPUs report disjoint at clock changes; the
  reading guard covers them), restarting the run after a late switch (the switch is noted with where instead).
  0.7.24 on the NVS 310 (agent): OpBench / TexBench switched in the check; StageBench ps / vs passed the check
  (CPU 6.33 / 11.08 ms, timestamps 4.74 / 9.36; vs 8.89 / 16.97 against 8.13 / 16.26), then "timestamps did not
  arrive" and reset (ps in the warm-up, vs at mad16v3 after results). The guard's CPU time ended when the
  timestamps arrived, and they arrive before the work is done on this driver, so it was short too. 0.7.25: the
  CPU time ends at an EVENT after the timestamp pair (uploads drained before it), one low reading switches (two
  let calibration double once more), calibration starts over after a switch (CPU target and priming), the
  check's line is written on every exit. Results measured before a late switch keep their GPU timing (noted).
  0.7.25 runs (2026-10-18): NVS 310 (agent, --filter mad / "RGBA8 Load"): all four exit 0; OpBench / TexBench switch
  in the check (0.000 ms for 9.6 / 9.5 ms), StageBench ps / vs keep timestamps (CPU 6.35 / 9.56 against 4.71 / 9.46
  ms; vs 9.08 / 18.59 against 8.13 / 16.26) and finish: fp32 0.090 (cs) / 0.081 (ps) / 0.066 (vs) TFLOPS. The owner's
  GTX 1660 / UHD 630 runs pass the check everywhere, but the reading guard switched healthy cards mid-run: 1660 ps at
  min (3.25 ms for 31.9), 1660 TexBench at RGBA16F aniso 16x (1.66 for 15.0), UHD 630 OpBench at aOr dep (2.55 for
  33.3), UHD 630 ps at scaleneg4 (4.51 for 24.9): first readings of a new shader / texture (likely driver work on the CPU
  at first use). Those four reports are mixed (GPU, then CPU timing) and were not saved. 0.7.26: a low reading is
  measured again on the same work and switches only when it repeats.
  0.7.25 runs (2026-10-18, timestamp-guard test builds, PR 45): NVS 310 on 392.68 OpBench --filter mad on CPU timing
  (docs/opbench/nvidia-nvs-310.csv: the first compute numbers from this card, fp32 0.090 TFLOPS; its 18-row StageBench
  ps / vs and 11-row TexBench filter runs not saved). Owner's GTX 1660 OpBench (-13, drift 23 / 3 / 6%, family match) and
  vs (-vs-6), UHD 630 vs (-vs-6) and TexBench (-16, 151 s, 15.4 GTexels/s, drift 5.7%) on GPU timestamps saved; the
  1660 ps / TexBench and UHD 630 OpBench / ps were switched to CPU timing mid-run by the 0.7.25 guard (fixed in
  0.7.26) and left out (mixed timing).
  0.7.27 runs (owner, 2026-10-18, PR 45 build): GTX 1660 / UHD 630 keep GPU timestamps in every report (check within
  1-8% of CPU time, no guard switch: the repeat-on-same-work fix holds). Run times: OpBench 60 / 71 s, StageBench ps
  29 / 32 s, vs 28 / 32 s, TexBench 140 s (1660), ShaderInfo < 1 s. UHD 630 TexBench stopped at tex2Dsize after the
  formats section (0x887A0005, device hung 0x887A0006; 378 rows, saved as -17), where the UHD 620 stopped in 0.7.9;
  0.7.25 ran through on the same card: likely the intermittent Gen9 hang near the big RGBA32 textures (unconfirmed).
  0.7.29 runs (owner, 2026-10-18): GTX 1660 / UHD 630 all clean on GPU timestamps; UHD 630 TexBench ran through this
  time (176 s; 1660 149 s). StageBench drift UHD 630 ps 45% / vs 24%, 1660 ps 24%. Compute layouts (TexBench, % against
  the pixel shader): 3 x 3 bilinear taps best as compute 256x1 rows, 1660 -6% / UHD 630 -8% (8x8 rows +2 / +6%); the
  17-texel blurs through groupshared lose to the 9-bilinear-read pixel shader everywhere: best 1660 x +60% (16x16
  rows) / y +69% (16x16 rows strips), UHD 630 x +201% (8x8 rows strips) / y +194% (16x4 rows); 64x1 / 8x32 worst.
  So for blurs the bilinear pixel shader is the answer on both; compute pays off only for plain taps, and little.
  GT 530 (Fermi GF108, driver 391.35 = 23.21.13.9135; owner's test PC, replaces the NVS 310): the same timestamp bug.
  OpBench / TexBench switched to CPU timing in the check (0.000 ms for 7.3 ms), StageBench ps in the warm-up (3.19 for
  15.6 ms), vs at acos1 (2.77 for 11.5). Noisy: drift OpBench 54 / 32 / 35%, ps 1998%, vs 443%, TexBench 58%; run
  time OpBench 426 s, ps 186 s, vs 116 s, TexBench 718 s. OpBench stopped at gsbase (lat): the event not done in 60 s,
  device hung (0x887A0006), on CPU timing. fp32 0.239 (cs) / 0.163 (ps) / 0.194 (vs) TFLOPS (GF108 peak ~0.27).
  Compute layouts: every compute form slower than the pixel shader (taps +39% at best, blurs +304 / +309%).
  GT 530 OpBench stop (2026-10-18): gsbase (lat) had finished in all three configs; gCurrent was set only in the
  measuring loop, so the stop line named the last test measured, not the one being calibrated: the groupshared
  atomics (tput, next section). gswrite32 took 347 ms at the minimum (2 iterations x 1M threads; UHD 630 18,
  GTX 1050 31); aAdd1 costs 1-5x gswrite32 elsewhere, and Fermi has no native shared memory atomics (lock /
  update / unlock loops, native from Maxwell): a single minimum run likely passed ~2 s, Windows reset the driver
  (0x887A0006; unconfirmed on the card). 0.7.30: OpBench / StageBench calibrate as TexBench, 1024 groups first,
  doubled up to the config's size while the doubled run stays under ~250 ms (cards whose full-size minimum runs
  stay under that keep their old run sizes), then iterations; calibrate sets gCurrent ("<test> (<config>,
  calibrating)").
  0.7.30 runs (owner, 2026-10-18, PR 47 build): GT 530 OpBench ran through (748 rows, was stopped at the atomics),
  CPU timing, drift 2.0 / 4.4 / 1.1% (0.7.29: 54 / 32 / 35%), 556 s, fp32 0.252 TFLOPS; StageBench ps / vs switched
  to CPU timing mid-run (ps at lshladd tput calibrating, 0.82 ms for 14.6; vs at mad tput calibrating, 0.18 for 9.9),
  drift 12 / 18% (0.7.29: 1998 / 443%), 88 / 180 s; TexBench 659 s, drift 6.7%. GTX 1660 / UHD 630 against 0.7.29:
  no cost differs (0 of 747 OpBench, 0 of 228 ps tests over 0.75 units and 20%); iteration counts differ on a few
  (1660 25, run-to-run clock noise). The small start keeps healthy cards' results.
  GT 530 0.7.30 ran with the NVIDIA control panel set to prefer maximum performance (owner: a clean driver install had
  reset it; 0.7.29 ran without): the drift drop is at least partly the power setting; getting past the atomics is the
  small start (a power setting does not shorten a single run past the reset limit).
  0.7.31 runs (owner, 2026-10-18): Iris 540 (NUC, driver 31.0.101.2121; Gen9 GT3e) all four tools on GPU timestamps:
  OpBench drift 13 / 16 / 13%, fp32 0.603 TFLOPS, 104 s; StageBench ps / vs 47 s each, drift 12%; TexBench 343 s, 19.8
  GTexels/s, 40.0 GB/s. Differs from the Gen9 family: gsread32 / gswrite32 42.8 / 42.3 (usually 30.7), the one-address
  atomics ~280 (usually ~220); vs: arrayread 64.6 (35.6), arraywrite 151 (103), ilp1 12.8 (6.3). GTX 1660 / UHD 630
  clean, except UHD 630 OpBench: the guard switched a healthy card again at imad (lat), 3.08 ms for 14.9 ms twice on
  the same work (mixed, not saved). False switches so far 8-21% of the CPU time, Fermi's real ones 0-24%: the ratio
  cannot separate them, so 0.7.33 measures a low reading again with twice the work (honest timestamps grow with it).
  fp16 (owner, 2026-10-19, from a Gemini remark): OpBench's fp16 is min16float (fxc, SM5), a minimum-precision hint
  the driver may run at 32 bits whichever compiler writes it; guaranteed fp16 is float16_t (DXC, SM 6.2, D3D12) or
  Vulkan float16, neither of which ReShade uses (fxc on D3D10-12, RelaxedPrecision on Vulkan, no half type in FX).
  0.7.34: OpBench's score marks fp16 with '*' (as ReShade gets it); ShaderInfo's rateTest (rate.comp, glslang 16.6.0,
  fp32 and f16vec4 builds, 8 float4 fma chains, 4096 x 64 threads, sized by CPU time to >= 20 ms, GPU timestamps,
  CPU time when they read under 25%) reports the card's own fp32 / fp16 TFLOPS and their ratio.
  0.7.36 (owner's go, 2026-10-19: CPU timing noise): CPU timing uses a difference method, the work once and twice,
  twice minus once = the work without the fixed submission / completion overhead (a negative difference is measured
  again, at most 3 times, then the plain time); the CPU-timing run target drops 20 -> 10 ms (overhead no longer needs
  diluting), so a reading costs ~30 ms of GPU work instead of 20. Jitter itself does not cancel.
  0.7.37 runs (owner, 2026-10-19, release test build): GT 530 OpBench and TexBench switched at the timestamp check
  (0.000 ms for 7.2 ms), StageBench vs while calibrating mad (0.178 ms for 10.4 ms), StageBench ps kept timestamps;
  drift OpBench 5.4%, StageBench 1.3 / 1.6%, TexBench 51% (the monitor went to sleep during the run; owner set 30 min);
  run times OpBench 885 s, StageBench 76 / 303 s, TexBench 1134 s (~40 min; 0.7.30: ~26 min). Iris 540 / UHD 630 clean
  on timestamps (OpBench 105 / 76 s, TexBench 271 / 177 s). GTX 1660 OpBench / StageBench clean; TexBench switched at
  RGBA32F write noise (0.823 ms for 7.2 ms, 1.067 ms twice) although the CPU-timed rows after it match 0.7.31's
  timestamps (0.85 ms): a one-off at a new 4K RGBA32F target, report left out; 0.7.38 checks once more before switching.
  ShaderInfo fp16 rate (Vulkan float16): GTX 1660 4.60 / 10.44 TFLOPS (2.27x), UHD 630 0.160 / 0.384 (2.41x), Iris 540
  0.417 / 0.785 (1.88x).
  RTX 5070 (tester, 0.8.0, 2026-10-19, driver 32.0.16.1742): OpBench nvidia-blackwell, no differences, 34.9 TFLOPS,
  drift 14%, 47 s; StageBench ps / vs 20 / 19 s, drift 6 / 17%; TexBench 110 s, 541 GTexels/s, 217 GPixels/s, drift 21%;
  ShaderInfo fp16 0.99x (Blackwell: fp16 = fp32 rate). All on GPU timestamps.
  0.8.2: the guard's nearZero is < 0.001 ms (a reading of 0; every other low reading gets the doubled check; an RTX
  3050 Laptop read 0.299 ms for 15.1 ms and was switched); rate.comp's lanes start apart (T(vec4(b0, b0 + 0.0005, ...)):
  equal lanes let AMD's compiler share them, RX 6650 XT read 22.3 TFLOPS, peak 10.8), rate_spv.h rebuilt (glslang 16.6.0).
  Reports 2026-10-19 (afternoon): owner 0.8.2 GTX 1660 / UHD 630 all on timestamps, families match (StageBench ps 1660
  arrayread 4.4, usually 2.1), drift 1-24%, run times unchanged; ShaderInfo rate (distinct lanes) fp32 4.30 / 0.224,
  fp16 2.34x / 2.45x: the rate test's fp32 stays below OpBench's (1660 81%, UHD 630 50%, RTX 2070 70%, RTX 4070 89%),
  so its ratio is overstated where fp16 is packed (Turing should be 2.0x) -> look at rate.comp's fp32 build later.
  Cause: clocks, not the shader. ShaderInfo runs first on an idle GPU and measured fp32 first (owner's PC: GTX 1660
  4.14 TFLOPS cold, 5.16 on a second run; UHD 630 0.19-0.22). 0.8.3: 500 ms of the same work before each measurement:
  GTX 1660 fp32 5.19 / fp16 1.87x, UHD 630 0.45-0.49 / ~2.0x (OpBench 5.31 / 0.45).
  GT 530 0.8.0 (owner): OpBench / TexBench CPU-timed from the start (0.000 ms), StageBench ps / vs kept timestamps
  (0.7.37 vs switched while calibrating); drift OpBench 52%, TexBench 43%; 928 / 77 / 81 / 1133 s.
  RTX 4070 (tester, 0.8.0, driver 32.0.16.1088): OpBench ada, no differences, 30.1 TFLOPS, drift 14%, 54 s; StageBench
  ps drift 161%, vs switched to CPU timing while calibrating (0.006 ms for 15.5 ms: under 0.8.0's 2% rule; 0.8.2 would
  check it) -> vs left out; TexBench drift 73%, 396 s; ShaderInfo fp16 1.01x.
  RTX 2070 (tester, 0.8.0): OpBench turing, no differences, 8.09 TFLOPS, drift 38%; StageBench drift 48 / 49%, unlike
  the GTX 1660 packed fp16 gains in ps and vs (mad16 -1.9, max16 5.5 vs 18.1, mix16 2.8 vs 16.0); TexBench drift 46%,
  189 s; ShaderInfo fp16 2.33x.
  0.8.3 runs (owner, 2026-10-19): GTX 1660 / UHD 630 all clean; ShaderInfo with the warm-up: fp32 5.348 / 0.466 TFLOPS
  (OpBench 5.323 / 0.452), fp16 1.88x / 2.04x: fixed. StageBench 1660 ps / vs now 'differs' max16 18.1 / mix16 16.0 vs the
  Turing family's 11.8 / 9.4, which now includes the RTX 2070 (TU106: packed fp16 in ps / vs, the 1660's TU116 not).
  GT 530 StageBench only: ps / vs kept GPU timestamps (timestamp check 1.732 / 3.454 ms, 5.340 / 10.678 ms), drift 1.3 /
  0.07%, fp32 0.215 / 0.201 as 0.8.0: Fermi's timestamps are good in pixel / vertex shaders, wrong in compute.
  Firefox as a test corpus (owner, 2026-10-19; MPL 2.0, used locally, not committed): WebRender's gfx/wr/webrender/res
  (41 .glsl), assembled as webrender_build does ('#include a,b', #version 150, WR_FRAGMENT_SHADER,
  WR_MAX_VERTEX_TEXTURE_WIDTH 1024U, WR_FEATURE_TEXTURE_2D; scratchpad wr_assemble.py): 25 fragment shaders. New GLSL
  support: T[N] return types and locals, T[N](...) constructors (= { ... }), returning arrays; prototypes (frontend
  glslMoveCallers: the prototype dropped, callers between it and the definition moved after it with #line markers);
  highp / mediump / lowp in parameters and locals; gl_FragCoord as a static global for helpers; a last switch case
  without break. 24 of 25 load (ps_quad is a template, never built alone), 223 regions; --time 2: 28 regions have
  variants that need ranges (alpha, Cb, Cs, aa_range ...). HarfBuzz's GPU snippets (no main) and CompositorD3D11.hlsl
  (needs BlendShaderConstants.h) not yet.
  OBS Studio as a test corpus (2026-10-19; GPL-2.0, used locally): 52 .effect files (libobs/data, plugins/*/data),
  converted to plain HLSL by scratchpad obs_convert.py (includes expanded, texture2d / texture3d -> Texture2D / 3D,
  sampler_state -> SamplerState, TARGET -> SV_Target, obs_glsl_compile = false, techniques dropped, one file per
  'pixel_shader = F(args)' with a main calling it; the deinterlacers' TECHNIQUE(a, b, c, d) macro): 222 pixel shaders.
  Parser fixes: HLSL brace initializers of literals for vectors / matrices (float3 x = { 0, 0, 0 }; 84 shaders);
  the preprocessor lexes macro output again, so '-level' with level = '-1 * 2' became '--1' (a decrement; OBS's
  YADIF, 27 shaders): a space between operator characters at an argument's start. All 222 load, 1313 regions
  (helpers counted per file); --time 2: 208 have variants that need ranges.
  Chromium (2026-10-19): no video shader files; on Windows YouTube video mostly goes through the D3D11 video processor
  and overlays (fixed function); the GPU fallback is Skia, whose shaders come from SkSL modules. Skia's
  sksl_graphite_frag.sksl (+ helpers of sksl_shared / sksl_gpu; BSD-3, used locally) converted to GLSL by scratchpad
  skia_convert.py ($pure / inline dropped, $x -> sk_p_x, half -> float, sample -> texture, SkSL swizzles .rgb1 /
  .000a / .LT -> constructors / xyzw, sk_FragCoord, sk_Caps.* = false, half / float overload duplicates dropped,
  float[] parameters -> [1], a main per sk_* function with uniforms for its parameters). New in sopt: GLSL array
  parameters (vec4[2] r). 106 load, 803 regions; --time 2: 232 need ranges (sk_yuv_image_shader, Chrome's YUV to RGB,
  15 regions). The models often replace floor() with the 12582912 rounding trick (bit-exact): measured, floor / ceil /
  round / trunc cost ~5.9 fma on Ampere (RTX 3060, 3050: quarter-rate FRND), 3 on Turing, 0.74 on RDNA 2: a real gain on
  NVIDIA, not on AMD.
  Likely ranges (owner, 2026-10-19: ranges as easy as possible): an input without facts whose suggestion has a reason
  (texture read, color / texcoord / depth / position name, COLOR semantic, a uniform's default x2, a definition's
  value x2) is searched on that range (Fact::likely), and a texture read of an unknown format (plain HLSL / GLSL) is
  likely [0, 1], carried through the range arithmetic (Range::likely, like assumed). Variants on likely ranges are
  written behind their switches with '; likely range: x in [lo, hi] (why)', never in easy mode; --no-likely turns it
  off; a facts file overrides. --time 2, written regions before -> after: FFmpeg 1 -> 1, Firefox 0 -> 2, OBS 0 -> 120
  (81 files, fxc compiles all with SOPT_ALL 0 / 1), Skia 0 -> 27; still needing ranges: 7 / 27 / 128 / 207 (neutral
  names, uniforms without defaults, GLSL varyings). Names can mislead: WebRender's mirrored_repeat has abs_uv / uv_int
  'likely [0, 1]' by name, but they exceed 1 there by design; the variant is only safe behind its switch.
  Plan for open-source shaders (owner, 2026-10-19): learn and improve sopt on them now (parser, cost models); later
  re-run with the improved models and offer results as an issue (files attached, how they were made, what sopt is,
  how to run it), not a patch: teach maintainers to use sopt. Before that: each project's contribution rules (AI
  policies; disclose), measured gains per vendor, accuracy notes, a few clear wins first, output under their license.
  Candidates by reach: OBS Studio, libplacebo (mpv, VLC, FFmpeg; runtime-generated GLSL), Windows Terminal (HLSL),
  compositors (KWin, Mutter, picom, Hyprland), Chromium / Skia (SkSL), RetroArch / libretro, Godot, MPC-HC / BE,
  Kodi, Magpie.
  Reports 2026-10-19 evening (0.8.0 from testers, owner's Iris 540 0.8.3 clean): RDNA 2 iGPU 'AMD Radeon(TM) Graphics'
  (32.0.21041.1000) amd-rdna2 no differences, drift 0.4%; Vega iGPU 'AMD Radeon(TM) Graphics' (31.0.21924.61) amd-gcn5
  no differences, drift 54%; RTX 4090 Laptop ada, RTX 2060 turing (StageBench fp16 gains as the RTX 2070: TU10x ps / vs
  packed fp16, TU116 not -> split Turing for stage costs), RX 6600 amd-rdna2, HD 4600 gen7.5, GTX 860M maxwell1, Quadro
  M5000M maxwell2: all match their families. Quadro M5000M StageBench ps switched to CPU timing while calibrating
  (0.097 ms for 6.3 ms, 0.8.0's 2% rule) -> left out. ShaderInfo rate on 0.8.0 AMD reads 2x (RX 6600 19.3 TFLOPS, RDNA 2
  iGPU 1.13) and cold clocks (RTX 2060 fp16 2.84x): both fixed in 0.8.2 / 0.8.3. High drift: RTX 2060 StageBench 243 /
  89%, RX 6600 vs 293%, GTX 860M vs 63%, Vega iGPU OpBench 54%.
  0.9.0 draft builds (owner, 2026-10-20): GTX 1660 / UHD 630 all on timestamps, families match (1660 StageBench
  max16 / mix16 now 'differ' from a Turing family of 1660 + 2060 + 2070: the split), ShaderInfo fp32 5.31 / 0.48 TFLOPS,
  fp16 1.88x / 1.97x. GT 530: OpBench / TexBench CPU time from the check (0.000 ms), StageBench on timestamps; drift
  OpBench 98% (CPU timing), TexBench 8% (was 51% with the monitor going to sleep); 935 / 76 / 81 / 1137 s.
  0.8.1 (owner, 2026-10-19, FFmpeg's Vulkan GLSL as a test corpus): a one-argument GLSL atan was rewritten to atan(...)
  and intercepted again without end (stack overflow; FFmpeg v360) -> _sopt_glsl_plain_atan. Folder scans take .glsl
  files with a main() (FFmpeg's common.glsl etc. are includes). Includes are also searched in the folders above the
  file, up to a reshade-shaders folder or the drive root (owner: no ReShade.fxh setup; not bundled: the user's own copy
  matches their ReShade); the menu no longer asks for the Shaders folder before a folder / file target.
  0.9.1 (tester, 2026-10-20): BFBFX's AO.fx / GI.fx `#include "random.fxh"` from BFBFX\bfb_inc. ReShade's default
  search path reshade-shaders\Shaders\** adds every folder below it as an include path (runtime.cpp, a sorted set);
  loadEffect does the same, only when the file is inside a reshade-shaders\Shaders folder (never a drive scan).
  Reports 2026-10-20 (0.9.0, driver 617.42 / 32.0.16.1742): RTX 2070 (4th OpBench of this card, -4; StageBench -2):
  tput drift 51% (cs) / 50% (ps) / 49% (vs), as its earlier runs (38%, 176%): this card's clock moves; mad16v3
  -5.7 cs / -6.0 ps / -6.1 vs units (packed fp16 in every stage: TU10x, against the GTX 1660's 0 in ps / vs, the
  Turing split). TexBench 187 s. RTX 3070 Ti Laptop (GA104, new card, Ampere): drift 31 / 26 / 21% (tput / dep /
  lat), ps 20%, vs 31%; mad16v3 -0.4 cs / -0.3 ps / -0.6 vs (no fp16 gain, as Ampere). TexBench 116 s.
  effect-packages (2026-10-20, first full run, one job per package after one long job was stopped at 1 h 40):
  every effect of every package parses; three bugs fixed: potatoFX pCamera.fx crashed the search (top-down pass with
  one finite test point read target_[UINT32_MAX]; likely the tester's "stops at 96%"), fubax TripleMonitor /
  CurvedMonitor (vertex shader move put the new pixel shader input behind a // comment on the last parameter line),
  dh_uber_rt (a window from a declaration in an outer block declared the variable inside the inner { } block).
  Report 2026-10-20 (0.9.0): Radeon HD 6450 (TeraScale 2, driver 8.17.10.1433, 3rd OpBench of this card): drift
  0.1 / 0.6 / 0.0% (cs), 7.3% ps, 0.0% vs; run times 269 s OpBench, 2 x 124 s StageBench, 772 s TexBench (drift 67%).
  Report 2026-10-21 (0.9.0, sent to the owner directly, filed with report_intake.py's fetch on the local zip): RTX 2080
  (new card, Turing, driver 596.36 / 32.0.15.9636): drift 1.4 / 2.1 / 0.9% (cs), 2.3% ps, 2.4% vs, matches the family
  in every test. mad16v3 -6.0 units in cs, ps and vs (TU10x: packed fp16 in every stage, against the GTX 1660's 0 in
  ps / vs: more for the Turing split). Score fp16 = fp32 in cs (10.4 TFLOPS), twice in ps / vs (19.9 / 19.7). Run
  times 91 s OpBench, 38 + 33 s StageBench, 146 s TexBench (drift 18%, 410 GB/s writes, 325 GTexels/s).
  Turing split (owner, 2026-10-21): GTX 16 (TU116 / TU117, nvidia-turing: the table from the GTX 1660) and RTX 20
  (TU10x, nvidia-turing-rtx: a copy of the same table). Family medians: cs 1 of 257 tests apart (omod3, one card
  each); ps and vs 4 of ~225, all fp16: mad16 0 / -1.9, half1 0 / -1.9, max16 18 / 5.5, mix16 16 / 2.7 (GTX 1660
  against RTX 2060 / 2070 / 2080). HalfCosts the same until they are per stage. The RTX 2050 (GA107) is Ampere now
  (MODEL_RULES had it as Turing); Steam shares from the September card list: GTX 16 5.22, RTX 20 3.92, Ampere +0.42.
  TexBench fixes from topt's P13d (2026-10-23): (1) P3 and P5 both had tests named "4 reads" / "16 reads"; results are
  kept by name, so P3's showed P5's time (RTX 2080: 4 reads 0.147 < 1 read 0.167). P5's renamed "exchange: ...", and
  makeTests fails on duplicate names. (2) Pass chains: every unit's first draw read the same input, so a 1-pass
  chain's draws overlapped (RTX 2080: 1 pass 0.0012 ms against ~0.0035 per pass in longer chains); draws now count
  across units (each reads what the draw before wrote), also ping-pong and compute. GTX 1660 after: 1/64 chains
  0.003 / 0.007 / 0.013 / 0.027 ms for 1 / 2 / 4 / 8 passes; reads 0.424 (1) ... 0.435 (4), 0.490 (6), 1.028 (16).
  topt P12 / P13a-c (2026-10-23): blending R8 / R16F / R32F / RG16F / RG32F (plain, add blend, add shader; needs
  BLENDABLE), pass chains also at 1/4 and 1/16, "half bilinear RGBA8, 6 sources" (six 4K sources in turn, ~200 MB:
  past every cache; Test::sources), under-filled passes (64 bilinear reads of a 16 x 16 block of the image's top-left
  1920 x 1080 into 120 x 67 / 240 x 135 / 480 x 270). GTX 1660: chains 44 us per pass at 1/4, 12 us at 1/16; 64 reads
  0.164 / 0.196 / 0.111 ms (the small targets slower than 480 x 270: the GPU not filled); 6 sources = 1 (small L2);
  R16F plain / add blend / add shader 61.5 / 61.5 / 61.5, RG32F 152.4 / 150.6 / 228.3 (units per pixel).
  topt P11 in D3D11 (2026-10-23; D3D9 / D3D10 not done: TexBench runs D3D11 only): scatter tests in the blur section
  (Test::scatter: additive points from a vertex shader that reads its pixel of the image's 1920 x 1080 top-left; the
  compute histogram with groupshared or global atomics; additive splat quads). GTX 1660 (ms): 1 bin 10.4, 16 bins 2.9,
  256 bins 0.51 = own pixel 0.508 (contention gone at 256), every 4th / 16th 0.128 / 0.033, R16F 0.92 (slower than
  R32F), RGBA16F 0.61, RGBA8 0.51, spread copies 2x2 / 4x4 / 4 apart 0.69 / 0.81 / 0.88 (no gain where 256 bins
  already do not contend), compute groupshared 0.134 / global 0.81; splats 1/8: 0.19 / 0.27 / 0.29 (4 / 8 / 16 px),
  1/16: 0.045 / 0.061 / 0.153.
  Reports 2026-10-23 (intake Action): GT 1030 (owner's, Pascal, 0.9.2, driver 582.78): drift 30% (cs), 4th Pascal
  card, differs only in arraywrite (874 vs 1406); first Pascal StageBench and current-tests run: Pascal now has run times
  (112 / 101 / 325 s); sampling precision 8 bits, rounded to the nearest (as GTX 1660 / UHD 630); interpolators 1 value
  free, 8 float4 +0.53 ms, flat +0.38 ms (Pascal saves little with nointerpolation); SampleLevel = Sample.
  Intel HD Graphics 3000 (Sandy Bridge, Gen6, driver 8.17.10.1404, 0.9.2): no model (new family), drift 1.3%, OpBench
  199 s, TexBench 540 s; sampling precision RGBA8 257 positions but only 9 levels inside one 8-bit step (RGBA16F / R32F
  257): its UNORM8 filter keeps ~3 bits below the colour step, so FetchMore-style decoding cannot work there; first
  change at 129/65536 (rounds half down), also on the Renoir report.
  AMD Renoir (0x1636, 3rd report, 0.9.2): drift 141% (cs), TexBench 367%: unreliable. Cezanne (0x1638, Vega 8 iGPU,
  new card, 0.9.0): drift 0.4%; was "family: none yet" (generic name): NAME_BY_DEVICE now maps 0x1638 to GCN 5.
  Report choice (owner, 2026-10-24): each test per card from the cleanest run (least reference drift) among the card's
  reports with the newest one's driver, any version (reading_valid drops changed tests): build.by_cleanest in
  gen_expected and the site's all-tests table (the Renoir: a 0.06% 0.7.0 run and a 141% 0.9.2 run, one driver).
  Whole-report picks (TexBench page, StageBench page, fp16) take the least drift among the newest version and driver
  (build.pick). expected.hpp: 10 values moved > 25% / 1.5 units (8 of them obsolete omod tests).
  SuperDepth3D (2026-10-24, its author reported "lots of warnings"): easy mode left every variant of a region with
  likely (guessed) ranges in place (easyPicks skipped them, meant for switches), and clean writing put them in one
  after another: "float2 TC" / "float S_UI" declared twice, 7 of 7 variant checks failed (since 0.9.0). easyPicks
  now clears them. Test Host, ReShade 6.8.0, all six APIs: the original and SweetOpt's output (easy; expert at
  SOPT_GROUP 0 / 1 / 2) give the same warnings (D3D11: 6 x X3571 pow of a maybe negative base, 3 x X4000 maybe
  uninitialized variable): they are the effect's own.
  Rerun crash (2026-10-25, the effect-packages run with easy mode: 28 of 45 packages exit -11 on Linux): any run
  with an existing sopt-cache.txt handed the region's earlier finds (Options::previous) to its specialized program
  (optimizeSpecialized) and its subtree / cut parts, which have fewer inputs: PointSet::slotOf read past the points
  (AddressSanitizer, BFBFX). The driver skips finds with inputs the program lacks; generalize and partOptions
  clear them. #pragma once: include paths are normalized (lexically_normal + make_preferred) before the cache and
  recursion check: "Pack/h.fxh" and "Pack\h.fxh" were two files on Windows (BFBFX's AO.fx given with '/').
  SuperDepth3D's author (2026-10-25): (1) "33%" read as the whole shader: the summary now says "N of M statements
  cheaper" and the share of all searched math (SuperDepth3D: -35% on the changed ones = 15% of all searched).
  (2) Luma_Dark is static const = 0.15 in one build and a uniform slider in the other (#if / #else); the parser puts
  the constant in place, so a variant carried 0.15 into the slider build. constGuard (frontend.cpp): a region naming
  a static const declared inside #if / #else gets that branch's condition as its guard (spanGuard(..., enclosing));
  easy mode skips guarded regions, expert writes them under the condition. spanGuard no longer gives up on a whole
  file for a #define over several lines (SuperDepth3D 317 -> 386 regions), joins #if conditions over lines.
  (3) "within budget" and per-vendor table rewrites: options asked (identical-only easy mode, one form for all GPUs).
  Easy options (owner, 2026-10-25): --easy-identical (EasyOptions.identicalOnly: bit-exact / 8-bit identical only);
  easy mode leaves out picks fxc compiles to the original's DXBC (v.dxbcSame; fx_main runs measureBackends DXBC-only in
  easy mode when sopt-fxc is found; without fxstat, emitEffect(hlsl) writes the HLSL itself: "it changes my code
  style, not performance"; SuperDepth3D 38 -> 34 picks, e.g. smoothstep with constant edges written out); --one-version
  (oneVersionForAllGpus, classic.cpp): the table rewrite's select tree on every GPU from D3D10 (D3D9: static const),
  no Intel exception; costs Intel ~2x against the original array (TexBench UHD 630 126 vs 64). Menu: E, options 3 / 4.
  effect-packages with easy mode found: table helpers named after the function collided for overloads (SHADERDECK's
  AtlasBlurV: sopt_<f>_<array>_L<line>_at now); the variant check loaded a changed header next to its original
  through another include (FXShaders' Common.fxh: ScaleCoord twice): it now loads each effect from an overlay of
  every file it reads with the written ones on top, as installed.
  RTX 2050 (GA107, 0.9.0, made before the Turing split: its header says Turing): differs from Turing exactly where
  Ampere does (sqmax / fmamax 7.5 vs 4.4, min / max / step 4.5 vs 0.6): confirms the move to Ampere; OpBench 479 s.
  intel-gen6 (owner's go, 2026-10-24) from the HD 3000 report (his mother's laptop; the Renoir is his father's, the GT
  1030 his media PC): add / mul / min / max / floor 2.6 against mad 4, abs 2.6 (not free), math unit 10.6, sin 16,
  pow 24, integers full rate (iadd 2.6, imul 8.1); table in ops.cpp; MODEL_RULES "HD Graphics [23]000".
  nvidia-fermi (owner's go, 2026-10-31) from StageBench pixel shaders, the first model not from OpBench: Fermi's
  compute timestamps are wrong on every driver tried (CPU timing with the difference method). Agreement: per report
  0.00-0.01 fma off the card's median (first GT 530 runs 0.05 OpBench / 0.14 ps, GT 530 vs-2 / -3 0.47), GT 530 vs
  NVS 310 medians 0.02 (cs) / 0.03 (ps) fma apart; cs vs ps: the slow ops ~20% dearer in cs on both cards (rcp 3.6 /
  3.0, sqrt 8.2 / 7.0, udiv 13.9 / 11.3 fma). Medians of 8 ps runs (gt-530-ps.csv left out). add / mul tests merge
  into the mad (0.2); mulxx / scale3 / sub 2 taken for add / sub / mul. Table in ops.cpp; MODEL_RULES "GTX? [45]xx".
  Sync points for the early compute timestamps (2026-10-31, GT 530, driver 391.35): a 4-byte copy out of the output
  before the end timestamp (0.10.1: 0.003 ms for 7.6 ms) and a one-pixel draw reading it (0.10.2: 0.042 ms for 7.2 ms)
  did not help: the timestamps bracket only the sync work, not the dispatch. Removed; CPU timing stays (steady here).
  Where sopt gives up (owner, 2026-10-25: "why do we even have these small limits?"): corpus.yml counts the skip
  reasons over all packages (effect_packages.py skip_reasons; extra sopt-fx arguments for A/B runs). Corpus at 1 s,
  4 / 8 vs 8 / 16 inputs / components: regions 9711 -> 11293, statements changed 1250 -> 1317, cost saved 20333 ->
  21026 (+3.4%; 17 packages gain, none loses), time 9716 -> 11697 s (+20%), no problems: defaults raised to 8 / 16
  (--max-slots new). Skips (default limits): function call 7924 (with windows), assignment shape 2751, macro 2726,
  not a simple statement 2561, too many inputs 2307 (324 at 8 / 16), non-float ~1600, no assignment 1038, vector
  select 1009, access chain 768, several declarators 416 (copy or constant 30910 and fewer than minOps 9193 are not
  give-ups). Performance mode: locals computed from uniforms only count as uniforms (perDraw in frontend.cpp; the
  codegen records each block's conditions, blockConds). LumaSharpen 1.5's clamp-by-scaling checked: sopt cannot
  find it (search depth) and the library check rejects it near 0; see inexact-tricks.md.
  Function calls seen through (owner, 2026-10-26): a helper whose locals are assigned once, then one return, outside
  branches and loops, without out / texture parameters, is inlined into the region (CallScope: parameters bound to
  the values stored into ReShade's argument temporaries; the callee's values built per call). Other helpers give a
  reason of their own ("function call: branches", ": loop", ": early return", ": reassigns a variable", ...).
  Corpus (8 / 16, 1 s): inlining saved 21026 -> 26709 (+27%), changed 1317 -> 1524, time 11697 -> 14211 s. Still
  skipped calls: reassigns a variable 1628 (+433 windows), branches 1207 (+175), texture / sampler argument 1068
  (+213), arguments 76, out parameter 40. It broke Rendepth.fx: the vertex shader move put its wrapper between
  [shader("pixel")] and the pixel shader (the attribute went to the wrapper); attribute lines now stay with the
  pixel shader.
  Skips explained (owner, 2026-10-26): "copy or constant" and "too small" are mostly not give-ups. ReShade's copies
  of call arguments (nameless temporaries) now skip as "ReShade's copy of a call argument" (they had inflated "copy
  or constant", "assignment shape" and "no assignment"); a single helper of several instructions (smoothstep, lerp,
  sign, pow, dot, length, ...) is searched alone (compoundOp); swizzles / constructs no longer count as operations;
  one instruction skips with its uses ("value used several times": material for regions with several results);
  a macro left of the = (FXAA's FxaaFloat) no longer stops a region. SuperDepth3D + SweetFX: 912 -> 1066 regions.
  The corpus summary splits "where sopt gave up" from "nothing to do", with a plain explanation per reason.
  Helpers that assign a variable or parameter again (x = x * 2; y *= x;) are inlined: each read is bound to the
  store before it (inlineLoad_); partial writes (c.rgb = ...) and globals still skip.
  Fewer give-ups 2 (2026-10-26): a select's condition as a scalar test (condOf: reshadefx widens a scalar condition
  to the branches' size with a swizzle and a cast to boolN; a bool / int slider is read as float(x) != 0, a float
  as x != 0; bool uniforms get the range [0, 1]); "vector select" 47 -> 3 on SuperDepth3D + SweetFX. Macros with one
  value for every user (not tested with #ifdef / #ifndef, defined once outside #if, include guards aside, or ReShade's
  own) are expanded in the source-token check (fixedMacro), so the region spells the value out: "uses a macro" 319
  -> 268, regions 1066 -> 1145. collect() now visits each value once per scope: nested helpers reading a parameter
  several times made it exponential (CRT.fx hung the listing once the regions grew).
  One-line if / else in front of an assignment ("if(!doneP) posP.x += ...", FXAA): the prefix stays as written, the
  value is the region. "not a simple statement" split into loop header / array initializer (nothing to do).
  Helpers with ifs, early returns and component writes are inlined: blockConds marks the false side (kCondFalse);
  CallScope folds each variable's stores before a read (a store on the other side of an if the read is in does not
  reach it; one under extra conditions is a select), returns become selects (an earlier return wins), c.rg = ... a
  merge of components. The selects and merges are frontend-made values (Synth, ids from 0x40000000) that collect()
  and build() look up first. Loops and switches in helpers still skip.
  Corpus after PR #83: regions 15454, changed 1981 (+11%), saved 35906 (+15%), time 19419 s (+10%).
  Setting paths (owner, 2026-10-26): each value an #if / #elif tests a user definition for (== N, > N -> N+1, a bare
  flag -> its other value; at most 32 per effect) is parsed once more with only that setting changed; regions on lines
  the default parse leaves out (ppLines without tokens) are added with their #if conditions as the guard (spanGuard,
  enclosing). The variant check loads each written effect with those settings too. SuperDepth3D 613 -> 757 regions,
  listing 10 s -> 105 s. --no-setting-paths turns it off.
  Calls as inputs: a pure helper (no writes outside its locals / parameters, no out parameters, also in what it calls)
  that cannot be inlined (a texture read, a loop, a switch) is an input named by its call text, like a texture read;
  its range is the union of its returns (range of a Call). SuperDepth3D + SweetFX: 1145 -> 1229 regions, function call
  skips 136 -> 10, tex2Dlod inside helpers 37 -> 0.
  Deep intrinsics run (30 min per problem and model): the same known forms, plus tan = sin * rsqrt(abs(1 - sin^2))
  (less accurate, cos > 0 only; inexact-tricks.md). Searches reach about the same cost levels as at 30 s (cross 11 of
  30, normalize 13 of 47, pow 15 of 51): the bank's size, not the time, limits them; complete only for the cheap ones.
  Intrinsics alone (owner, 2026-10-26): 23 problems (bench/intrinsics), 30 s on Ampere / Turing / RDNA 3 / Gen9:
  only known forms (sign's mad-sat, add-round for round / ceil / frac, smoothstep with constant edges written out,
  lerp's two mads on RDNA 3); searches complete only to a fraction of the original's cost (smoothstep 8 of 44,
  tan 11 of 71), so intrinsics.yml searches each for 30 min per model.
  Multi-result test (owner, 2026-10-26; branch multi-result-test, --multi-result-test, never written): the readers of a
  one-instruction value used several times searched as one region (a Construct of their results). Corpus: 340 groups,
  together 615 vs each alone 726 cost saved: parked (no gain over the single regions).
  Macros (owner, 2026-10-26; "uses a macro" 2031 in the PR #84 corpus run; the reason now names the macro and its
  kind): on Barbatos + bug corpora (108 effects) 455 were function-like (GetLod / getColor / getColorSampler texture
  reads, maxOf3, AF1_), 211 object-like (_NOISE_DITHERING: defined inside #if), 29 settings. (1) A fixed function-like
  macro whose body is one texture read is a fetch input named by its call (tlMacroFetches; the variant keeps the
  call). (2) Usable macros (macroUsable: fixed, or defined inside #if with exactly one #define matching the current
  replacement list and no #undef; redefinitions are errors in ReShade) are expanded in sourceTokens, function-like ones
  with their arguments substituted in the text (memberTokens splits ".x" so spacing does not matter). A #if definition's
  condition (spanGuard with takenLine: the #define's branch is the taken one) becomes the region's guard; windows keep
  the guards of every statement they inline (they were dropped before: spanGuard overwrote win.guard). spanGuard no
  longer counts include guards (#ifndef X / #define X): a region in a guarded header got "!defined(X)", never true where
  the code is. Sample: macro skips 756 -> 99, regions 3330 -> 3562, variant check 0 of 1057 parses failed.
  Shared lines (owner, 2026-10-26: "not a simple statement" 1148, "several declarators" 385, "several statements on
  one line" 302): a statement starts at its column (Store: the variable, Init: its type before the name, Return:
  "return"; the parser's location is the preprocessed line's, shifted by the indentation difference; a line with
  macros: the word if it is there once) and ends at its ';' (Init: also a declarator's ','). Region::prefix / tail keep
  the code before and after it, the variant line repeats them (inside #if / #else, so both branches are whole lines).
  Such statements are never part of a window (a variant removes whole lines) or a blend-stage rewrite. The declaration
  location is its "=", not the name. Sample: "not a simple statement" 317 -> 57 (the rest: integer for headers, now
  "loop header"), regions 3562 -> 3648.
  Integers (owner, 2026-10-26, after 1 and 2): the non-float reasons now name the type. Sample: variable (int) 219,
  (uint) 46; arithmetic (int) 200, (uint) 66, (min16float) 114 (Barbatos' hfloat: the fp16 plan's step 2); selects /
  intrinsics / bools ~50. (a) Any integer variable read converted to float is an input written float(x) (was: compute
  thread IDs only); loop counters get [A, B] from "for (int i = A; i < B; i++)" (<=, counting down; A / B numbers or
  uniforms with ranges, from the preprocessed line, every store to i in the header; B is its value after the loop:
  loopRange), int sliders a whole-number grid. Sample: "non-float variable (int)" 219 -> 0, regions 3648 -> 3854.
  (b) int + - * converted to float, and int comparisons (mode == 2 in a select's condition), are float math when
  every value is a whole number within 2^24 by its range (uint not below 0: it wraps; intExact). The cost model then
  counts float ops for what the original does in integers (the conversion is not counted on either side). Int
  combo / radio lists without ui_min / ui_max: [0, items - 1]. Sample: regions 3854 -> 3915; the rest of "non-float
  arithmetic (int)" (167) is integer-only statements (an int result), int math without a known range, % / & / >>.
  Open: (c) min16float regions (fp16 plan step 2).
  PR #85 corpus (macros + shared lines): changed 2349 -> 2529 (+8%), saved 41993 -> 44594 (+6%), time +5%; macro
  skips ~2031 -> ~700, "not a simple statement" 1148 -> 247. Its corpus found 4 variant-check failures, fixed: a
  precise temporary was written on a line of its own before a statement sharing its line (outside a one-line
  function: NightVision; after a case label's break: PD80_03; before the declarator it reads: RadiantGI) -> now
  "prefix { precise T t = ...; statement } rest", only where a statement may stand (after { ; : ) or else; not in
  declarator lists or for headers: qUINT_ssr). A statement with a block comment opened after it on its line is
  skipped (the comment would take the variant's #else / #endif). The hoist found a vertex shader by the parser's
  location (RadiantGI's own PostProcessVS: line 282 by the parser, defined at the end of the file): now by its text,
  no wrapper when it comes after the pixel shader. Check failures now print the written lines before each error and
  where an undeclared name is (the corpus log shows them).
  Arrays (2026-10-27; "access chain" 608 in the corpus): an element at a variable index (offsets[i], kernel[i]) is an
  input named by its text, with the range of every element (static consts: their initializer; local arrays: their
  stores); never in windows (the index may change between statements); the index a plain variable of the function
  (not a helper's parameter). ReShade reads a static const array at a run-time index through a nameless copy: named
  as the source line writes it with that index (one such name, no macro). Sample: access chain 178 -> 111, regions
  3915 -> 3976. Int vectors of exact integers (int2(BUFFER_WIDTH, BUFFER_HEIGHT), dh_ shaders' BUFFER_SIZE) converted
  to float: float math too (+14). mul(M, v) / mul(v, M) with M a constant or float3x3(...) in place: one dot per row /
  column (what compilers emit: ACES, Lab conversions); a matrix variable still skips. Sample: intrinsic mul 55 -> 15,
  regions -> 4016.
  Corpus on PR 86 (2026-10-27): 19756 regions, 2842 changed, 49543 saved, 28278 s. Same with --max-ops 32 (default
  24; "more than maxOps" was 462 skips): 19981 regions, 2934 changed (+3%), 52004 saved (+5%), 32560 s (+15%).
  Owner, 2026-10-27: 32 is the default. --max-inputs 12 --max-slots 24 (default 8 / 16; "too many inputs" 449 +
  149 skips -> 99 + 48): 20072 regions, 2853 changed (+11), 49659 saved (+74), +7% time: not worth it.
  Macro names in the corpus (top: nameless "other" 70, pix 57, BUFFER_PIXEL_SIZE 33): a macro followed by .x was one
  token ("pix.x", never found as a macro), and a // comment inside a statement of several lines ended its tokens (the
  rest was missing: "other" with no name). Fubax 428 -> 462 regions, variant checks 0 of 203 / SuperDepth3D 0 of 112
  failed. Struct-building helpers (FullCurve_new(), TraceRay2D into a hit struct) are most "writes part of a
  variable" skips: nothing to search there. Corpus: 19934 regions (+178), 2913 changed (+71), 51686 saved (+2101,
  +4%), 30077 s (+3%); top macros now SMAASamplePoint 28, ".CF" 23, SMAATexturePass2D 20.
  fp16 step 2 (owner's go, 2026-10-27): min16float math is float math (isFloatType); a region that reads min16float
  values is Program::half and its candidates must also pass kProfileHalf in V1 (inputs, constants and every float
  result rounded to half by roundHalf: nearest even, subnormals kept, >= 65520 -> inf) within halfBudget (rel 2^-8 of
  max(|t|, the float error scale x 8192)); pass / fail only, the metrics stay float. Barbatos: 0 min16float skips,
  1806 regions, 203 changed, variant checks 0 of 175 failed. Open: half costs (step 3); a variant may bring float
  values into half math (runs in float: more precise, no fp16 gain); windows mixing float and half are checked at
  half throughout (stricter than needed); V2 / V3 have no half profile.
  Uniform zero guard (owner's open item, 2026-10-28; fx/guard.cpp): a pixel shader whose output (the only return, the
  last store to an out SV_Target / COLOR, or a store the next statement returns) equals an earlier input A wherever a
  uniform S is 0 (within 4 float steps of the largest input: lerp(a, b, 1) = (b - a) + a; ref and mix profiles) gets
  "if (S == 0.0) return A;" after A's (and the output's) last store, only locals stored after it. S: a scalar uniform
  with 0 in range, or a local computed from uniforms that its own statement makes 0 when a scalar uniform is
  (Vibrance's coeffVibrance = float3(Balance * Vibrance)). Only with performance mode off (extra
  "&& !__RESHADE_PERFORMANCE_MODE__"); kept where --isa measures at most 4 more instructions (its gain at S = 0 is not
  static). SweetFX: CAS (Sharpening), Tonemap (Saturation), Vibrance; variant checks 0 of 238 failed.
  fp16 step 3 (2026-10-27): min16float regions cost at the fp16 rates in the GPU family table and the compiled costs
  (compiledCost(..., half): halfOpCost, a division's divCosts at mufuPct). Half variants of float regions (the best
  expression with min16float inputs; fxc keeps literals at 16 bits: mad {min16f} with l(0.5)) were built and dropped:
  a region's budget is its own value's, and only 9 of ~1450 sample regions have an 8-bit color budget (1319 rel 1e-6,
  113 exact); the 14 SweetFX regions where fp16 would win all failed at half. Useful only with budgets taken from the
  effect's output (an intermediate value feeding an 8-bit color may err far more): asked the owner.
  mul() of a matrix variable (2026-10-28; corpus "intrinsic mul" 175 + 88 in windows): a global static const's
  initializer when constant, a local declared once (float2x2(cos(Angle), ...) of anything, nothing it reads written
  between its declaration and the mul), or a helper's returned float2x2(...) (get2dRotationMatrix(Angle), elements built
  in the call's scope): one dot per row / column as before. Samples: mul skips 16 -> 3, regions +6; variant checks on
  ZebraLines / TiltShift / TripleMonitor / BeforeAfter 0 of 28 failed. Uniform matrices (owner, 2026-10-31): each row
  an input written M[r] (rowLeaf; float1..4, its ui_min / ui_max), mul(M, v) a dot with the row, mul(v, M) a dot with
  float3(M[0].y, M[1].y, ...); variants parse (test effect: 3 of 3 regions cheaper, 0 of 7 parses failed).
  Shader author feedback on MXAO (2026-10-31, owner's go): (1) sopt-found.txt listed a wrong rule from assumed ranges
  (538-540: sqrt(saturate(1 - x * x)), x = d * rsqrt(saturate(1 - s * s)) -> 1 - saturate(abs(d))): on [-1000, 1000]
  both sides clamp to 0 almost everywhere, so sampling passed it. Assumed-range variants are no longer in
  sopt-found.txt; the report lists those regions with the inputs they need, no replacement. (2) Slider limits are soft:
  MXAO_SSAO_AMOUNT (ui_max 1) has if (Amount > 1) lerp(o, o * o, saturate(Amount - 1)), which sopt removed as dead.
  beyondSlider (frontend.cpp): a slider compared with a value at / beyond its ends or with one subtracted (X - hi, lo -
  X) gets no ui_min / ui_max range. (3) HLSL prints mad(b - a, t, a) as lerp(a, b, t); sopt-found.txt leaves out
  variants with the same DXBC (dxbcSame). MXAO after: 1 written (the acos), 7 regions need ranges, no wrong rule.
  Small lookup tables in TexBench (topt's request, owner 2026-11-02, 0.10.2): sections "Small tables, 2D dither / 1D LUT /
  3D LUT", names "lut ..." (--filter "lut "), 263 tests, about 15-30 s; results and conclusions in docs/texbench/FINDINGS.md.
  Traps met: x8 offsets must differ in row and column or the driver merges lookups (first runs: 4 x 4 Load 4.8 fma on UHD 630,
  packed 1.5 with shared rows; lutCells); select trilinear x8 took 0.5 s a pass on UHD 630 (TDR risk on slow cards: x1 only);
  a float3 table is not the cause of NVIDIA's cheap 3D reads (const rgb costs double): the index's coherence is. Same icb read
  in DXBC for all. Open: sopt's table rewrite (NVIDIA: select tree up to 32 entries, history 2026-10-17) was measured with a
  noisy index only and loses about 10x when the index is smooth (64 entries: const 4 against select 39), so it may be wrong for
  some regions. Not changed: owner's call. RGA (vk-offline, GLSL; script not kept): scratch 0 everywhere. Faster decoders
  (owner, same day): Bayer by 2 multiplies from a small search ((a * 73 >> 1) & 42 spreads 3 bits; no single multiply does
  both a and y, carries collide), checked against the bit form on every cell. A cbuffer table costs what icb does on
  NVIDIA, which rules out "known values lowered to branches". sopt on the float forms (--cost-model nvidia-turing,
  intel-gen9, ampere): only frac(g), and on Ampere rounding tricks (x + 12582912 - 12582912) for floor.
  tools/bitsearch (sopt-bitsearch, owner's go, same day): bottom-up integer search with constants, meet in the middle on two
  pieces with no bit in common, output scale 2^0..6 (no right shift), weights from OpBench. Bank cap 800 MB: level 3 fills it
  in 5 s, so level 3 is not complete. Found the "Bayer add" forms, checked against the bit form on every cell. Random 4 x 4
  tables are out of its reach (constants). TexBench's reference drift does not catch a clock drop mid-run on the 1660 (990-1200
  MHz, all times about 1.6x, drift below 1%): testers' numbers can be off the same way. Includes (tester report, same day):
  folderIncludePaths took a Shaders folder only under reshade-shaders; now the nearest one above the file (iMMERSE-main\Shaders).
  Tile sizes and blue noise (owner, 2026-11-02): sizes 5, 6, 7, 10, 12; three index forms; quality script not kept (plain Python,
  void-and-cluster, flat grays to 1 bit). First version used grays on 1/16 steps: this favoured Bayer and hid the levels lost by
  packing, so use grays between levels. The best void-and-cluster 4 x 4 of 200 tries is exactly Bayer 4 x 4 (others: lines at mid gray), so it costs the Bayer decoder; on small tiles blur 2 mostly measures the level count (16 levels, no pattern: 0.01785).
  GLSL for other projects (owner, 2026-10-31: HLSL / GLSL beyond ReShade, also .comp / .vert and texture instructions
  ReShade lacks, read as inputs; AnyPS5's 35 shaders as the test): .vert / .comp read; a GLSL main writing gl_Position is
  a vertex shader (gl_VertexIndex / InstanceIndex in, gl_Position / gl_PointSize out; gl_PerVertex redeclarations
  ignored); vertex shaders searched in plain HLSL / GLSL (not ReShade FX); uniform blocks with an instance name as a
  uniform struct; FX keywords GLSL leaves free (linear, point, technique, ...) and FX reserved words (packed, sample)
  are names (lexer::sopt_glsl; not in generated text's keywords); sampler2DMS / texture2DMS / utexture2DMSArray as 2D /
  3D samplers (reads are inputs); gl_SampleID / gl_PrimitiveID / gl_FrontFacing in, gl_FragDepth out; bitCount /
  findLSB / findMSB / bitfieldReverse. AnyPS5: 31 of 35 parse (left: GL_EXT_buffer_reference inside a uniform block,
  nested structs), 18 regions, all in the HDR presentation pass (the compute shaders are integer bit work).
  iMMERSE check (6 effects, --time 1: 36 of 669 regions, 0 of 70 parses failed): LAUNCHPAD's inside_screen(tuv)
  (all(saturate(uv - uv * uv))) got 0.0 != min(uv - uv * uv) on a name-guessed likely [0, 1] for tuv: wrong off screen,
  the very case it tests (behind its switch, not easy mode). Now a region that clamps or compares (saturate, clamp,
  step, a comparison: clamps_) takes no likely range from a name guess.
  STOKE-style stochastic search (open item 4, owner's go to try behind a flag; 2026-10-28; search/stoke.cpp,
  Options::stoke, --stoke, stokeShare 0.25 of the region's search time, before the enumerator, which gets the rest): a
  Metropolis walk from the target (an op for another of its shape, an operand for an earlier node or a constant from the
  target's / 0 / 1 / 2 / 0.5 / -1, a node for one of its operands, operands swapped; rebuilt with foldCopyNode, type
  errors rejected), energy = cost + wrong test points (128, the region's budget) * targetCost / 4, temperature 1,
  restart every 20000 steps; right and cheaper forms are candidates. Bench (time 30, same machine, back to back):
  identical bests on all 14 examples and 12 planted problems; first hits the same except rsqrt 23.8 -> 17.8 s. Stays
  off (no gain). Test: stoke_candidates (x*y + x*3 - x*y: 4 cheaper right forms in 0.5 s).
  Integer comparisons (2026-10-28, open item 3 of the owner's order): an int comparison (Mode == 2 ? ...) with both
  sides scalar and at least 0 by their ranges is built on uint inputs (unsigned = signed there): Cmp accepts two uints
  (inferType), evalNode compares the bits unsigned, V3 gives up on any uint node (its constants are bits). Variants
  write Mode == 2u, not float(Mode) == 2.0 (a conversion the original does not have). The enumerator still only
  builds float compares. Sample: 247 regions with int compares. Int vectors (19 inputs on the sample) stay on the
  float path.
  Overloads (2026-10-28): ReShade gives overloads one unique name ('F' + scope + name, no parameter types), so
  Codegen::function(name) found the first: a call to Fubax's LinearWorkflow::toDisplayGamma(float3) was followed into
  the float version ("operand types don't fit le" 43 + lt 7 + ge / add 5 on the samples). Call values now keep the
  callee's id (Value::callee, Codegen::function(const Value&)); CallScope, pureCall's and mapCalls' lookups use it.
  Samples: regions 2815 -> 2833 / 1459 -> 1507; variant checks on ZebraLines / Waveform / Vectorscope / BeforeAfter 0
  of 28 failed.
  Bools in float math (2026-10-28, next types errors of the corpus: lerp 70, ne ~20): a bool argument of a float
  intrinsic is select(b, 1, 0) (FILMDECK's lerp(film.rgb, red, luma > 254 / 255)); a select whose condition is a
  bool value (a bool local, OddFrame) is the condition itself, not "!= 0" of it. Samples: those errors gone, regions
  +9.
  Self-healing output (owner, 2026-10-27): a change whose variant does not parse is dropped (the innermost #if around
  the first error that tests a switch; none: every change in the files that effect reads) and the files are written
  again, up to 4 times; the first round's failures still count ("dropped SOPT_..." lines in the log). Checked by
  breaking a written Tonemap.fx variant by hand. Logs stay code-free (owner): the written-lines context is gone.
  Plans, handoffs and briefs for other sessions live in local notes, not the repo (owner, 2026-10-27).
  SMAA (2026-10-27): SMAA.fx defines the porting macros, SMAA.fxh again per API under #if SMAA_HLSL_3 ... A macro with
  a definition outside #if whose text is the current one is usable; each definition with other text adds
  "!(its condition)" to the guard. A fetch macro may be defined inside #if (the variant keeps the call, no guard) or be
  another fetch macro (SMAASamplePoint -> SMAASample -> tex2D). SweetFX SMAA.fx 109 -> 143 regions, 0 of 14 variant
  checks failed.
  TexBench 0.9.2 (owner, 2026-10-22, FetchMore: a read 1/256 texel off centre carries 1/256 of the neighbour; 1/257
  read the same on the GTX 1660): sampling precision (2 x 1 texture, 65536 bilinear reads between the texel centres;
  GTX 1660 and UHD 630: 257 results = 8 bits, rounded to the nearest (first change at 1/512), 257 levels inside one
  8-bit step, RGBA8 / RGBA16F / R32F alike); SampleLevel 0 / 1 next to Sample in the pixel shader (tput equal; dep:
  Sample ~3 units slower on both); interpolators (pass tests on an 8-sin pixel shader: 1-2 values free, a float4 with
  .xy read = float2; in bulk ~0.5 fma per component on the GTX 1660, ~2 on the UHD 630; nointerpolation far less).
  Output layout (owner, 2026-10-21, after testers asked how to use sopt-out and the SOPT_ defines): sopt-out keeps each
  file's path below the input folder (outputName in variants.cpp; was flat: same-named files of two packs collided,
  sub-folder headers landed beside the effect). Use: back up Shaders, copy sopt-out over it. Not as a search path:
  ReShade's find_files keeps both files of one name (runtime.cpp), so every effect would load twice.
  SOPT_ALL renamed SOPT_GROUP (owner, 2026-10-22; no compatibility: switch files are only for testing, developers
  edit the constructs out).
  All 66 FFmpeg compute shaders fail to parse (no GLSL compute support yet: layout blocks, sampler / image arrays,
  imageStore, gl_GlobalInvocationID, push constants, buffers, _Pragma from #pragma unroll); owner's go to add it,
  libavfilter's 22 filters first, the codecs (integer bit coding) later if at all.
  GLSL compute (2026-10-19, owner's go): 'layout(local_size...) in;' makes main a compute shader (num_threads from the
  layout, 1 for spec-constant ids); gl_GlobalInvocationID / LocalInvocationID / WorkGroupID / LocalInvocationIndex are
  entry parameters (SV_DispatchThreadID ...) and static globals for other functions, gl_NumWorkGroups / WorkGroupSize
  uniforms; sampler / image arrays are one sampler / storage (the index is dropped: a fetch is a region input);
  imageLoad / Store / Size = tex2Dfetch / store / size; buffer blocks = a struct + static instance (or static members),
  [] -> [1]; shared = groupshared (initializer dropped); layout(constant_id) const = uniform; nonuniformEXT dropped;
  GLSL vector == / != = all() / any(); a * b with a matrix = mul(b, a) (transposed storage), also *=; array.length();
  runtime-initialized globals: named expressions (scalars / vectors) or uninitialized statics (arrays). Two pragmas in a
  row failed in ReShade's parser (parse_top: if -> while). FFmpeg libavfilter: 16 of 22 parse (v360 51 regions, 67 in
  all; xfade frand got a variant that glslang compiles with SOPT_ALL 0 and 1, --glsl-version 460 as FFmpeg builds);
  not: blackdetect / scdet (subgroup ops, no ReShade FX equivalent), nlmeans x4 (host-defined macros DTYPE etc.,
  buffer_reference pointers). libavcodec (41): past the pragmas, stop at uint8_t / uint32_t / u8vec2 and
  buffer_reference. GLSL precise temporaries are named sopt_p (glslang warns on '__').
  0.8.0 reports from testers (report-intake, 2026-10-19): RX 6650 XT (RDNA 2, driver 32.0.21043.19003): OpBench
  family amd-rdna2, 11.09 TFLOPS, drift 22 / 4 / 23%, 53 s; StageBench ps / vs drift 31 / 47%, 20 / 24 s, ps / vs
  median 0.79 / 0.70 of cs (the drift); TexBench drift 92%, 119 s. ShaderInfo fp32 22.3 TFLOPS = 2x OpBench and the
  card's peak (10.8): rate.comp's vec4 components are all equal (T(scalar)), a compiler can share them -> fix.
  Iris Xe (driver 32.0.101.7084): OpBench gen12, 1.75 TFLOPS, drift 8%, 80 s; StageBench 33 / 32 s, drift 7%; TexBench
  252 s; ShaderInfo fp16 1.85x. RTX 3050 Laptop (617.42): OpBench ampere, 7.47 TFLOPS, drift 30%, 70 s; TexBench 194 s;
  ShaderInfo fp16 0.98x (GA10x: fp16 = fp32 rate); StageBench ps and vs switched to CPU timing while calibrating
  (0.299 ms for 15.1 ms of work, < 2%: nearZero, no doubled check; a laptop GPU waking per small run): a false switch,
  both left out. -> nearZero should only be ~0 ms, the doubled check for the rest.
  StageBench web page (gpu-blueprint/stagebench/, 2026-10-19, owner's go): newest report per card, cs from OpBench,
  mixed-timing runs left out; differs = > 20% and > 0.75 fma; summary table without cards with drift > 30% or a whole
  ps / vs shift > 15% (median stage / cs: HD 6450 vs 0.55, NVS 310 0.81 / 0.84, RX 6650 XT ~0.75): 31 tests differ on
  Iris 540 / Iris Xe / UHD 630 / GTX 1660.
  0.8.0 release build (owner, 2026-10-19): GTX 1660 and UHD 630 all four tools on GPU timestamps, no switch;
  GTX 1660 OpBench 65 s (drift 24%), StageBench 29 / 28 s, TexBench 149 s (2.1%); UHD 630 76 / 33 / 34 / 175 s (2-9%).
  ShaderInfo fp16: GTX 1660 10.46 TFLOPS (1.96x; 0.7.37 2.27x), UHD 630 0.409 (2.57x; 2.41x): the ratio moves 10-15%.
  cs / ps / vs compared (2026-10-18; OpBench vs StageBench, 0.7.14 and 0.7.16 runs, GTX 1660 -10 / -12, UHD 630
  -13 / -15; same in both runs, all consensus yes; fma = 4 units): 211 of 220 tests within 0.75 units / 20% on both
  cards; ps = vs except arrays. Differs: a multiply by a uniform before an fma, radians, degrees 0 in cs, 1 fma in ps /
  vs (both cards; 1660 also iadd); 1660 popc 1.9 -> 1.0, fbh 3.0 -> 2.1 fma cheaper in ps; 1660 arrays: arrayread 10 /
  0.7 / 16, arraywrite 175 / 42 / 189, constarray 59 / 14 / 59 fma (cs / ps / vs: indexed arrays 4x cheaper in pixel
  shaders on NVIDIA, none on Intel); UHD 630 step 1.05 -> 1.9, modf 1.9 -> 2.8, ftoitof 3.7 -> 2.7, isnan 1.8 -> 0 in ps,
  fp16 mad16v3 -1.3 (cs, packed gain) -> +0.2 (ps), mul16 0.16 -> 0.7 (as the UHD 620 in 0.7.9: Gen9's fp16 gain is
  compute only; ReShade effects are pixel shaders, so fp16 step 5's expected NUC gain is doubtful).
- Ideas from the owner's Gemini chat (2026-10-03). Register counts: done (sopt-fx report columns amd vgpr /
  nv regs with the change, original line with vgpr / sgpr / regs, variant comment ", vgpr a -> b" only where it
  changes; `sopt` table columns vgpr / regs, '+' = more than the original; from fxstat's isa "vgprs" / "sgprs"
  and ptxas -v (`parsePtxasRegs`); informative only at first). Register variants (owner, 2026-10-04: "2-pass
  looks for variants that may not be faster but might be preferable in other ways"; part 2 first): with --isa /
  --sass, accepted candidates that are not statically cheaper (up to accuracySlack above) are measured too (max 2
  per region, `registers` bucket); kept as Variant::fewerRegisters + notFaster (renamed from accuracyOnly) when
  some vendor's VGPRs / regs drop, none rise, and every vendor is at most 1 instruction slower; labeled "fewer
  registers (not faster)", listed last, never SOPT_AUTO, not in sopt-found.txt; registers join the Pareto check
  (amdVgprs, nvRegs). Part 1 (later, behind a flag, bench / corpus runs to see the impact): the second phase also
  keeps the best hit per extra static measure (critical path, live values, MUFU ops). Polynomial approximations
  (`--poly`, planned; owner 2026-10-03: after the full corpus run): a special mode for development, not a default; its approximations go into
  docs/inexact-tricks.md. Later (owner): the compiler's output as a seed or comparison variant; instead /
  first (owner): do what the compilers do by reading their source (done for Mesa nir_opt_algebraic, ACO,
  DXC lowerings: library pre-pass seeds the search; fxc is closed). Owner's go 2026-10-03 for more sources:
  spirv-opt (SPIRV-Tools source/opt/folding_rules.cpp) was already mined earlier (constant merges); its
  remaining float folds are negation shuffles (no gain) and cancellations ((a - b) + b -> a, (y / x) * x -> y,
  (x * y) / x -> y), left out on purpose (they break rounding tricks; docs/inexact-tricks.md). DXC's LLVM
  (lib/Transforms/InstCombine, lib/Analysis/InstructionSimplify.cpp, lib/Transforms/Utils/SimplifyLibCalls.cpp;
  DXC's own lib/Analysis/DxilSimplify.cpp only folds mad(0, a, b)): 31 rules added (library 129 -> 160, all pass
  --check-library): constant mul pushed into add ((x * a + b) * c -> mad(x, a * c, b * c); (x + b) * c only
  without cancellation, x and b of one sign), divide chains ((x / y) / z -> x / (y * z) etc. with |y|, |z| in
  [1e-15, 1e15]), a / (b / x), x * log2(y * 0.5) -> mad(x, log2(y), -x), pow(2, x) -> exp2(x), sqrt(x * x * y),
  log / exp / pow / sqrt compositions (log(exp(x)) -> x, pow(exp2(x), y) -> exp2(x * y), sqrt(pow(x, y)) ...). Order model (owner): test whether preferring cheap ops really
  finds cheaper candidates sooner (bench 2026-09: search order 38 found, rdna3 order 37, generic 36) and count
  which ops the found variants use (sopt-found.txt), once the library / found list is bigger.
  OpBench trunc test (a tester's suggestion, 2026-10-03: "trunc drops something rather than deciding by sign,
  could be faster"): added; fxc writes it as round_z, the same rounding family as floor / ceil / round.
- Too exact (owner, 2026-10-03: rules that are exact in real math but differ from float math "could be fine
  or in fact better for the effect - something for the user to decide"): Klass::Accurate is labeled "too
  exact" (was "as accurate"); sopt-fx variant files define SOPT_TOO_EXACT (default 1, owner) and too-exact
  variants apply only while it is set (`&& SOPT_TOO_EXACT` in their #if; removed statements come back under
  the negation like format guards); never SOPT_AUTO. `precise` (owner: yes): a region that writes, reads or
  directly feeds a precise variable (`touchesPrecise`, frontend.cpp) gets vsExact = false and errorScale =
  false (budget reason "precise: float math only"). Found while testing: sopt turned the add-round (x + C) - C
  into x as "too exact", and with the exact rule off still as "within budget" via the error-scale floor (rel
  budget scaled by the original's rounding bound ~|x + C|); precise regions now keep it. Without precise, fxc
  folds (x + C) - C to x anyway. Loose x error-scale floor accepted r = Amount for (uv.x * Amount + C) - C
  as "less accurate" (100 x the scaled budget = 1260 absolute); owner: cap less accurate at 100x the
  original's error: pointLoose ignores the error scale (loose x plain budget, or loose x the original's
  error vs exact).
- First sopt release (owner, 2026-10-03: "release sopt itself, so users can play with it and give input"; Windows
  + Linux, with 0.4.0, a quick-start guide): release.yml jobs windows (+ sopt-<v>-windows-x64.zip: sopt.exe,
  sopt-fx.exe, QUICKSTART.txt = docs/QUICKSTART.txt, LICENSE; version resources on both exes), linux (ubuntu-22.04,
  -static-libstdc++ -static-libgcc, sopt-<v>-linux-x64.tar.gz) and release (collects both, SHA256SUMS.txt, draft on
  manual runs). `--version` on sopt / sopt-fx. Feedback: GitHub issues. docs/signing.md artifact config has the
  sopt zip.
- Integer / bit tricks (owner, 2026-10-02, after Massalin's 1987 superoptimizer): float <-> int bit
  conversions may hide tricks (e.g. +-1 by copying the sign bit onto 1.0, asfloat((asuint(x) &
  0x80000000) | 0x3f800000), 2 int ops, 1 at 0 like the two-way sign); owner: let sopt try to find such
  forms itself, which needs bitcast / integer ops in sopt (design change, not decided). Corpus count
  (12 packages, --list --skips): ~280 statements skipped for non-float reasons (non-float variable 164,
  arithmetic 64, select 22, intrinsic 13, fetch 11) + ~130 windows, against ~2500 float regions; most
  are int loop counters / indices. Real bit code (shifts, asuint / asfloat, reversebits) is almost all
  iMMERSE (LAUNCHPAD, mmx_qmc / mmx_sfc / mmx_hash: hashes, QMC sequences, space-filling curves; it
  already uses asfloat((u >> 9) | 0x3F800000) - 1 for uint -> [0, 1)).
  Done (owner's go 2026-10-06, "plan first", then: bit tricks first, expected costs next): Type::Uint (scalar; the value
  is held in the float slot as its bits), ops AsUint / AsFloat / FToU / FToI / UToF / IToF / UAnd / UOr / UXor / UShl /
  UShr / IShr / UAdd / USub / UMul (Shape::Int / ToUint / ToFloat, base = false; D3D conversion rules, shift counts & 31),
  parser (hex / u literals, & | ^ << >> with C precedence, asint / int mark signedness for float(...) and >>), printer
  (float(asint(a)), asuint(int(a)), asuint(asint(a) >> b)), exact evaluator (uint values as exact integers, casts on the
  float32-rounded operand), PTX (%r registers), V3 gives up on them, compiledCost counts bit casts free; costs in every
  model from the OpBench integer tests (bit casts 1 = the minimum; conversions Turing 8 / 12, Ampere 14 / 7, Pascal /
  Maxwell 2, AMD 4, imul quarter rate on AMD 16). The bank's op/type code is a dense table now (OpTypeCodes; op x type no
  longer fits a byte). `--bits` (SearchConfig::bits; sopt, sopt-fx, bench): integer ops enumerated with a constant pool
  (1, 9, 23, 31, 127, sign / abs / exponent / mantissa masks, 1.0's bits, 0x5F3759DF / 0x7EF311C7 / 0x1FBD1DF5; floats
  127, 2^23, 2^-23); integer entries are not canonicalized and quantized dedup is off. Bench (examples, time 30): without
  --bits identical bests and first hits; with --bits the same bests but slower (rsqrt first hit 2.1 -> 22.9 s,
  length_squared 3.1 -> 18.2 s): stays a flag. -0.0 (owner: keep, mark, the user decides): findProblemRanges checks every
  scalar input whose range holds 0 at -0.0 for candidates with integer ops (ProblemRange::negZero, "differs at x = -0.0",
  never SOPT_AUTO); random sampling never draws -0. Found: x >= 0 ? 1 : -1 -> asfloat(0x3F800000u | (0x80000000u &
  asuint(x))) (Ampere 10 -> 6, differs at -0.0); exp2(n) for integer n -> asfloat(0x3F800000u + (asuint(int(n)) << 23))
  (rdna3 16 -> 13, Ampere 24 -> 22; exact, the GPU exp2 1 ulp off under gpu+/-); floor(log2(x)) -> mad(float(0x007FFFFFu |
  asuint(x)), 2^-23, -128) (rdna3 20 -> 13, Gen9 16 -> 13) and mad(asfloat(0x3F800000u - (asuint(x) >> 23)), -2^24, 2^24 -
  127) (Turing 24 -> 11, no int -> float conversion): "too exact" (the float32 original rounds wrong just below powers of
  2, so an exact budget rejects them); ldexp not reached in 60 s (one level too deep). Targeted searches (scratchpad
  ffb/, 16 intrinsics x 9 models, 20 s): bits help only the signed power (asfloat(asuint(pow(abs(x), g)) | (asuint(x) &
  0x80000000u)): Turing 41 -> 36, Pascal 42 -> 39, Blackwell 73 -> 58; Ampere 85 -> 63 via a sign-bit 1.0) and Pascal's
  frac (x - float(uint(x)) for x >= 0, 10 -> 8: conversions are cheap there); exp2 / log2 / rcp / rsqrt / sqrt / pow /
  exp / floor / ceil / clamp / select: no exact bit form; the earlier fast forms found again. Library (183 rules, all
  pass): the bit tricks above (exp2 of an integer, ldexp, three floor(log2) forms, abs mask, sign-bit copies, signed power,
  floor / frac via uint for x >= 0) and the owner's wiki tricks (Shader Tips, Tricks and Optimizations: abs(a) ==
  -abs(b) for both zero, a == -b / a == b where the signs are known (owner: abs is not free on every card), mad(x, x, -x)
  <= 0 for x in [0, 1], the saturated two-value form; pow(x, 1.5) / sqrt via rsqrt); logical and / or / not (owner's go
  2026-10-06): ops LAnd / LOr / LNot (Shape::Logic, Bool -> Bool, base = false: enumerated only when the target has
  them; cost of the integer and, ! 1), parser && || ! with C precedence, printer parenthesizes a nested different
  && / || / ?:, eval / exact / V3 (a deciding operand settles it) / PTX (and.pred ...) / sopt-fx (tokenid
  ampersand_ampersand / pipe_pipe / exclaim on scalar bools; RESHADEFX_SHORT_CIRCUIT is 0, so they are plain binary
  ops). Library: the wiki rules in && / || form and !(a == b) -> a != b (195 rules, all pass). Found a verification gap
  with it: (A == 0 && B == 0) ? c.r : c.g -> c.g passed as "bit-exact" (no sample has A = B = 0); thresholdPoints now
  adds joint points (every compared input at its threshold together, or a random half, plus each one's neighbours) when
  the target has >= 2 comparisons with an input operand; the variant is then abs(A) == -abs(B) ? c.r : c.g (18 -> 13).
  any / all on vectors: not yet (vector comparisons are not in the IR). Exhaustive C check (every positive
  normal float): the three floor(log2) forms, floor / frac via uint and exp2 of an integer are exact. ReShade's FX parser
  accepts the written syntax (asuint / asfloat / asint / hex u literals); sopt-fx does not read integer code in shaders as
  regions (skipped as before).
- Back buffer size inputs (owner's go 2026-10-02; sopt-fx default since 2026-10-02 by the owner's decision, `--no-buffer-inputs`): BUFFER_WIDTH /
  BUFFER_HEIGHT symbolic as `uniform int __sopt_...` (int keeps BUFFER_WIDTH / 3 an integer division;
  only int -> float conversions of them become compile-time float inputs, range [1, --max-width] as a
  fact, grid 1, value = the parse's 1920 / 1080); lines that need a constant (texture / array sizes,
  static const) fail to parse that way and go to LoadOptions::symbolicExclude (preprocessor
  `symbolic_exclude`, retried until it parses: `loadEffectBufferSymbolic`); object-like macros that expand
  to symbolic names, numbers, float types and punctuation (BUFFER_SCREEN_SIZE, BUFFER_RCP_WIDTH) pass the
  "uses a macro" check (`sourceTokens`); variant code writes float(BUFFER_WIDTH). 12 packages: +86
  regions, 0 parse failures; ReShade::PixelSize etc. (static const in ReShade.fxh) still numbers (39
  "depends on BUFFER_WIDTH/HEIGHT"). The owner's dithers (Nostalgia 530, Deband 229, DisplayDepth 243) are
  regions now: nothing cheaper than frac(dot()). A/B (time 3, new vs baked): reshade-shaders 37 -> 43
  regions, Fubax 181 -> 210, Warp-FX 54 -> 52 (RadialSlitScan ar_raw = H / W: baked it was 0.5625 and the
  2560x1440 second parse has the same aspect ratio, so the old check misses aspect-ratio-only
  dependence; open: second parse at another aspect ratio?), same regions with variants; SweetFX 10 -> 26
  regions with variants, all 16 new in ASCII.fx and WRONG ones among them: gray < 4.0 * quant ->
  gray < 0.25 "bit-exact" (right only for quant = 1/16; line 338 is in the quant = 1/13 branch).
  Cause: with symbolic sizes the interval analysis widens gray to [-1.3, 25600] (trunc(S / block * tex)
  * (block / S) loses the correlation), and uniform sampling misses the 0.06-wide window where the
  threshold differs (baked: gray ~[0, 1], caught). Hence off by default. Fix proposed to the owner:
  threshold points (for comparisons / step / select whose operand is an input, sample that input at the
  other operand's value and its neighbours), and maybe ranges from the specialized sizes.
  Owner's go (2026-10-02) for both, threshold points first: done, `thresholdPoints` (verify/points.cpp):
  for Lt..Ne / step / min / max / clamp nodes with an input (component) as one operand, 4 random base
  points each with that input at the other operand's value and its two neighbours (grid steps on a
  grid), up to 512 points; only in makeRandomPoints(withSpecials) (stage 2, V1, library check, bound
  points), not the search's test points. The ASCII case (tests threshold_points) is rejected now; all
  129 library rules pass. Bench (examples, time 30, before / after): identical bests, iterations and
  first hits, verify times the same. Second parse now 5120x1440 (32:9 super ultrawide, owner;
  fx::kAltWidth / kAltHeight) instead of 2560x1440 (same aspect as 1920x1080): 12 packages + Warp-FX,
  aspect-ratio-only regions newly skipped: AspectRatioSuite 191 / 196, LAUNCHPAD 802 / 803, qUINT_dof 359,
  Warp-FX RadialSlitScan 44 (none of them in a test package). Next: narrower ranges for size-derived
  values, then static const initializers (ReShade::PixelSize etc.: the deprecated static const branch of
  ReShade.fxh is the one ReShade compiles; the function form is only under __RESHADE_FXC__).
  Leaf ranges over 12 common back buffer sizes done (`leafRange`, kBufferSizes; ASCII gray [-1.3, 12.2],
  baked [-1.3, 6.2]). SweetFX A/B (time 3, both with threshold points): baked 10 of 310 regions with
  variants, --buffer-inputs 10 of 318, the same regions (the wrong ASCII variants are gone); baked equals
  the run before the threshold points. Default still off: asked the owner.
  Static consts (owner: ReShade::PixelSize etc. are fixed per resolution and recompiled when it changes,
  like the macros): named expressions (parser `sopt_named_expressions`, LoadOptions::namedExpressions;
  a global static const with a non-literal initializer is parsed again at each use, errors point at its
  declaration; fallback without them when the exclusion loop cannot converge). 12 packages: "depends on
  BUFFER_WIDTH/HEIGHT" 39 -> 0, +43 regions; Warp-FX (now laid out as installed: its effects include
  ../ReShade.fxh, so 8 of 10 failed to parse in the earlier A/B) 80 regions baked, 101 buffer inputs.
  Search A/B (time 3, baked vs buffer inputs, both with threshold points and named expressions):
  Warp-FX 6 -> 16 regions with variants (all the same correct lerp(ar_raw, 1, a * 0.01) -> mad(0.01, a -
  a * ar_raw, ar_raw) in BulgePinch / Ripple / Swirl / SplicedRadials / ZigZag, amd 3 -> 2, nv 3 -> 2,
  blocked before by ar_raw = H / W), OtisFX 4 -> 3 (CinematicDOF 966 had no variant row in the baked
  run either), iMMERSE 7 / 7 (same regions), SweetFX 10 / 10; all variant files parse.
- Scheduling measures (owner, 2026-10-08: "group calculations by where the data comes from so they can be
  precalculated, start texture fetches early, minimize their tail"; a secondary measure like registers; go for the plan):
  InputDecl::rate (Pixel / Uniform / Fetch + fetchOrder; .sopt `input x : uniform|fetch float ...`; sopt-fx: user
  uniforms of FX effects (no `source` annotation; plain HLSL has no performance mode) and fetch leaves in source order),
  perfFolded / folds() (uniforms folded like compile-time inputs: perfInputs). scheduleMetrics (expr.cpp): perfCost
  (dagCost with uniforms folded), tail (cost of the nodes depending on the last fetch), critical path; nodeCosts
  refactored out of dagCost. search/reshape.cpp reshapeForms: sums / products flattened through single-use same-type
  nodes, rebuilt in rate order (const, macro, uniform, pixel, fetches in order; product terms as mad), second form
  multiplies a const / uniform weight into a sum that reads a fetch (the mad chain); forms no better on any measure
  dropped; candidates like the library's (target + seed). Driver (Options::schedule, default, --no-schedule;
  Options::perfFirst, --perf-mode-first: recursion with perfInputs): Accepted normalCost / perfCost / tail / critical,
  ties broken by the other mode's cost, tail, critical path; kept when not cheaper but otherModeFaster (up to
  accuracySlack above) or betterScheduling (tail shorter at no more cost); value-hash dedup keeps better-scheduled ones.
  sopt: schedule line and perf / tail columns. sopt-fx: Variant perfFaster / betterScheduling (notFaster, scheduling
  bucket, max 2, never SOPT_AUTO, not in sopt-found.txt), comments ", performance mode a -> b (amd x -> y) (nv ...), tail
  t -> u", report columns; with --isa / --sass the other mode is measured too (uniforms as compile-time constants at lo +
  0.37 (hi - lo) through specializeForCompiler); a perf-faster variant must be measurably faster there where measured.
  Checked: fxc and AMD's driver issue loads in dependency order (nested mad text order does not matter); test effect:
  (a + b + c + d) * 0.25 -> mad chain "better scheduling", tail 8 -> 4; color + (color - blur) * S * O -> * (S * O)
  "faster in performance mode" 14 -> 10, measured amd 2 -> 2 (AMD's compiler already folds it), nv 3 -> 2. Bench
  (examples, time 10): identical bests (no rates in the examples). Not done: AMD ISA tail (instructions after the last
  s_waitcnt vmcnt(0), needs RGA ISA text per candidate). Corpus A/B (2026-10-08, SweetFX + DisplayDepth + potatoFX, 415
  regions, --isa --sass --backends --time 3, on vs --no-schedule): 21 vs 13 regions with faster variants (new, all from the
  reshaped forms: LiftGammaGain 29-33 x4, saturate(mad(c, 1.5 - L * 0.5, L * 0.5 - 0.5)) nv 12 -> 10, dxbc 9 -> 8, perf. mode
  33 -> 15; Tonemap 40-42 x4), none lost; 6 "better scheduling" variants (FakeHDR 37 / 48 mad chains, LumaSharpen 109 / 127,
  Sepia 15 / 17), 1 more "fewer registers"; search time identical, wall 3100 vs 2041 s (more variants measured, the other
  mode too); all variant files parse (98 / 56).
- Classical rewrites (owner, 2026-10-08: "the regular optimizer tricks before we start superoptimizing"; src/fx/classic.cpp,
  hoist.cpp, blend.cpp; SourceRewrite = line edits under SOPT_<file>_<tag><line>, rewrites take their lines first, regions on
  them give way; with --isa each is measured alone (RGA, the effect's pixel / compute shaders summed, both modes) and kept on a
  gain with neither mode worse; without --isa only the table rewrites with non-constant entries). (1) tables (tag T,
  --no-classic): local arrays of constants indexed at run time -> static const tables; corpus 113 candidates, measured gain
  only Monochrome (58 -> 15 VALU, scratch 19 -> 0; all-constant arrays are folded by fxc and LLPC already). Proposed SweetFX
  LumaSharpen 1.6.0 (tools/sweetfx/: patterns from tables, D3D10+ only; 96 -> 58 VALU, 15 -> 5 fetches without performance
  mode). (2) vertex shader (tag V, --no-hoist): per pixel shader whose passes share one plain void vertex shader, the largest
  region subexpressions constant per draw (uniforms; flat, nointerpolation, D3D10+) or affine in interpolated inputs, costing
  more than ~2 / ~3 add units per component, go to float4 outputs of a wrapper sopt_VS_<PS> (calls the original VS); statements
  whose moved values fold in performance mode switch only with !__RESHADE_PERFORMANCE_MODE__. Test effect 37 -> 6 (perf 11 ->
  4). Corpus (2026-10-08): 112 candidates in 97 effects, 55 kept (best BasicCRT 32 -> 23, perf 23 -> 19; DPX 168 -> 139;
  Deconverge 19 -> 15; anamorpho 32 -> 27), 34 worse without performance mode (cheap affine parts in large shaders), 5 dropped
  for +1 in performance mode only (Phosphor 46 -> 18 but perf 11 -> 12, BaBa_PHDR, AdaptiveTonemapper, FocalDOF, TrackingRays).
  (3) blend stage (tag B, --no-blend-stage; owner's idea): a pixel shader drawing to the back buffer (PostProcessVS, no blend
  state, one return) returning per channel A + B * d (d = the back buffer at its own texcoord, a fetch or a never-written local)
  or min / max(d, X) returns the source: float4(A, B) ONE / SRCALPHA (B scalar, lerp), DESTCOLOR / ZERO, ONE / ONE, ONE /
  INVSRCCOLOR (B = 1 - A), BlendOp MIN / MAX; destination alpha kept; verified with the source clamped and one more 8-bit code
  (the blend unit rounds the source), 10-bit / scRGB failures become guards; regions re-extracted with minOps 1. Test effect:
  2-3 instructions less per pass (the back buffer fetch goes). Corpus: only 2 candidates (Daodan RetroTint screen,
  LightPersistance max): out-parameter outputs (Layer.fx) and color.rgb = ...; return color are not followed yet.
  tools/sweetfx/BlendModes.fxh (owner: a blend mode header for everyone, our own formulas): 27 modes (W3C + image editor
  extras), Blend(mode, b, s, opacity), BLENDMODES_STATE_* + Source_* for the 8 blend-stage modes (+ subtract); SweetOpt forms
  (overlay / hard light without a select: max(s, mad(2 - 2b, s - 1, 1)) * saturate(2b), pin light clamp(b, 2s - 1, 2s),
  exclusion mad(2b, 0.5 - s, s), ...), all within one 8-bit step of the W3C formulas; the full switch 238 -> 218 SPIR-V alu.
  Next (owner): Layer.fx 2.0 with all blend modes, a quad vertex shader (move / rotate / scale), copies as Layer2.fx etc.
  (questions asked: mouse placement, LAYER_BLEND_STATE macro, quad, per-copy size defines).
  Owner (2026-10-08): (3) a rewrite faster without performance mode but slower with it is kept with `&&
  !__RESHADE_PERFORMANCE_MODE__` on every edit (never slower; ReShade defines the macro already, no feature request
  needed): Phosphor 46 -> 18, performance mode stays 11. (4) blend stage also for the last store to an out SV_Target /
  COLOR parameter (`result = SRC;`) and for `color.rgb = ...;` / `color = ...;` right before `return color;` (store ->
  `return SRC;`, the return removed); budget forced to Color8; the back buffer's alpha is kept (the developer checks). Fixed
  on the way: a whole float3 local initialized from the back buffer (no suffix) was never recognized as d. A rewrite that
  drops a texture read (fxstat vmem) counts as a gain at equal cost (report column "reads").
- Easy mode (owner, 2026-10-08: users asked for "a ready file", for newbies; owner: both outputs, settings in the menu that
  default to the safe choices): sopt-fx `--easy` (fx::WriteOptions::clean: the picks written in, no SOPT_ switches; rewrite
  conditions that must stay, __RENDERER__ / performance mode, stay as #if) and `--easy-switches` (allOn: the usual file reduced
  to the picks, SOPT_ALL default 1, no SOPT_AUTO block); fx::easyPicks: per region the variant with the lowest measured (else
  static) cost among faster ones (not notFaster), bit-exact / 8-bit identical / within budget (`--easy-too-exact` adds too
  exact), no problem inputs, no format guard, no #if guard, where measured slower on no vendor and faster on one; rewrites
  `--easy-rewrites none|safe|all` (safe = tables + vertex shader, default; all adds the blend stage). The report and
  sopt-found.txt still list everything. Test fx_easy_mode. SweetOpt.bat: key M (easy, then "keep a switch for each change?"
  Y/N, or expert), key E (easy settings: too exact no/yes, rewrites safe/all/none, reset), MODE / TOOEXACT / REWRITES in
  SweetOpt.ini, default easy; key 2 option 4 picks a GLSL / HLSL file without a Shaders folder (no -I then); file dialog
  lists .hlsli / .frag / .fs / .glsl. cmd gotcha found under Wine: `if A if B (x) else (y)` binds the else to the outer if
  (toggling setting 2 flipped setting 1): use gotos. Owner's 0.6.5 test (Pinball crt-lottes, Turing): "0 of 13 regions have
  cheaper variants" although two were found (held back: assumed ranges, no facts): result lines now say "(needs value ranges,
  see below)" and a summary line names the inputs and menu key 8. sopt-found.txt (owner): pattern, "  ->", replacement and
  "  where ..." on lines of their own; parseLibrary joins a line starting with "->" / "where" or following one ending in "->"
  (library/rewrites.txt stays one line per rule). Window title progress (owner's idea): console::setTitle / titleBar
  ("SweetOpt - [##########] 60%  searching k/n  ~m:ss left", SetConsoleTitleW, xterm OSC 0 elsewhere; "done" at the end)
  and benchkit titleBar in OpBench / TexBench titles. Test builds 0.6.6, 0.6.7; the release (GLSL, easy mode) sets 0.7.0.
- Other GPU families (owner, 2026-10-09: "even if we target one platform we would still like optimizations that help
  other platforms as long as they do not hurt ours"; expert mode shows where variants help and harm; easy mode decides a
  variant that is equal on the chosen card, faster on some, slower on others by how many GPUs of each family exist, from
  the Steam survey read at release time; a "saved" summary): src/fx/platforms (12 families = cost models GCN / RDNA 2-4 /
  Maxwell-Blackwell / Intel Gen7.5-12, shares from data/steam-gpu-share.txt embedded via cmake/embed_library.cmake VAR
  kSteamGpuShare; worldChange = share-weighted % change). sopt-fx costs every accepted candidate per family (Variant::
  platform / compiled / world, RegionResult::targetPlatform / targetCompiled); otherGpus = not cheaper on the chosen model,
  not more, cheaper on some family (not less accurate; max 2, listed after strict / loose; with measurement kept when slower
  on no measured vendor). --all-platforms (menu: asked after the card, ALLPLAT): also optimize() with rdna3, nvidia-turing,
  nvidia-ampere, intel-gen9 (allPlatformModels), candidates merged with costs from the chosen model. easyPicks: otherGpus only
  when world < 0 (no survey data: only when no family gets slower); ties on the chosen cost broken by world. Report: "GPU
  families" table per region (change per family, bold gains, Steam users column). End of run: "SweetOpt saved: N regions in F
  files, cost a -> b (-x%) on <model>", faster / slower families (or "every GPU family (lo% to hi%)"), measured AMD / NVIDIA,
  classical rewrites. Steam survey: tools/site/steam_share.py (MODEL_RULES from build.py + NEAREST: RDNA 1 -> rdna2, GCN 1-4
  -> gcn5, Kepler -> maxwell, Arc -> gen12, Radeon 7x0M / 8x0M -> rdna3, 6x0M -> rdna2; generic "AMD Radeon Graphics" /
  "Intel UHD Graphics" = other), workflow steam-survey.yml (manual + monthly on the 4th; commits the file on main; pushes
  that change the script only print). store.steampowered.com is not reachable from this container (DNS); the workflow log
  is read with mcp get_job_logs (artifact / log downloads go to blob hosts the gh proxy refuses). September 2026: Ampere/Ada
  37.6%, Blackwell 23.0, Turing 9.6, Pascal 4.4, RDNA 2 2.8, RDNA 4 2.4, RDNA 3 2.3, GCN 1.9, Gen12 1.8, Gen9 0.9, Maxwell
  0.2, other 13.2. Run the workflow on main before each release.
- Previous-run reuse (owner, 2026-10-09: "the next run could start with the variants found in the previous run"):
  sopt-fx writes outDir/sopt-cache.txt (blocks "shape <input types>|<target over in0..>", "key <optionsKey>|<searchKey>",
  "cand <accepted text over in0..>", "end"; up to 8 keys per shape, entries of regions not in the run kept). Next run:
  same key = Options::previousOnly (no enumeration / subtrees / cuts / --all-platforms searches, one CEGIS round, the
  cached candidates verified again); same shape, other key = Options::previous (candidates verified again, the cheapest
  passing stage 2 sets seedBound and joins cfg.seeds; RunResult::previousBest). optionsKey = version, model, time and the
  search flags. --no-cache. Pinball crt-lottes (Turing, --time 10): 25 s -> 1.1 s unchanged, same results.
- Articles the owner sends (2026-10-09: "look at them and discuss; some are assumptions we can now prove or disprove"):
  (1) Drobot's ShaderFastLibs (ShaderFastMathLib.h): checked numerically and against our costs, docs/inexact-tricks.md
  (several of its error claims are wrong: sqrt NR0 4.5% not < 0.7%, rcp NR0 5.1% not < 0.4%, rcp NR1 0.26% not < 0.02%,
  atan 1.5e-3 rad not 7e-5 and only |x| <= 1; fxc's acos already is its polynomial); OpBench tests rsqrtnr0 / rsqrtnr1 /
  rcpnr0 / rcpnr1 / sqrtnr0 / acos4 / atan4 (section "Fast approximations"). (2) Bit Twiddling Hacks (the owner uploaded
  the page; graphics.stanford.edu does not resolve here): mostly hardware intrinsics or irrelevant on GPUs; library rules
  exp2(floor(log2(x))) -> asfloat(asuint(x) & 0x7F800000u) and exp2(ceil(log2(x))) -> asfloat((asuint(x) + 0x007FFFFFu) &
  0x7F800000u) (exact on 57M sampled positive normal floats; 197 rules pass) and OpBench pow2floor / exp2floor / pow2ceil /
  exp2ceil. Test build 0.6.8. (3) Lagarde's "Inverse trigonometric functions GPU optimization for AMD GCN" (owner uploaded
  it; wordpress.com does not resolve here): error table verified, fxc counts (acos 11 vs degree 1 8; atan 18 vs odd degree
  5 alternate 9; atan2 24 vs first-quadrant 8), his GCN v_mov-per-constant note = OpBench fma1 2.1 vs mad 4 on GCN;
  docs/inexact-tricks.md; OpBench acos1 / atan5a / atan2q (owner's go). Test build 0.6.9.
- GPT research list (owner, 2026-10-09: "verify, do not take it as gospel"; 57 items, most already in sopt or CPU-only).
  (1) Divisions (done, owner's go): AMD (RGA) and NVIDIA (ptxas) compile c.rgb / y like c.rgb * rcp(y) (one rcp, amd 8 /
  nv 11 both), share one rcp across a / y + b / y and turn x / 3.0 into a multiply (no MUFU), but the static model charged
  full divisions (rdna3 c / y 81 vs 39). Now `divCosts` (expr.cpp; dagCost, nodeCosts, compiledCost): a / b = rcp share
  (CostModel::rcpPart(wb) = Div(wb) - Mul(wb)) once per distinct non-compile-time divisor, shared with rcp(b) itself, plus
  Mul(w); a lone same-width division costs Div(w) as before; enumerator: CostModel::binaryCost for (floatN, float1)
  divisions, a compile-time divisor costs Mul(w) (minOp lowered to Mul for the bound). Bench (time 30, examples + 12
  planted): identical bests and first hits. SweetFX + DisplayDepth (time 3, before / after): 46 -> 45 regions with variants (DPX
  50 RGB_Curve / 2.0 -> * 0.5 was a fake gain), "saved" 2450 -> 1546 became an honest 1845 -> 1309 on rdna3. (3) length(v) < r -> dot(v, v) < r * r: differs only within ~1 float step of the
  threshold (0 of 6 full 4K screens), docs/inexact-tricks.md; not a library rule (exact budgets reject it; 17 corpus uses,
  nearly all in if conditions). (4) E-graph (equality saturation) not needed: the library pre-pass never reached its 256-form
  cap on SweetFX (665 searches, 0.47 forms each). (5) STOKE-style stochastic search: owner's go to try later, behind a flag,
  bench decides. (6) uniform zero guard (if (Strength != 0) around work a uniform scales; for performance mode off): asked.
  Not applicable: wave intrinsics, warp-aggregated atomics, threadgroup / wave size tuning: ReShade FX has none of them
  (owner, 2026-10-09: ReShade only adds features once they have wide real-world support; SM6 wave ops are still new).
  z3 (SMT solver) not installed; integer code is rare in the corpus.
  (2) fp16 / min16float (owner's go for a plan; "the cost models must tell where fp16 math is actually a win"): ReShade 6.8
  writes min16float as min16float on D3D10-12 (SM >= 4), plain float on D3D9, "mediump float" on OpenGL (desktop GL ignores
  precision qualifiers; real half types need GL_AMD_gpu_shader_half_float / GL_NV_gpu_shader5, which ReShade's GLSL codegen
  supports but runtime.cpp turns off: enable_16bit_types = false for GL and Vulkan) and float + RelaxedPrecision on Vulkan
  (RGA gfx1100: identical ISA to float). OpBench (D3D11) family medians, fp16 vs fp32: mad16 -2.9 GCN 5, -2.5 RDNA 2, -1.8
  Gen9 / Gen12 (packed, ~2x); 0 on Maxwell / Pascal / Turing / Ampere / Blackwell / Gen7.5, -0.4 RDNA 4, +0.2 RDNA 3; rcp16
  never cheaper (RDNA 2 10.2 vs 7.8, Turing 16 vs 12); f16round (conversion) GCN 5 3.2, Gen9 16.6, Pascal / Maxwell 23.9.
  Only Barbatos uses min16float in the corpus.
  Step 1 (owner's go 2026-10-09, test build 0.6.10): OpBench tests max16, log2_16, mad16v3 (min16float3 vs mad3v: AMD packs
  pairs, so 3 components should cost 2 instructions) and mix16 (one fp16 fma between fp32 fmas: the conversion cost); a bare
  (float)(min16float)x is dropped by fxc (checked: harness compiling every test with Microsoft's d3dcompiler_47 under Wine,
  scratchpad f16/harness.cpp, all 182 compile); fxc packs OpBench's 8 scalar chains into float4 registers, so the packed fp16
  rates are for pairs. HalfCosts per model (ops.hpp halfCosts / halfOpCost / halfConvertCost, provisional): GCN 5 packed,
  RDNA 2 packed (transcendentals 130%), Gen9 ALU 60%, Gen12 ALU 55% (transcendentals 115%), Turing transcendentals 133%,
  RDNA 3 / 4 / Ampere / Blackwell no gain, Maxwell / Pascal / Gen7.5 / GCN 4 at 32 bits (no cost, no conversions); one
  plain instruction per converted component until mix16 reports arrive. Steps 2-5 (fp16 evaluator with half / float / mixed
  profiles, half variants with conversions at the region's edges in the family table, D3D10-12 only output, corpus A/B +
  sopt-timer on the owner's NUC) follow. (6) uniform zero guard: on the list (owner).
- 2026-11-03 (owner: B-spline timing on D3D9 through the Test Host, card choice, two-add rule). sopt-host --gpu <part of the
  name> (run-bench.ps1 -Gpu): D3D9 lists only cards with a monitor attached, so no D3D9 on this PC's UHD 630; Vulkan
  there fails under ReShade (VK_KHR_maintenance5, driver 31.0.101.2145). Add-round removed: rules out of
  library/rewrites.txt, needsPrecise variants no longer written (details and pixel check: docs/inexact-tricks.md).
  An earlier reading "two adds win by 72 us on D3D9, new B-spline -130 us" was false: the round had been cancelled.
  B-spline, original against tex2D + round() without precise, us at 3840 x 2160, alone / + 400 mads: 1660 D3D11 0 / -64,
  D3D12 -3 / -66, D3D9 -2 / -57; 630 D3D11 -442 (-10%) / -696, D3D12 -812 (-15%) / -902. Hidden math table:
  docs/texbench/FINDINGS.md. Quirk: run-bench's screenshot of the first preset can show the image without the effect
  (seen on the APIs where the pixel check passed); its timing is not affected. A check belongs in a later preset.
  Scaled forms against round(): docs/inexact-tricks.md. OpBench / StageBench check precise on every run (owner:
  "precise seems to mean anything but"; opbench/precise_check.hpp, `# precise forms:` in the CSV, D3D9 / 10 / 11 pixel and
  compute / 12, no Vulkan or OpenGL: they need SPIR-V or a GL context). GTX 1660: D3D9 wrong (all forms), D3D12 wrong
  (float2 in one line only), the rest right. UHD 630: D3D10 wrong (all), D3D11 and D3D12 right, D3D9 not run (no monitor).
- Pattern / dither search (owner's idea, 2026-10-02, out of scope for sopt): search for cheap functions
  that make good noise or dither patterns. Owner invented the frac(dot(coords, k)) dither in late 2011 /
  early 2012 (Valve and Øyvind Kolås' "a dither" (2013) came up with similar ones).
- Precomputing equivalent instruction forms per input domain to prune the search
  (only one representative per equivalence class needs to be enumerated).

## Audit fixes (2026-11-05)

- Report intake: a failed download stays for the next run (it used to count as junk and was deleted); a ShaderInfo report no
  longer reads the previous report's header (first in a run: crash, upload lost; after a StageBench report: `-ps` in its
  name); one broken report no longer loses the rest of its zip; a zip that unpacks to over 200 MB is junk.
- classify now checks every row (rows_ok) and rejects a report with a mail address, a link, or a GPU / driver field that is
  not a plain name (hardware_only). A row gen_expected.py could not read stopped the workflow before its delete step, so one
  such upload blocked every later report. All reports in docs/ still pass (the 27 oldest OpBench files have the
  pre-header format, which the intake has not taken for a long time). Limit: a short invented name or a note in a row gets through.
- DROPBOX_FOLDER has no default any more (repository variable /Reports). `quote()` uses single quotes on POSIX: double
  quotes still ran $(...) in a file name. `--isa` rewrite check: `2>/dev/null` kept the command from running under cmd.exe.
- fx_main.cpp: measureRewrites and writeAndCheck out of main (moved, not changed); sopt-cache.txt reading / writing and
  culpritSwitch moved to fx/variants.cpp, with tests. culpritSwitch now strips CR: on Linux "#endif\r" did not close its #if.
- `--stoke` removed (owner: the bench found identical bests; src/search/stoke.cpp is in git history).
- bench/logic: 10 problems (any / all of 3 and 4, || and && chains, min / max chains). 30 s each, rdna3 and nvidia-ampere:
  --library-regroup and --fp-coincidence give the same best cost as neither on every problem. max4 and minabs3 have nothing
  cheaper with or without them.
- Corpus A/B of the same flags (19,868 regions, 1 s per region, two runs without flags, one run per flag). Total cost about
  1,036,000. Run 1 vs run 2: 56 regions differ, 24 cheaper (186), 32 dearer (155), total -31. --library-regroup vs each run:
  53 / 65 differ, 19 / 29 cheaper (205 / 189), 34 / 36 dearer (107 / 122), total -98 / -67: about the noise, with a few real
  finds (MaskGlowAdvanced.fx:752 81 -> 66, also WinUaeMaskGlow.fx). --fp-coincidence vs each run: 148 / 150 differ, 64 / 69
  cheaper (386 / 317), 84 / 81 dearer (436 / 398), total +50 / +81. Wins neither other run found: VirtualResolution.fx:130
  82 -> 58, SharpContrast.fx:421 62 -> 41, PD80_00_Blend_Modes.fxh:134 253 -> 241. Why it loses is not known yet; a slower
  search within the time limit is only a guess. Owner's decision: both stay off by default; --fp-coincidence is a good idea
  but flawed and fixing it comes first; --library-regroup rarely finds anything, revisit later or replace it. The goal is the
  most optimal shaders, not a shorter sopt run.

## Search flag investigation (2026-11-05)

- Correction to the A/B above: it counted regions with assumed ranges, whose variants are never written. Written regions
  only: --fp-coincidence wins 22 (saved 93), loses 16 (added 44); --library-regroup 0 wins, 3 losses (12). The big wins
  (VirtualResolution.fx:130 82 -> 58, SharpContrast.fx:421) are in regions with assumed ranges.
- Why --fp-coincidence lost: its zero points replaced random test points, so the last two test points (the top-down
  lookup points) were often zero points, where many stored values are equal; each lookup checks at most 64 candidates
  and missed the right operand. Fix: the zero points come on top of the random points, from their own generator.
  Locally (1 s) this restored all four written losses (StageDepthPlus.fx:521 25, SunsetFilter.fx:79 25, Transform.fxh:19
  62, PD80_06_Film_Grain.fx:230 23), kept AdaptiveTonemapper.fx:249 141 and VirtualResolution.fx:130 58, and lost three
  of the old flag's wins (FlexibleCA 85, DepthAlpha 44, SharpContrast:421 41; probably found through the other lookup
  points by chance).
- Found on the way, in the default search: a CEGIS restart drops the candidates that already passed stage 2. Keeping
  them was never worse in 45 runs (9 regions x 5 seeds), better in 4. And the seed alone moves results as much as the
  flag (Zenteon_TurboGI.fx:492 56 / 77, Halftone.fx:79 25 / 39): the lookup points after a restart are counterexamples.
- New flags to measure (corpus): --fp-more, --keep-survivors, --full-restarts, --td-random-points, --td-spread,
  --td-pairs N, --seeds N (each seed starts from the earlier seeds' finds, as a later run does from sopt-cache.txt).
- Corpus A/B (2026-11-06 / 08, 1 s per region, written regions where two runs without flags agree; the two runs
  without flags differ in 23): --seeds 3 wins 69 (804) / loses 7 (16); --full-restarts 31 (315) / 8 (13);
  --keep-survivors 28 (304) / 1 (4); --fp-more 13 (108) / 26 (80); --fp-coincidence (fixed) 12 (98) / 5 (11);
  --td-spread 10 (44) / 2 (4); --td-pairs 3 10 (70) / 28 (186); --td-random-points 2 (5) / 10 (59). Together
  (--keep-survivors --full-restarts --fp-coincidence --td-spread) 44 (376) / 14 (24): the fixes overlap. With --seeds 3
  on top 92 (1055) / 17 (34); --seeds 3 vs the four alone: 68 (735) / 20 (63). Owner: --keep-survivors and
  --full-restarts default; find the cause behind what more seeds find. (The older plain runs were not comparable:
  PR #110 removed the two-add round trick, e.g. Dither.fx:127 148 -> 68 is gone.)
- Verification hole (2026-11-08): --seeds 3's cost-0 "wins" were wrong variants. Smart_Sharp.fx:690-692 (a ring marker,
  0.004% of the screen) as 0.0 "bit-exact"; DLAA_Plus.fx:363 (a full stop drawn in a box) as Out "more accurate": no
  stage-2 / V1 point landed in the window (more seeds: more chances that none does). Fix: comparison boundary points
  (verify/points.cpp boundaryPoints, in every verification point set): from random starts each comparison is flipped by a
  scan along an input it depends on (zoomed in on the closest approach), the point stays for the next comparison
  (several conditions together), plus the floats on both sides of each boundary and 32 points spread over the windows
  found (the lit pixel inside a character box is floor steps, not a comparison). Both regions now: no variant / 176.
  Corpus after the boundary points (2026-11-08, runs 42426859864 / 42426865135 plain, 42426870969 --seeds 3): plain vs plain
  4 wins / 9 losses (noise); the earlier combo run vs plain 37 regions dearer now, e.g. 11 Smart_Sharp box tests whose
  "variant" ignored dy (all(abs(d) < float2(0.002, 0.009))): rejected now. --seeds 3 vs plain: 58 written regions cheaper
  (-415), 12 dearer (+38): seeds' wins are mostly real search misses.

## Reports 2026-11-07 (GT 1030, 0.10.5, driver 582.78)

- OpBench / StageBench: nvidia-pascal, no differences; tput drift 30% as before on this card.
- precise check: D3D9 wrong (round, floor-frac, float2 round), D3D10 / D3D11 pixel and compute / D3D12 right
  (GTX 1660: D3D9 wrong, D3D12 wrong for the float2 form only; UHD 630: D3D10 wrong).
- Small tables (fma per lookup, x8): texture 11.1; best forms 6.0 (packed 4 x 4, "Bayer packed", packed int), Bayer add 7.7
  (4 x 4 and 8 x 8; 1660: 2.0), 2 multiplies 8.6 / 9.3 (1660 2.8 / 3.7): Pascal's integer multiply is not full rate, so the
  bitsearch decoders win less. R2 3.0, IGN 5.2. static const 54 / 109 / 190 (4 x 4 / 8 x 8 / 16 x 16), cbuffer the same.
  1D noisy index, 16 / 32 / 64: const 14 / 27 / 47, select tree 19 / 37 / 76: on Pascal the select tree loses to a static
  const table (1660: tree 6.9 / 18 / 39 wins). 2D 4 x 4: select 23, const 54. 1D 64 smooth index: const 3.7, texture 10.4.
  3D 4^3: const 11 (slow colors) / 103 (noisy), texture 17. Owner (2026-11-08): keep classic.cpp's tree on all
  NVIDIA, Pascal too: up to 32 entries the tree is at most 1.4x the const table, the const table up to 2.3x the tree
  (2D dither index 4 x 4: const 54, tree 23), and the index pattern of real tables is not known.

## Report 2026-11-08 (RX 580, Polaris, GCN 4, 0.10.0, driver 31.0.21924.61)
Second GCN 4 card, first GCN 4 StageBench. Float tests equal the RX 590: only 9 of 156 cs tests differ, all integer / barrier ones, and the
integer ones are a changed base test (the RX 590 report is OpBench 0.6.0, base ixmul; now int). Against Vega 7 again 33 of 156: sin / cos 16.5 vs
10.6 (so the branch tests built on them too), fp16 = fp32 (mad16 -0.07 vs -2.9). Confirms the earlier estimate: a GCN 4 model = amd-gcn5 with
sin / cos ~1.6x and fp16 at fp32 cost (still needs the owner's go; RX 580 / 570 are about 1.5% of Steam and map to amd-gcn5 today).
Open item 10's pair: shladd5 8.3 (fxc's imul x, 5) vs shladd5-od 4.15 (shift + add) in cs and ps: fxc's imul costs twice the code as written here;
Renoir ps has 1.93 for both. ps = cs apart from the array tests. vs differs in 24 tests (mul +1.9 vs -1.4, normalize 19.0 vs 11.4, any / all): not investigated.
fp32 6.14 TFLOPS, ps 6.14, vs 4.67 (drift 6.7% on ps / vs); TexBench 150 s, 171.7 GTexels/s, 43.0 GPixels/s, 214.9 GB/s (0.87x the RX 590, as the clocks).

## Cause of --seeds' wins (2026-11-08)
followsExact compared the largest error over 4096 random points: x % c is off by a whole period only just below each multiple, so one point decided
whether the accuracy rule was on, and that depended on the seed (Timer % 1000: seeds 1, 1000004, 6, 7 off; 2000007, 5, 8 on). --noise-share: over 1% of
the points must be far off. Second cause: a run never builds on its own finds (--refine N). Corpus, written regions, against two plain runs that agree
(plain vs plain: 4 cheaper / 9 dearer): --noise-share 22 cheaper (-298) / 3 dearer (+13); --noise-share --refine 3 52 (-396) / 8 (+25); --seeds 3 58 (-415) /
12 (+38). --seeds 3 vs --noise-share --refine 3 directly: 34 / 31 regions (292 / 288), level. Regions that need value ranges: --seeds 3 still clearly ahead
(115 / 14 against 41 / 31 for --noise-share --refine 3). Not explained yet. Small regions still seed-dependent: Border.fx:58 (10 -> 5), Clarity2.fx:297 (13 -> 8).

step() is two-valued (2026-11-09). Clarity2.fx:297 `a * (1 - s) + s * b` with s = step(...): seeds gave nothing, 8, 9 or 10, independent of the time limit (0.2 s = 5 s). Every candidate was "less accurate" and passed only if no random point hit a cancellation (a's range was [-7588, 6982] from interval blow-up). A .sopt copy, 8 seeds each: wide range with s continuous 8 / 9 / 12; s grid 1 (wide or unit range) `mad(b, s, mad(a, -s, a))` 9 bit-exact on all 8; unit range with s continuous `lerp` 8 on all 8. Range of step() now has grid 1. Not done: the blow-up itself, sign() ({-1, 0, 1}), float(bool).

## Tighter ranges for values that repeat a variable (2026-11-10)
Clarity2.fx:297: sharpMin in [-7588, 6982] where the true range is about [-3.6, 93]. Two causes: lerp was bounded as a + (b - a) * t (a counted twice; [0, 1] gave [-1, 2]; now the 8 corners, exact) and interval arithmetic treats each use of a variable as independent. `Extractor::splitRange` (leaf ranges only): up to 3 most-used scalar variables, 64 pieces each (or each grid value), intersected. Same value = same variable, access chain and reaching definitions. Not split: whole-vector loads, values through a call's arguments, anything using a variable stored inside a loop around the load. Other range() users (proofs) do not get it.

## --seeds 3 vs time, and mod's range (2026-11-10)
Corpus at equal total time, written regions: --seeds 3 vs --time 0.03: 26 / 58 regions (seeds better / time better); needs ranges 85 / 46. At 0.01 s
many corpus "misses" are only the time limit (UniqFX_ConditionalUIMask.fx:1502 clamp -> min: found at 0.005 s locally, not 0.003; CI runners are
slower). At 0.1 s: --seeds 3 vs plain 41 / 18 (written), 78 / 28 (needs ranges); plain 0.1 vs 0.01: 2263 / 2212 written, 42283 / 41816 saved.
Same commit twice at 0.01: 2212 / 2214 written, 41816 / 41826 saved, packages within +-2 regions / +-240.
VHS_RA.fx:111: --seeds 3 gave 224 -> 1 (`look.x`, the jitter term dropped), class "too exact", written behind SOPT_TOO_EXACT. Cause: fc =
mod(float(FrameCount), 7.0) with `#define mod(x,y) (x-y*floor(x/y))` had range [-2^31, 2^31], where the original's own float math is noise and a
point with small fc decided. `modRange`: x - y * floor(x / y) is [0, y] plus |x| * 2^-22 (float rounding; [-512, 519] here). Now 224 -> 209.
Still open: a candidate can pass as "too exact" wherever part of a wide domain makes the original noisy.
0.10.11 at 0.1 s: 2265 / 42298 (plain 0.10.11-less 2263 / 42283, noise). Plain 0.3 s (= --seeds 3 at 0.1 in total time): 2292 written / 42550
saved vs --seeds 3 at 0.1 2277 / 42722; per region (seeds vs 0.3) written 31 better (459) / 61 worse (215), needs ranges 78 (336) / 50 (172).
Most of the gap is time (ReShade.fxh:105 13 vs 16 and SharpContrast.fx:298 48 -> 28 found every time at 0.3 s).

## --exact-undefined, and lerp exact at t = 1 (2026-11-10, owner's go)
Glitch.fx:109 (rgb2hsv, rgb from a sampler parameter: assumed [-1000, 1000]): 151 at 20 s with the default seed, 139 with seed 1000004
(the DH effects, rgb known [0, 1], always 139). The 139 form fails at rgb = (-45.48, -1e-10, -606.31): lerp(c, y, step(c, y)) is
c + (y - c) = 0 in float, so s = d / (q.x + 1e-10) stays finite; real math gives y = -1e-10 and a division by zero. Whether a seed's
points hit that point decided the result. (A likely [0, 1] from the name does not apply: regions that compare take no name guess.)
Two changes: the exact evaluator's lerp returns b at t = 1 (in double, a + (b - a) lost 1e-10 next to 606, so "exact" was a finite 6e15);
--exact-undefined (Budget::exactUndefined, Options::exactUndefined): points where exact math is not finite are don't-care in verification
and in the enumerator, like points where the original is not finite. Glitch.fx:109 with the flag: 139 on seeds 1 and 2.
Corpus 0.1 s: lerp fix alone (0.10.11 -> 0.10.12 plain) 2265 -> 2268 written, 42298 -> 42332 saved, written 17 / 16 regions, needs ranges
25 / 18 (noise level). --exact-undefined vs 0.10.12 plain: 2268 -> 2270, 42332 -> 42327; written 21 (74) / 16 (58), needs ranges 22 (182) /
12 (39): the DH rgb2hsv regions 151 -> 139. Parse failures 0. Other seed wins traced: NightVision.fx:26 (268 "less accurate" with seed 1:
one near-cancellation point, dot(c, w) + 0.5 * hash ~ 0, fails only under gpu+ / gpu-), Sketch / PiecewiseFilmicTonemap / cMath (step or frac
of a large argument: whether points land near a jump). Questions to the owner on both.

## Jump and cancellation points, --exact-undefined default (2026-11-10, owner's answers: fixed points, jump points yes)
0.10.13: makeRandomPoints adds boundaryPoints of two more kinds, from fixed generators (the same for every seed): Jump (floor / ceil
/ round / trunc / frac change their integer part) and Cancel (add / sub / mad / dot cross zero; a flip across a jump of a hash is
rejected: |v| at the boundary must be <= 1e-4 of the scan's largest; with no crossing, the input keeps its closest approach and the next
input goes on from there). Budget::jumpPoints / cancelPoints, --no-jump-points / --no-cancel-points. --exact-undefined default
(--no-exact-undefined). test_eval's fmod check: at a jump fxc's form is one period off C's fmod (found by the jump points at once).
NightVision.fx:26 stays seed-dependent (268 "within budget" on 4 of 6 seeds): its failures are at iGlobalTime ~ 3.75e6 where the
candidate's reassociated sin argument changes the hash noise itself, not a cancellation.
Corpus 0.1 s, same build: off 2267 / 42345; jump only 2268 / 42269 (written 8 / 15, needs ranges 18 / 9: neutral; ReShade.fxh:105 13 vs 16
is timing, the region has no jumps); both 2252 / 41983 (cancel vs jump only: written 9 (13) / 40 (246), needs ranges 22 (66) / 122 (1947)).
Cancel losses checked: SuperDepth3D.fx:4545 / 4547 (cursor SDF, `> 0 ? 1 : 0`): without the points a constant 0 was accepted (no point
inside the cursor): a real bug caught. dh_anime.fx:661 lerp(black, color, m) for color * m + (1 - m) * black: at color 0, m 0.99966 the
lerp's black - m * black cancels (2e-8 abs, 1e-4 rel; the original's (1 - m) * black is exact, budget rel 1e-6 intermediate): less accurate
by the rules, passed before only because random m rarely lands that close to 1.

## UHD 770 reports (2026-11-10, via the owner)
UHD Graphics 770 (Xe-LP, driver 31.0.101.4502), first OpBench / StageBench / TexBench of the card: OpBench family intel-gen12, 0.71 TFLOPS
(fp16 min16float 1.33), drift 7 / 17 / 13%, 73 s; differs: gsread4 14.0 (8.2), arraywrite 173 (8633). StageBench ps / vs 25 s each, drift 15%;
ps fp16 1.86x, vs fp16 = fp32 (0.70); ps differs: ddx / ddy 6.3 (3.6), the max ops ~10 (7.4), scale2 0.8 (4.0); vs: ilp1 / ilp2 4.9 / 4.5
(7.8 / 7.1). TexBench drift 35%, 179 s, 23.9 GTexels/s. ShaderInfo -3. Gen12 holds; expected.hpp regenerated.

## Output budgets, ranges, reflect / transpose (2026-11-11, owner's go)
Output budgets (plan in local notes; WIP branch output-budgets stage 1 ported): the pixel shader runs symbolically
(CallScope's entry mode: parameters stay inputs, the SV_Target / COLOR out parameter at the end, several returns as
selects; variables stored in loops or switch cases are not followed and stay inputs, loopFree checks that nothing there
depends on the value). The value is kept with its own expression plus a perturbation input (sampling it apart from the
other inputs, stage 1's way, made 2754 of 3446 values "not looser": combinations that never happen). Budget: the largest
abs e (bisection on scale 2^-k) keeping the output within an eighth of a code (16F 2^-13 rel; plan step 4's share),
tightest over every pixel shader reached, strict (vsExact off). A composed final check was built and dropped: with the
value sampled jointly it would refuse what the derivation allows. Work limit 200000 collect steps per build (PD80
Selective Color took > 300 s), fold memo in CallScope (reads that see the same stores share one value). The codegen now
records the block after a switch (it counted as unknown, with everything after it). Reach, main package: 102 regions
(was 3); listing 102 s -> 705 s. Blockers by value: used in a loop 19535, helper with switch 5810, bool / int variables
~9000, parameter changed under a condition 4486, blending / sRGB 3948, too large 3900, not looser 2250.
Ranges ("needs value ranges", root causes traced through calls and call-site arguments, package set 2, per attempt):
written in a loop ~26k, texture reads ~12k (float formats), preprocessor definitions ~4.8k, division / pow ~4.5k,
uniforms without ui range ~1.5k. Float render targets now get the union of what their writers return (+0): 1856 ->
1846 (main), 1581 -> 1558 (set 2) unknown inputs. Tried and dropped: loop-carried variables by interval iteration
(trip bound x stores, or until stable, 256 steps): 1558 -> 1551 at 10x the listing time; per variable most ranges are
lost inside the body (float texture reads, divisions), not by the loop.
Corpus 0.1 s, output budgets on (43050247655) vs --no-output-budgets (43050257523), package 18 left out (cancelled at the
120 min job limit with them on; now 300): written 1402 -> 1490, saved 23762 -> 26647; per region written 102 better (3547) /
10 worse (290), needs ranges 16 (203) / 4 (17). Job time 695 -> 893 min in all.
After the speedups (sample points once per pixel shader, bound once per value, bisection on 1024 points), all 44
packages: on (43143435165) vs off (43143442457): written 2293 -> 2395, saved 42431 -> 46392 (+9.3%); job time 712 ->
750 min in all, package 18 (RSRetroArch) 41 -> 60 min.
The losses (21 written regions, 344): time-limit noise (ReShade.fxh:105 16 at 0.1 s, 13 at 1 s in both modes; NightVision
at 1 s the same or better with them on), seed luck (GuestCRT.fx:572 flips the other way locally), and VHSPro.fx:1607,
where off wrote `ns` alone (cost 0, "too exact"): the film grain hash dropped. The noise guard looked at the whole sum
only (grain <= 0.1 next to ns up to 200: error 0.05% of the range). Fix (owner's go, 2026-11-12): followsExact checks
every part too (--no-noise-parts), a part also off by 0.1% of its own size (1.0 + x * 1e-7 is rounding, not noise).
First version (both rules off on a noisy part), corpus on (43264440913) vs off (43264446572): written 2409 -> 2408, saved
46688 -> 46308; lost real wins (Clarity2.fx:303 lerp -> mad, phosphor 0.5 * rcp(1/3) * 2 -> 3, PD80 Posterize,
CurvedMonitor) and rightly refused CRT-NewPixie.fx:246 (304: the hash's input rewritten, error 0.015 = other noise).
Now (owner's go, option C): a noisy part turns "closer to exact" off and lists its nodes (Budget::noiseNodes); the error
scale restarts at |value| there, so the hash's inner terms (x 43758) no longer loosen the budget. Locally: the four wins
back, VHSPro refused, CRT-NewPixie 308 at error 6e-8 (the noise kept). cuts / generalize clear the list (other target).
Corpus (43326705987 vs off 43264446572): written 2409 -> 2412, saved 46688 -> 46722, 671 vs 712 min. Written: 20 better
(181) / 39 worse (165); GloomAO.fx:479 (11 vs 17) is the same locally (CI timing). Open: phosphor-mask-calculations.fxh
(package 17, ~10 regions, ~4-36 each) loses its exp-argument rewrites; the original is off by 1.55e35 at overflow-sized
values, so a part looks like noise though it is rounding amplified by exp (not checked: source not local).
Checked (CRT-Royale, package 17): the noisy part is frac(x_adj * 3.0 - 0.5) (triangle_wave), x_adj derived as
[-2.15e9, 0.5] (texcoord * a frequency factor from rcp of uniforms). At such values float frac is garbage, so the guard
is right for that range; the old wins (401 -> 365 etc.) passed only because frac carried x_adj * 3's huge error scale
(the CRT-NewPixie flaw). A realistic x_adj (thousands) would not be noise: a range problem (divisions), not the guard's.
Review of the branch (2026-11-13), each confirmed with a small effect, fixed, tested (fx_output_budgets,
noise_parts_skip_integers; output budgets had no test before):
- Output budgets, math that repeats: abs(frac(v * 64.0) - 0.5) is the same at v + 1/64, + 1, + 64, and the search for
  the bound moves v by powers of two: v got a budget of 64 and 0.0 was written as proven. Fix: a fourth pattern, a random
  share of e per point (the same shares for every e). frac alone was saved by the jump points, a triangle wave is not.
- Output budgets, discard: what decides a discard is not in the returned value (float m = v * 2.0 - 1.0; if (m < 0.0)
  discard; gave v 0.25). Fix: none in a pixel shader that has a discard or calls a function with one (Function::discards).
- Output budgets, a helper called more than once: the one perturbation moves every call's value together, so
  lum(a) - lum(b) never changes (lum's sum got 1024). Fix: none when the value's function is reached by more than one
  call path. Better later: one perturbation per call.
- Noise parts: a uint node is its bit pattern in the float32 evaluator and its value in the exact one, so every region
  with integer math counted as noisy (PD80 Posterize's float(asint(pixel_size - 1u))). Fix: uint nodes skipped.
- Float render-target ranges: a one or two channel target reads 1 for alpha: the range now holds 1.
- ui_min / ui_max and int constants (whole-code review, the same day): `signed ? as_int : as_uint` is one ?: of int and
  uint, so both sides are uint: ui_min = -1; ui_max = 1 on a float uniform gave the range [1, 4.29e9] (CRT-Royale's
  phosphor_offset_x; the "derived" [0.5, 2.15e9] of center_offsets_x), a negative int constant 4.29e9. Every region
  reading such a uniform was verified on the wrong values. Fix: each side as double; test fx_ui_range_negative_int.
- Casts in ranges: a chain's cast kept the source range. uint u = uint(Shift), Shift from -4 to 4, stayed [-4, 4] (a
  negative int wraps to 4.29e9). Fix: to bool = 0 or 1, a negative float to uint = 0, a negative int to uint = the whole
  uint range, a uint above INT_MAX to int = the whole int range. An out parameter of a helper was labelled "vertex shader".
  Tested fine: ranges after inout / out calls, loop-carried variables (assumed), int counters.
Open, the owner's call (2): acos / asin / atan / atan2 / float % are built as fxc writes them (polynomials, frac form).
  A variant of such a region prints that expansion, with no API condition: on Vulkan / OpenGL the original is the
  driver's own acos (GLSL.std.450), so the variant is fxc's polynomial there, up to 6.8e-5 rad from the original while
  listed "within budget" (rel 1e-6). ac1.fx: acos(uv.x) * K + .. -> mad(K, mad(sqrt(1.0 - abs(uv.x)), mad(abs(uv.x), ..
  Suggested: such regions' variants only while __RENDERER__ < 0x10000 (the region's guard), none in easy mode.
Corpus with the six fixes (43358036217) vs before them (43326705987): written 2412 -> 2402, saved 46722 -> 45499, 678
min. Written: 45 better (234) / 39 worse (1533), and the worse ones are what the fixes were for: variants written
before under an output budget of 4096, e.g. FilmGrain2.fx:65 / 72 / 79 / 86 and PD80_06_Film_Grain.fx:230.. (Perlin
noise: n001 = dot(grad001, pf - ...) -> 0.0, "proven"), VHS_RA.fx:104 (step(c, sin(..)) -> c).
Read in that review, nothing found: ir/eval.cpp, verify/exact.cpp, verify/verify.cpp, verify/bound.cpp (the interval
proof), the driver's stage 2 / V1 / V2 flow, the printer (expr.cpp), the variant writer (variants.cpp), hoist.cpp's
degrees; a window does not inline a temporary across a store to what it reads (tested).
Open, the owner's call: a pixel shader input whose vertex shader value has no known range falls back to the TEXCOORD
convention [0, 1] (frontend.cpp, entry()), also where the vertex shader plainly computes something else (CRT-Royale's
viewport_frequency_factor : TEXCOORD1 = content size / triad width, listed as [0, 1]).
Seen, not changed: followsExact evaluates each part separately (quadratic in nodes, on every optimize call; one pass
over all nodes would do); a texture shared by name with another effect file can hold what that effect writes; an output
budget treats an intermediate render target as the output (later passes may amplify), and its variants are no longer
8-bit identical (1/8 code at the output); boundaryPoints takes the first 64 comparison components only; loopFree's
call scan starts at the first statement's seq (a call inside the first statement is before it); obStat is still in.
Integer / and % (owner's go): the U rewrite takes 14 of 37 proven lines in package set 2; the rest have a float division
on the line (the count match fails) or macros. Matching operators by the division's column failed: a binary op's
location is not its left operand's start (sum += i / 2: column 14). Done instead (2026-11-12, owner's go): lines with
float divisions too match operators to divisions by order (intDivisions records float ones, isFloat, and seq); text and
emission order agree unless a division sits in another's right operand, so every right operand must be readable and
hold no other operator. Package set 2: 14 -> 20 of 37 proven lines (Zenteon_ATA: floor(i / 3.0), int(uint(i) % 3u)).
Still not: macros on the line (FRAME_MOD, BUFFER_SIZE, mod()), a division in a right operand (DINN's x % 3 inside
/ (...)).
Integer math otherwise left for now (owner, 2026-11-12), why: the other skipped integer statements (int2 / int4 math,
results that stay integers such as PCG hashes, integer min / max; 172 in package set 2) are mostly 1-3 instructions
with nothing cheaper; they need vector integer ops, integer region results and GLSL's strict int / uint conversions in
the printers. Revisit if effects turn up where integer math is a real share of the cost.
reflect(i, n) as fxc writes it (mad(-(d + d), n, i)); mul(transpose(constant matrix), v) = mul(v, M) (GTU's YIQ macros).
Derivative hints (owner): a "Hints" section in sopt-report.md for every ddx / ddy / ddx_coarse / ddy_coarse. StageBench ps,
84 reports, medians in mad steps: plain = coarse everywhere (82 / 83 of 84 within 10%); fine vs plain: Turing 8.0 vs 23.8,
Ampere / Blackwell 20 vs 47, Fermi 7.0 vs 14.4; AMD (GCN 5, RDNA 2, TeraScale 2) the same; Intel ddx_fine the same, ddy_fine
10.4 vs 4.1 (Gen9), 10.2 vs 6.3 (Gen12), 49.5 vs 3.9 (Xe2). Not a variant: fine and coarse give different results.

## amd-gcn4 (2026-11-08, owner's go)
amd-gcn5's table with sin / cos 32 (measured 16.5 = twice rcp, RX 580 and RX 590 alike; 10.6 on Vega), no HalfCosts entry (fp16 = fp32) and fuse bits only bfi / bfe (or3, and_or, add3, lshl_add, add_lshl are GFX9 and measure as separate steps). Cards: RX 4[6-9]0, 5[5-9]0, 640; GCN 1-3 (R7 / R9) use it as the nearest measured family. Steam share follows at the next steam-survey cron. fxc's imul for (x << k) + x on GCN 4 (open item 10) is not modelled yet.

## fxc X3556 "integer modulus / divides may be much slower, try using uints" (2026-11-08)
Tested on the existing reports (udiv / umod / idiv / imod, variable divisor, units with mad = 4; 162 cs, 83 ps, 84 vs reports). imod / umod median 1.17 cs, 1.15 ps, 1.16 vs. By family (cs): RDNA 2 / 3 / 4 1.3, Ampere / Ada / Blackwell / Turing 1.2, Xe2 1.2, Pascal / Maxwell 2 1.1, TeraScale 2 1.5, Gen6 1.6; no difference on Gen7.5 / Gen9 / Gen12 and Maxwell 1 cs. So true on most cards, but +15-30%, not "much". The division itself is the cost: umod 34-140 units.
DXBC has only udiv: int adds imax for abs (one per variable operand), ineg, and for the sign, movc. x % 7: 1 instruction vs 5. Constant power of two: uint x % 16u is one and, int x % 16 is 5 (and, imax, and, ineg, movc); x / 16 ushr vs 6. OpBench has no constant-divisor test, so that case is DXBC only, not measured.

## Division candidates (2026-11-08)
Exactness on the CPU, float32, every d in 1..4096, rcp up to 3 steps off: uint(float(y) * rcp(float(d))) is wrong already at y = 41 (d = 41); uint((float(y) + 0.5) * rcp(float(d))) is right below y = 1,051,900 (so y < 2^20).
OpBench 0.10.6 adds: constant divisors (umodc16, imodc16, udivc16, idivc16, umodc7, imodc7, udivc7, idivc7), signed power-of-2 forms for any int (idivs16, imods16) and, for a dividend below 65536 (base uhi): udivs / umods, udivs7 / umods7, multiply and shift (udivm7, umodm7), through float with the +0.5 (udivf7, umodf7, udivvf, umodvf). --skips counts integer divisions per kind ("count: ...").

## int to uint, count of integer divisions, --parts-always (2026-11-09)

Range analysis follow-up (same day). Integer `%`, `<<`, `>>` and truncating `/` now have ranges (`intModR`, `intShiftR`, `intDivR`;
an operand the type cannot hold counts as the whole type). On their own these proved nothing new: in the 6 packages with 78 of the
101 unknown signed divisions, 16 of 73 distinct lines were proven before and after. The missing facts were the leaves.
Checked in ReShade's runtime.cpp: framecount is `unsigned(_frame_count % UINT_MAX)`, a bool reads it as 0 / 1 alternating;
random is `min + rand() % (|max - min| + 1)`. Ranges: framecount [0, 2^31 - 1] as int (owner: never negative is fine, 172 days
nonstop at 144 fps), [0, 2^32 - 2] otherwise; random [min, min + 32767], `max` ignored because `BUFFER_WIDTH*BUFFER_HEIGHT` is
only seen at sopt's placeholder size. With both: 32 of 73 proven. Still unknown there: value from a slider or pixel size
(CMYK 12, dh_uber_rt 9), Floyd-Steinberg error (really negative, 5), function parameters, tex2Dsize.
Owner's go. Classic rewrite (intDivRewrites in fx/classic.cpp, switch U, D3D10+ only: shader model 3 has no integers, ReShade writes uint as int there and fxc has no power-of-two path). Written only where the dividend is proven >= 0 and the divisor >= 1 from known ranges (none assumed or likely), every / and % on the line matched one to one. fxc ps_5_0: int / 16 is 8 instructions, int(uint(i) / 16u) 3; int % 7 is 7, the uint form 3.
Corpus count (run 42533622065, generated copies, not source lines): 4270 integer divisions, of which 3393 are one CONST_LOG2 macro over BUFFER_WIDTH on 22 lines of one package (compile time). --skips now reports the dividend as compile-time, proven or unknown.
--parts-always vs defaults at 5 s, 7 packages, one run each: written 6 wins (-58), 1 loss (+2); needs ranges 5 wins (-15), 2 losses (+13). At 1 s, full corpus: 0 wins, 4 losses of 1, time +0.6%. Default since 2026-11-09 (--no-parts-always).
int to uint, first corpus run: dh_uber_rt.fx failed the variant check (uint2(scalar) does not parse in FX mode: X3014, the variant check drops such a rewrite, so it was missing from the report). Fixed: lines with a macro are skipped, operands keep their written size. The check run also counted int2(BUFFER_WIDTH, BUFFER_HEIGHT) as run-time; constructors of constants are compile-time now.

## Whole-code review, part 2 (2026-11-13, owner's go on both decisions)

Decisions (owner): (1) TEXCOORD is [0, 1] by convention only where what the vertex shader writes there depends on the
vertex number alone; (2) acos / asin / atan / atan2 / float % variants for DirectX only, not in easy mode; plain HLSL
keeps them (fxc compiles it).
- (1) `inputConvention` / `idOnlyVar` / `idOnlyStore` / `idOnlyValue` in frontend.cpp: per output (out parameter, struct
  member by its semantic, returned struct), through helper calls (out arguments, return values), conditions included;
  a uniform, a definition (BUFFER_WIDTH), a texture, a loop or a switch: no convention, the input is unknown (assumed,
  or likely by its name). Plain HLSL / GLSL have no passes: convention as before. Known limit: an output that depends
  on the vertex number alone but is not a coordinate (uv * 2 - 1 from bit tricks, where the range analysis gives up)
  still gets [0, 1].
- (2) `fxcOnly`: the region's guard gets `__RENDERER__ < 0x10000` (easyPicks and the zero guard, blend and hoist
  rewrites already leave guarded regions alone). GLSL mode built acos / atan(y, x) as fxc's polynomial too, where it is
  always the driver's function: skipped now ("intrinsic acos (the driver's own function in GLSL)"). GLSL mod() is its
  own definition (x - y * floor(x / y)), unchanged.
Bugs found reading guard.cpp and blend.cpp, each reproduced with a small effect first:
- Zero guard, helper with a discard: `float3 fx = Tone(color, uv); color = lerp(color, fx, Strength);` with a discard
  inside Tone got `if (Strength == 0.0) return color;` before the call: at 0 the pixels were no longer thrown away. A
  discard in the shader itself was safe only by accident (the if around it starts a new block). Now: no zero guard in a
  shader that can discard (itself or a helper).
- Zero guard, local stored twice: `float coef = Strength * 2.0; ... coef = coef + Offset; color = lerp(color, fx, coef);`
  got `if (Strength == 0.0) return color;` (the local's first statement is 0 at Strength 0, the later store was not
  looked at). Now the local must be stored once.
- Blend rewrite with `ClearRenderTargets = true` on a back buffer pass: ReShade clears the back buffer too
  (runtime.cpp: load_op clear for every target), so the blend unit would blend with the cleared target while the
  shader read the copy. Refused now. Not reproduced in ReShade, read from its source.
Read, nothing found: classic.cpp (table rewrite, select tree, int to uint text handling), CallScope (stores folded
into selects, early returns), subtrees.cpp / cuts.cpp (their candidates go through the driver's checks as a whole;
the cut's sampled range is only a search aid).

## Whole-code review, part 3 (2026-11-15)
- Corpus 43498617378 (851829d, time 0.1) against 43358036217: written 2402 -> 2343, saved 45499 -> 44684. 44 of
  the 59 are CRT-Royale (71 -> 27): its vertex shaders write TEXCOORDs from settings (bloom_sigma, geom_aspect,
  viewport_frequency_factor; texcoord.x = use_deinterlacing_tex * 2, left_coord / right_coord), which had been
  taken as [0, 1]. The owner's decision working as meant. Depth3D: the package itself changed (922 -> 876 regions).
- The run failed on Depth3D: 90 of 105 variant checks did not parse. A helper seen through (MW_Divergence) calls
  another with out arguments; the value it returns reads ReShade's nameless temporary for the out argument, which
  became an input with an empty name ("float2(-.x, .y)"). The check dropped the two regions, so the written file
  was fine, with exit 1. leafOf now refuses a nameless variable as an input ("ReShade's copy of a call argument");
  the output's math (never written) names it "__t<id>", so two such temporaries stay two inputs there (pointsFor
  matches inputs by name: both were "" before). tests/fx/sopt_outarg.fx. SuperDepth3D after: 874 regions, 0 of 105.
- Read, nothing found: reshape.cpp (its forms are candidates the driver verifies). generalize.cpp, seen, not
  changed: with five or more scalar constants that each have many matching expressions, the option product passes
  20000 at the break and every combination is then filtered out (r.size() != options.size()), so the candidate is
  dropped without trying its literals; padding the unfinished combinations with the literal would keep it. Not
  seen in practice (matches within 2e-5 are rare for constants that do not come from the setting).
- ReShade's source (owner's question): fxc at O0 to O3 gives identical DXBC on four shaders incl. a stress shader
  (nested loops, break, branches, helpers), so the default level outside performance mode costs nothing. The back
  buffer copy is made before a pass whether or not it samples the COLOR texture (tools/reshade/FEATURE-REQUESTS.md
  item 4). Text scan of the 529 effects in ReShade's package list: about 5 never read the back buffer (solid
  colour, checkerboard, letterbox, a test pattern), so it helps few effects as they are written; it matters for
  what the blend-stage rewrite produces. One copy per effect remains the larger cost (two-texture ping-pong: notes).
- Read (2026-11-15), small fixes: ir/parser.cpp parseProgram read past a short line's tokens ("input x": kw(3) on
  three tokens; the usual error came out by luck in release builds), now bounds-checked, test parser_short_lines;
  driverstats.cpp "# vendor:" with strtoul (stoul threw on a damaged line); isa.cpp quotes --asic in GLSL mode too.
  Nothing found: library.cpp (its forms are candidates the driver verifies; conditions and pos() signs are sampled,
  which is fine for that reason), backends.cpp, isa.cpp.
- Found, not changed (a search change: owner's call): the library seed's cost (and a previous run's) becomes the
  enumerator's starting bound once the form passes stage 2 (driver.cpp, cfg.seedBound) and is never withdrawn. When
  that form then is not accepted (less accurate on V1, or fails another profile), the search still only looked below
  it. Measured with a temporary counter over 4 packages (74 effects, 1720 regions searched, time 0.05, no parts): 827
  runs started with such a bound; in 11 (1.3 %) no strictly accepted form was at or below it (8 ended above it, 249
  cost units in total between bound and best; 3 ended with nothing). Fits open item 9 (another seed gives other
  stage-2 points, so the seed may fail there and set no bound). Possible form, behind a flag: when nothing accepted
  is at or below the starting bound, search once more without it.

## --bound-recheck (2026-11-16, owner's go; off: corpus A/B inside the noise)
- driver.cpp: at the end of the CEGIS loop, when the search started under a bound (cfg.seedBound) and no strictly
  accepted form is at or below it, the bound becomes the cheapest strictly accepted cost (none: no bound) and the
  loop runs once more (one extra iteration when it was the last); what was accepted stays a candidate. Counter
  RunResult::boundRechecks; in the cache key (br). Test bound_recheck_withdraws_a_failed_bound (a previous find wrong
  on a band of 0.0004 around x = 0.4337, stage 2 with 64 points): it checks that the recheck runs and the result
  holds, not a gain.
- Why no gain in the test, and why the measured share is small: shared leaves count 0 in the objective, so an answer
  built from the target's own parts is found under the bound anyway (y * max(|3x - 1.3011|, 6e-4) under a bound of
  10: one multiply over a shared part). The bound hides only answers that are not made of the target's or the seed's
  parts. Without shared leaves the bank alone did not reach the test's answer in 2 s either way.
- Related, found while reading enumerator.cpp, not changed: the enumerator's own hits lower its bound after
  plausible() (512 extra points, reference profile only). A hit that then fails under another profile
  (rejectedProfiles: no counterexample is added, so no restart) has pruned dearer answers in that run for good.
  Checking the profiles in plausible() would close it at the source. Measured with a temporary counter (4 packages,
  74 effects, time 0.05, defaults; 8110 searches counting part searches and refine rounds): in 62 (0.8 %) a form
  from the enumerator that passed stage 2 and was then rejected was cheaper than the cheapest strictly accepted form
  (57 rejected by a profile, 5 by V1 / V2 in the last iteration; in 48 of the 62 nothing was accepted at all). An
  upper bound: the enumerator keeps alternatives up to a slack above its bound, so not every one of them lost an
  answer. Read, nothing found: hoist.cpp.
- Read, nothing found: diskstore.cpp (a file that cannot be opened turns disk mode off), sass.cpp, the enumerator's
  setup (budgets, memory, packing), variants.cpp's writer and easy picks.
- Corpus A/B (ecf9cf4, time 0.1; runs 43778080307 without, 43778091489 with): package 11 aside (see the next
  section), written regions 2314 -> 2315, saved cost 44336 -> 44414 (+0.18 %), inside the run-to-run noise
  (ReShade.fxh:105 is 13 in one run and 16 in the other, in both directions). With the flag: ArcaneBloom.fx:604,
  AspectRatioSuite.fx:191, Transform.fxh:19 / 21 found (none without), Flashlight.fx:90 44 -> 41; lost: one
  statement of CRT.fx:157 / GuestCRT.fx:572 (18 -> 10 without, none with), BETA_ZenRCAO.fx:877-889 24 -> 29. Stays off.

## Shared headers: ranges of every effect (2026-11-16, review)
- Found through the A/B above: package 11 (Warp-FX) wrote 43 regions in one run and 30 in the other, as in the 32
  earlier runs kept. Cause: a statement of a header that several effects include was taken from the first effect that
  reads it (fx_main.cpp, `seen`), with that effect's ranges. Blending.fxh's Blend(.., blending) is called with a
  [0, 1] uniform by Drunk.fx and with a computed value of unknown range by BulgePinch.fx; the corpus job passed the
  effects in directory order (os.walk, not sorted on Linux; sorted now), so whichever came first decided for all: 13 variants
  were written into the header on a range that only some of its effects prove. Locally: 60 or 61 unknown inputs by
  the first effect.
- Fix: fx::mergeShared (variants.cpp): the same statement in a later effect widens every input to both ranges
  (scRGB inputs too), a range one effect does not know is not known, a grid is kept only when both agree; other
  math, types, compile-time values or another budget: the statement is left alone (skip reason "a header statement
  that reads differently in another effect"; none in Warp-FX). Test fx_shared_header_ranges_of_every_effect.
  Package 11 gives 61 unknown inputs in every order now.
- Corpus at 33e487c (defaults, time 0.1; run 43797772264) against the run before the fix (43778091489): regions
  20805 -> 20699, written 2345 -> 2300, saved 44785 -> 44036. 106 statements read differently in another effect
  (23 of 44 packages; prod80 18, Depth3D 11, BFBFX 10). Why, on those three packages (52 merges, a temporary
  print): 33 another budget, 14 other math, 5 other inputs. Other math / inputs: one file compiled with other
  definitions per effect (SuperDepth3D.fx, PD80_LUT_v2.fxh:120): the first effect's variant was wrong for the
  others. Another budget: always the general budget (rel 1e-06) in one effect against an output budget in the
  other (abs 2^-17 ... 2^-5: the value reaches that effect's output through math alone). Neither is the tighter one
  everywhere (rel 1e-06 is looser than abs 7.6e-06 where |value| > 7.6), so they were not merged at first.
- Owner, 2026-11-16: a budget that holds both. Budget::also (expr.hpp): further budgets that must all hold, checked
  with the main budget's loose factor, and with the accuracy rule / error scale only where the main one has them
  (alsoBudgets, verify.hpp; so the driver's switches on the main budget cover them). Enforced in compareRange
  (stage 2, V1, V2, the enumerator's plausible(), generalize, the format checks), in the enumerator's accepts()
  (or a form outside the second budget would be found again after every counterexample) and in proveBound (each
  budget proven on its own). acceptHull stays the main budget's (a superset). mergeShared puts every effect's budget
  in: the main one by the budgets alone (an exact one alone; else relative first, stricter switches, smaller limit),
  so the effect order does not matter; in the search key. sopt-fx's back buffer format checks change every budget
  of the region (a merged reason keeps "back buffer" when one effect's had it). No .sopt syntax for it. Tests
  budget_also_every_budget_holds, fx_shared_header_ranges_of_every_effect. prod80: 18 -> 4 statements left alone,
  BFBFX 10 -> 0 (locally).
- Corpus (e577a05, time 0.1; run 43978297615) against the baseline 43805632166: statements left alone 106 -> 68,
  regions 20699 -> 20737, written 2301 -> 2305, saved 43938 -> 44027. Clear gains where the budgets differed:
  BFBFX (38) 22 -> 29 written, 582 -> 621 saved; package 37 15 -> 17 written; the rest within the noise. The 68 left
  differ in math or inputs (one file compiled with other definitions per effect).

## Review, last part (2026-11-18)
- Report intake (report_intake.py): the "# stage:" header value went into the saved file name unchecked (StageBench:
  classify's ps / vs check could match another "# stage:" line than the header's; OpBench / TexBench: any value was
  appended). A name or note there would have been published in a file name (GDPR); a path was stopped only by the
  OS (no such folder). Now ps / vs only: other StageBench values are junk, other tools leave it out. Test in
  test_report_intake.py (fails without the fix).
- sopt-report.md: two lines of the 2026-11-17 corpus were cut at 511 characters and ran into the next one (a long
  expression under "Regions without cheaper variants"; snprintf into buf[512]). That line, the input lines and the
  variant files' "likely range" note are joined as strings now.
- Read, nothing found: shapeOf, the rest of spanGuard, the report writer's tail (foundRewrites, the run cache,
  culpritSwitch), main.cpp's second half, gen_expected.py (test names filtered, device ids from the repo), the site's
  pages (uploaded text only through textContent; FINDINGS.md is the repo's), the workflows (inputs only through env;
  the intake adds docs/ only).
- Windows tools: sopt-timer wrote sopt-timer.csv with std::fopen on ReShade's base path, which is UTF-8, while fopen
  reads a narrow path in the ANSI code page: a Test Host unpacked under a folder such as C:\Users\Søren\ could not
  write it (run-bench.ps1: "no sopt-timer.csv"). _wfopen on the fs::path now; builds, not run under ReShade here.
  Read, nothing found: the timer's bench / shot logic, the PowerShell runners (common, run-test, run-bench,
  zip-reports), OpBench's calibration, measurement and base ordering (a base is always measured before its tests).
  Noted, not changed: OpBench / TexBench / ShaderInfo find Reports\ through GetModuleFileNameA (a folder name with
  characters outside the ANSI code page would fail; consistent within the programs otherwise); a test whose every
  timing came back disjoint would read 0 (or a NaN against a 0 reference, which the intake then rejects); the timer's
  header promises the disjoint check for D3D10 too, only D3D11 has it.
- Then the rest (owner: "check those too"). sopt-host --image widened the ANSI file name byte by byte for WIC, so a
  name such as Søren.png was not found (the scripts never pass --image); MultiByteToWideChar now (ran 5 frames on
  dx11 with such a file). Read, nothing found: ShaderInfo (driver version decoding, --batch reflection and
  pipelines, the fp16 rate test, the report), sopt-host (options, adapter choice, the D3D11 and D3D12 frame loops),
  TexBench's timing, calibration, write / blend passes, CSV and PNG writers. Noted, not changed: ShaderInfo's fp16
  rate test does not check the return values of its buffer / memory / pool creation; two cards with the same name
  write one shaderinfo file; TexBench's blend pass can read slightly negative when the restore draws alone measure
  slower than with the pass. Not read: TexBench's test definitions (makeTests, about 500 lines of tables), its
  order and precision passes beyond the PNG writer, sopt-host's D3D9 / D3D10 / OpenGL / Vulkan setup.
- Then those too (owner: "check the rest"). A scratch harness (#includes texbench.cpp) compiled every test's shaders
  offline: 1575, all compile; every base exists, has the same stage and starts with the same coordinate code (the
  atomics' base shares their argument by design); no compute blur test needs the noise texture or table that only
  the pixel shader gets. makeTests now fails on a base name that does not exist (main looked bases up by name and
  would have used a null test; `--check` in CI catches it). Order and precision passes, blur / scatter / pass
  loops, sopt-host D3D9 / D3D10 / OpenGL / Vulkan read: nothing found. Noted, not changed: sopt-host stops with
  exit code 0 when Direct3D 9 loses its device or a Vulkan swap chain goes out of date (window resized or
  minimized), so a --bench run cut short that way looks like a finished one; fixed (owner): a
  failed Present (D3D9 device lost, DXGI Present failing on dx10 / dx11 / dx12, which dx10 / dx11 ignored) or Vulkan
  acquire / present now fails with a message and exit code 1; a closed window still ends with 0 (WM_QUIT is seen
  before the next Present). Ran 60 frames on all six APIs: exit 0.
- Then the noted-not-changed items (owner, 2026-11-21: "fix 1 to 8"):
  1. The cost model names: one table (kNamedModels, ops.cpp) feeds costModelByName and the "unknown cost model"
     list (costModelNames), which missed intel-gen6, nvidia-turing-rtx, rdna3-rga.
  2. Reports\ in a folder outside the ANSI code page: already works. app.manifest sets activeCodePage UTF-8
     (Windows 10 1903+), so GetModuleFileNameA, fopen and argv are UTF-8; ShaderInfo run from a folder named
     with CJK letters and ø wrote both reports. Only older Windows (7, 8, 10 before 1903) keeps the ANSI limit;
     a fix there means every file open in the three programs going through wide paths. Not done.
  3. OpBench / TexBench: a reading whose timings all failed (disjoint, not ready) is left out instead of read as
     0 (ms 0 gave a 0 reading, or NaN against a 0 reference); the passes go on, and with no reading at all the
     test shows "no consensus" with 0. Averages divide by at least 1. writePass / blendPass return NaN for no
     timing, TexBench's pass / blur units push nothing.
  4. sopt-timer: D3D10 gets the timestamp-disjoint query too (ID3D10Query, begun / ended / read on the query);
     builds, not run under ReShade on D3D10 here.
  5. ShaderInfo's fp16 rate test checks every create / allocate (and a memory type that fits); a failure ends
     the test with its VkResult in the report instead of timing with null handles.
  6. ShaderInfo: two cards of one name in one run write -2, -3 ... (report and batch CSV); a new run still
     replaces the old files. Not run with two identical cards.
  7. TexBench's blend pass reads at least 0 (a negative median is the restores' noise).
  8. sopt-host: no message box under --bench or SOPT_TIMER_SHOT (run-bench / run-test); stderr and exit code 1
     as before. The interactive run of run-test.ps1 (no SOPT_TIMER_SHOT) keeps the box.
  Checked (above): built (MSVC), sopt's model list and lookups (intel-gen6, nvidia-maxwell alias), sopt-host --bench with
  a bad --api (no box, exit 1), ShaderInfo on the GTX 1660 + UHD 630 (fp16 rates as before), TexBench "RGBA8 add"
  and "RGBA8 write" on the GTX 1660 (sane readings, consensus).

## sopt-found.md (2026-11-22)

- From a ReShade shader author's feedback (via the owner): sopt-found.txt named inputs that are not plain names
  (texture reads, member chains) in1, in2 ... with a key above the rule, put every input's range on one "where" line,
  and was plain text while the rest is markdown. Owner: make sopt-found.md with tables and real names; the form can
  change again ("finding the perfect form is a process"). Now: one section per faster form (file:line, function,
  cost, class), original and faster form in hlsl / glsl code blocks with the inputs as the shader reads them, a
  table of input / type / range, then the other numbers (AMD, NVIDIA, Intel, DXBC, max abs error, vs exact,
  proven, problems) on one line. The aliases existed only for the library's syntax; nothing reads the file, rules
  are generalized by hand before they go into library/rewrites.txt (the library format and parser are unchanged).
  library/found/corpus-2026-10-08.txt keeps the old format. Test: fx_found_markdown.
- Not changed, same pattern: the classical rewrites (tables, vertex shader moves, int divisions, zero guard, blend
  stage) are taken from the first effect that includes a header (`rewriteSeen`; classic.cpp says so for int
  divisions). A header one sopt-fx run does not see (another package's effect including it) is outside what a run
  can know.

## --keep-accepted, --bound-profiles, two enumerator fixes (2026-11-16, owner's go; both flags off, A/B pending)
- --keep-accepted (driver.cpp): the restart after V1 / V2 (another candidate gave a counterexample) dropped the
  forms that had passed; the next round had to find them again on other test points. With the flag they stay
  candidates, as --keep-survivors does for the restart after stage 2. Suspected in the --bound-recheck run's lost
  CRT.fx:157 statement (the recheck adds a round), not confirmed.
- --bound-profiles (enumerator.cpp, plausible()): a hit lowers the bound, and stays a hit at pruneHits, only when
  it holds on the 512 extra points under all six profiles (was: the reference profile). In the cache key (ka, bp).
  Test keep_accepted_and_bound_profiles_hold: the same answer with both on (the code runs; gains are for the corpus).
- Fixed without a flag (wrong, not a technique): commitHits lowered the bound by every fitted hit first and stored
  them after, only while the hit list (10000) had room; the list is cleared out every 4096 candidates, a batch is
  16384, so a new best fitted hit arriving on a full list set the bound and was dropped (in phase 1, slack -1,
  that prunes every other hit too). A hit that lowers the bound is stored now. Not measured how often it happened.
- Fixed: the top-down lookup index sorted (value at the lookup point, entry) pairs, NaN values included: no order
  for std::sort / inplace_merge / lower_bound (undefined; no crash seen). Non-finite values are left out: the
  lookup range is finite, they could not match.
- Read, nothing found: the rest of enumerator.cpp (hashing, insert, folds, fits, flush, levels, disk tiles, shared
  leaves, extract), console.cpp, options.cpp (its "unknown cost model" list is written by hand and misses
  intel-gen6, nvidia-turing-rtx, rdna3-rga). variants.cpp's report: an input line or a class cell over 511
  characters is cut without its line end (snprintf into buf[512]); not seen, not changed.
- Corpus A/B (f1ba972, time 0.1; written regions / saved cost): before the two enumerator fixes (43797772264)
  2300 / 44036; baseline with them (43805632166) 2301 / 43938; --keep-accepted (43805642992) 2297 / 43851;
  --bound-profiles (43805653778) 2299 / 43945. All inside the run-to-run noise (about +-100 saved: the same regions
  flip between runs, ReShade.fxh:105 13 / 16, BETA_ZenRCAO.fx:877-889 24 / 29, package 06 15 / 17 written). Both
  flags stay off; nothing measured for or against the two fixes.
- Read, nothing found: codegen.cpp, fx_main.cpp's search and results part, main.cpp's first half, frontend.cpp's
  end (the window loop of Extractor::run, parseRange, readUserRanges, extractRegions' second parse, settingValues,
  settingRegions), nameInScope, constGuard, the start of spanGuard.

## fxc /O1 vs /O3 (2026-11-24)

- ReShade compiles Direct3D shaders with fxc /O1 in normal mode and /O3 in performance mode (+ /Ges on SM4+; no /Gis,
  source/effect_codegen_dxbc.cpp). Owner: most players run normal mode. sopt, fxstat and sopt-fxc judge DXBC at /O3.
- fxc-levels Action (tools/corpus/fxc_levels.py, run 45293326721: 46 packages, 514 effects, fxstat 6.8.0.7 with
  d3dcompiler_47 on Windows):
  - sm50: /O1 and /O3 give identical code for all 2533 entry points. sopt's /O3 checks hold for normal mode on D3D10-12.
  - sm30: 1442 of 1944 identical, 347 other code with the same count, 83 longer and 72 shorter at /O1; total 181636 vs
    181605. Small, both ways.
  - Normal vs performance mode (uniforms constant, default values): +63% instructions in normal mode (sm50 262009 vs
    160781, sm30 179112 vs 109447); 1171 of 2515 sm50 entry points longer. The mode matters, the /O level does not.
  - Not compiled: 42 effects on sm30 (D3D9-only failures), 2 sm50 performance-mode compiles.

## Reports 2026-11-02 to 2026-11-27 (OpBench / StageBench / TexBench 0.10.0, the owner's 0.11.0)
Compared with the family's expected values and with earlier reports of the same card (rows off by > 20% and >= 0.75).
- RTX 3070 Ti (desktop, driver 560.94): nvidia-ampere apart from iand 6.9 (family 0.0, cs and ps) and atomics 0.2 (family
  ~2.5, cs only; sopt does not use them). Old driver; drift 14 / 18%. 23.1 TFLOPS; TexBench 149 s, 369 GTexels/s.
- HD Graphics 4600 #4 (Gen7.5, 20.19.15.5171): = report #3 on all but 9 rows (dep noise); StageBench ps = the first ps
  report exactly. Its CSVs say "family: intel-gen9", yet 0.10.0's lookup gives intel-gen7.5 (tested with MSVC): the
  build it ran is unclear; the numbers are Gen7.5's. TexBench 255 s, 10.3 GTexels/s.
- Quadro P600 (GP107, Pascal, driver 581.94): "family: none yet": the name rules have no Quadro P.
  = GT 1030 #3 on all but 4 dep rows (fmascale 3.5 vs 0.9). 1.36 TFLOPS; TexBench 181 s, 44 GTexels/s.
- RX 7900 GRE #2 (driver 32.0.32015.12012): rdna3, no differences; drift 18 / 33%. ishr 14.6 vs 7.4 in report #1 is the
  changed base test (ixmul -> int), as on the RX 9070 XT. First GRE StageBench (ps 50.9 TFLOPS, vs 21.8: vs drift 76%).
- RTX 5070 Ti (617.42): nvidia-blackwell, no differences; StageBench = the RTX 5070 apart from arraywrite (314 vs 201).
  49.8 TFLOPS; TexBench 111 s, 763 GTexels/s.
- RX 9070 XT #5 (32.0.32015.12012): amd-rdna4, no differences; drift 9%. First RDNA 4 StageBench (ps 51.0, vs 22.4 TFLOPS;
  vs drift 96%). TexBench 103 s, 793 GTexels/s.
- RTX 5080 #4 (621.14): = report "b" on every row; StageBench ps = the RTX 5070 Ti's. Lat drift 44%. TexBench 122 s,
  774 GTexels/s, 951 GB/s.
- RX 7800 XT (32.0.32015.16001, new card): rdna3, only the barrier tests differ (not used). StageBench ps = the RX 7900 GRE
  apart from 4 rows. 39.8 TFLOPS; TexBench 136 s, 484 GTexels/s.
- Owner's GTX 1660 (0.11.0, driver 621.14, two runs alike): in cs, radians / degrees 4.0 (was 0.5 on 617.42 in every
  earlier report) and iadd 3.9 (was 0.2): the multiply is no longer folded into the fma, the integer add no longer
  overlaps. StageBench ps already measured 4.0 / 4.0 on 617.42, so cs now behaves as ps; ps costs (what sopt uses for
  pixel shaders) are unchanged. The RTX 5080 on 621.14 keeps 0.5 in cs: a Turing-only driver change. Not modelled.
- Owner's UHD 630 (0.11.0, 101.2145): = reports #22 / #23 on every row; #24 (0.10.0, drift 4%) was the odd one (long ops
  such as atan and matmul4 1.35x slower). vs: ilp1 6.3 (family 12.8). TexBench 219 s, 15.4 GTexels/s.
- Enumeration order --order-model search-found (2026-12-13), same machine, both orders side by side, 3 s per region:
  package 25 (BX-Shade): verification 4767 -> 4910 s (+3%), stage-2 rejections 7771 -> 2971, accepted 221 -> 248.
  Package 18 (RSRetroArch, 1278 regions, 3 jobs each): regions written 357 -> 361, cost saved 7693 -> 7701,
  verification 19311 -> 19538 s (+1%). The CI runs' +42% verification on package 18 was runner noise.
  Default order since 2026-12-13 (owner's go): search-found for every measured model (`--order-model search` = old).
- HLSL resources as values (2026-12-13): textures, buffers and sampler states as parameters, return types, locals and
  struct members parse as uint handles (parser `_sopt_shapes`: struct_definition = 1 + shape index); a method or index
  on a handle reads a stand-in resource per shape (kind, base, dimension, rows; struct buffers also by element type).
  A global resource (or an element of a resource array) named alone is a handle constant. Fetch inputs keep their
  source text (`tex.Sample(s, uv)`); a read with no plain name (`m.GetTexture().Sample(...)`) ends the region; a
  handle is never a region input ("resource handle"). `static` on functions is accepted (HLSL ignores it).
  Corpus: WickedEngine now stops at multi-dimensional arrays (globals.hlsli BayerMatrix8_sincos[8][8]).
- HLSL multi-dimensional arrays (2026-12-13): T a[N][M] is flattened to T a[N * M] (type q_sopt_flat; inner dims on
  the symbol / struct member / parameter: sopt_dims), a[i][j] reads a[i * M + j] (folded for constant indices); a row
  a[i] used as a value is an error. Nested braces in initializers are flattened and fill vectors, matrices and arrays
  of them component by component (sopt_fill; was the OBS vector / matrix case). Reads of flattened arrays are never
  region inputs ("multi-dimensional array"). Corpus: DirectX-Graphics-Samples 227 -> 241 files, 516 -> 554 regions;
  WickedEngine next stops at half2x2 (globals.hlsli 1916), a DX file at float4x4 Quad = 0.0 (scalar to matrix).
  Then: HLSL half / halfN / halfNxM read as float (lexer), a scalar initializes a whole matrix (sopt_fill): DX 247 files,
  558 regions. WickedEngine's globals.hlsli still fails on wave intrinsics (611, 621), qmul overloads (1963) and two
  reserved words (1654, 2440).
- DXC check of SM6 variants (2026-12-13, DXC 1.10.2611): sopt-fx --time 3 on DirectX-Graphics-Samples (247 files,
  558 regions): 35 statements cheaper in 22 files (2589 -> 2037 on nvidia-ampere), 406 variant parses ok. Every written
  .hlsl (58 entry points, headers through their includers) compiled with dxc -HV 2021 for SOPT_GROUP 0 and 1, with the
  entry / profile that compiles the original: 0 failures. DXIL instruction counts original -> variant: 36 fewer,
  19 same, 3 more (total 14089 -> 14001). The 3 (MiniEngine MotionBlurPrePassCS, CameraMotionBlurPrePass(LinearZ)CS):
  floor(0.25 * w * 3.0) -> float(uint(w * 0.75)) (w >= 0) saves a multiply, but DXIL has two conversions for floor's
  one; DXIL counts are not GPU cost (measure before changing anything).
- ReShade 6.9 (2026-12-13; no v6.9.0 tag yet, compared v6.8.0 with crosire/reshade main 6090e31e): fixed from our
  reports: two pragmas in a row, round -> roundEven (GLSL / SPIR-V), NaN-safe saturate / clamp / min / max in SPIR-V,
  isfinite added; not fixed: macro minus (X3025), internal-shader patches, smoothstep edge order, fmod / clip / mod /
  asinh... (status lines at the top of tools/reshade/FX-COMPILER.md, INTRINSICS.md, UPSTREAM.md). The HLSL codegen
  writes [loop] instead of [fastopt] (so Wine bug 60588 only hits ReShade <= 6.8; 6.8 writes [fastopt] only for loops
  the effect marks [loop]). New FX syntax supported by sopt's 6.8 parser (owner: sm6 merged first, then 6.9 apart):
  brace lists for vectors / matrices / structs (also nested, and x = { ... }), the h literal suffix, isfinite (as fxc's
  abs(x) <= FLT_MAX). pow with a constant whole exponent n is built as ReShade 6.9 and fxc write it: a multiply chain
  (|n| <= 512, at most 9 multiplies, 1.0 / chain with at most 5 for n < 0); plain GLSL keeps pow. Not done: a full
  merge of 6.9's parser (int / bool matrices removed, HLSL overload rules, recursion / duplicate-overload errors).
- DXC in sopt-fx (owner, 2026-12-13: the SweetOpt download ships dxc.exe / dxcompiler.dll / dxil.dll from DXC
  v1.10.2611, licenses in Docs\DXC-*): plain HLSL output is compiled with DXC (SM 6.6 per entry point stage, -HV 2021,
  16-bit types if the original needs them) for every SOPT_GROUP; a variant DXC rejects is dropped like one that does
  not parse ($SOPT_DXC, else dxc.exe next to sopt-fx). culpritSwitch reads DXC's file:line:col and any file extension.
- Crash report (owner, 2026-12-14: a user's sopt-fx run stopped with no message): src/cli/crash.cpp. Each thread
  records its activity (reading <file>, searching / checking / measuring <file:line>, checking the written <file>);
  on an access violation, stack overflow, uncaught exception (terminate handler set per thread: MSVC keeps it per
  thread) or abort, sopt-fx prints the reason and every activity, writes <out>/sopt-crash.txt (plus the command line)
  and exits 3; a second crashing thread waits for the first report. SweetOpt.bat points to the file. Tested with an
  injected null write and an uncaught exception in two search threads.
- SM 6 / HLSL 2021 parsing, round 2 (2026-12-14; DirectX-Graphics-Samples and WickedEngine as test sets):
  struct methods with #ifdef lines between ')' and '{' (were taken for prototypes); methods ordered so a sibling
  called before its definition is parsed first (no recursion in HLSL; `obj.f(` is not a sibling call);
  `operator[]` as the method __sopt_op_index, called by obj[i]; Interlocked* on an element of a resource array and on
  a local / parameter holding a resource; array typedefs (one dimension); globallycoherent (skipped); `unsigned int`;
  Gather on a single-channel float texture (a 4-wide sampler stand-in); bitfields (uint x : 24; read as the whole
  uint, const so a shader writing one is refused); a struct declared in a function (also with variables); sizeof
  (4 bytes a component, 8 for 64-bit, members / elements summed; a row of a flattened 2-D array is not handled);
  `return f();` in a void function; static const without initializer; float indices (uint); matrix truncation in
  casts, initializers and assignments; non-literal default parameters (text parsed at each call); clip(x) as
  `if (any(x < 0)) discard;`; uint overloads of min / max (ReShade has none: max(1u, x) chose the float one);
  overload ranking prefers the same base type over float <-> min16float (was ambiguous for WickedEngine's half
  overloads and template instances). Wave / quad intrinsics (WaveActiveSum, QuadReadAcrossX, ...) read as texture
  fetches of stand-ins (__sopt_wave_*): the call, arguments included, is a region input with no range (not the
  [0, 1] guess of unknown textures; left out of sopt-facts.txt).
- Other shader stages (owner, 2026-12-14: "support other stages too even if it has to skip some parts"): plain HLSL
  entry points of geometry ([maxvertexcount]), hull ([patchconstantfunc]), domain ([domain] without it), mesh
  ([outputtopology]), amplification and ray tracing ([shader("raygeneration")] etc. = shader_type::library) are
  entries like ps / vs / cs; DXC checks them with gs / hs / ds / ms / as_6_6 and one lib_6_6 run per file. Syntax:
  InputPatch / OutputPatch<T, N> read as T[N]; TriangleStream / LineStream / PointStream are handles (kind 'o'):
  Append(v) stores v to a static global __sopt_emit_<shape> (the output), RestartStrip nothing; the modifiers
  triangle / point / line / lineadj / triangleadj / vertices / indices / primitives / payload are skipped where a
  type follows; RayDesc and BuiltInTriangleIntersectionAttributes are declared on first use. Ray tracing system
  values (DispatchRaysIndex, WorldRayDirection, RayTCurrent, InstanceIndex, ...) and ReportHit are wave-style
  stand-in inputs with no range and no [0, 1] guess. DispatchMesh, SetMeshOutputCounts, IgnoreHit and
  AcceptHitAndEndSearch are no-ops; TraceRay / CallShader write every scalar / vector / matrix row of the payload with
  an unknown stand-in in a [loop], so the payload is an input of unknown range afterwards (in a helper function the
  loop makes regions reading it skip). SV_Position has the pixel range only in ps / vs / cs; SV_DomainLocation [0, 1].
  No cost models per stage: the default model is used. Not yet: RayQuery, matrix system values (ObjectToWorld3x4),
  uint system values as float inputs ("non-float texture fetch"), barycentrics' [0, 1].
- SM 6 parsing, round 3 (2026-12-15): half as a type of its own where a file overloads for half and float (an ambiguous
  call in a file using half: read again with half = min16float, so its costs are min16float's; without
  -enable-16bit-types DXC gives half 32 bits); handles of another shape rank below the same shape (Texture2D /
  Texture2D<half4> overloads); RayQuery<flags> as a handle (kind 'q'), its methods stand-in values whose text names no
  input (two CommittedRayT() calls around Proceed() are two values: a variable holding one is an input, a window over
  the call is skipped); RAY_FLAG_* / COMMITTED_* / CANDIDATE_* / HIT_KIND_* constants; and() / or(); function prototypes
  with the body further down (moveCallers, the GLSL text move, now for HLSL too: attributes, template lines and
  semantics, callers through other functions); Name[i].xy = v on an RW texture (parses, "resource write shape" skip);
  scalars written to float2 / float3 elements; ConstantBuffer<T> Name[N] and a name equal to its struct's; centroid,
  `uint const x`, a variable named pass, ';' after a method, [unroll(N)], #pragma anywhere, uint2-4 / int2-4 structured
  buffer writes (tex1Dstore). Left: prototypes without a body (DXR library imports), work graphs, RWTexture1DArray,
  ObjectToWorld3x4, IncrementCounter, global constants computed by user functions, DXC's own <...> includes.

## Reports 2026-12-15 (RTX 3070, RTX 5090 + its Granite Ridge iGPU, RX 9070 XT #6; OpBench / StageBench / TexBench 0.11.0)
Compared test by test with the family's other reports. All match their cost models; no pixel shader cost changes.
- RTX 3070 (621.47): nvidia-ampere. 21.9 TFLOPS; TexBench 326 GTexels/s, 141 GPixels/s, 424 GB/s.
- NVIDIA driver change in compute shaders, between 617.42 and 621.01: radians / degrees 7.0 (total units) against 4.4 and iadd 20.8
  against 14.3-14.6 on Ampere (RTX 3070 on 621.47 and RTX 2050 on 621.01 alike; 3050 / 3070 Ti Laptop on 617.42 and the 3070 Ti on 560.94
  have the old values). Same on Turing (GTX 1660, 621.14: 8.0 against 4.5, iadd 12.0 against 8.3). Pixel shaders measured the higher values
  on the old drivers already, Ada always, Blackwell still 4.5 (621.14, 621.47). Compute costs not changed.
- RTX 5090 (621.47): nvidia-blackwell, first StageBench and TexBench of it. 112.9 TFLOPS (ps 113.2, vs 109.3); 1723 GTexels/s, 461 GPixels/s,
  1671 GB/s. Only arraywrite is outside the family's range (1628 against 887-1302), and the write tests in fma units.
- Granite Ridge iGPU (0x13C0, 32.0.21045.29003): amd-rdna2, drift 0.3%. 0.53 TFLOPS, fp16 1.02; 17.5 GTexels/s, 62 GB/s. First StageBench of it.
- RX 9070 XT #6 (32.0.32029.2010): amd-rdna4, fp32 52.2 TFLOPS, 808 GTexels/s, 623 GB/s: as before. Pixel fill 125.6 GPixels/s against
  205.5-212.4 in the five earlier reports with a fill rate, and one-channel / two-channel 8 / 16-bit writes take half the fma units:
  not explained (first report on this driver). Watch the next RX 9070 reports.

## (x << k) + x on AMD, open item 10 (2026-12-16)
OpBench's shladd5 (fxc: imul x, 5) against shladd5-od (shift + add as written), extra units: RX 580 8.3 / 4.15 (imul itself 8.3), in cs and ps.
The GCN 5 iGPUs 2.1 / 2.1, RDNA 2 2.9-3.0 / 3.0, RDNA 3 and 4 equal: one v_lshl_add_u32 either way. TeraScale 2 (HD 6450) 14.7 / 12.2 total in cs,
13.5 / 11.0 in ps: about half an op, far from its imul's 16 in the model, so not modelled. fxc (ps_5_0, O1 and O3) and DXC (ps_6_0) write (x << k) + x, x + (x << k), (x << k) - x and x - (x << k) as imul by a constant, for uint,
int and vectors, also when the shift is read elsewhere too (the ishl then stays); a shift by a variable stays a shift. fxc also turns
(x << 2) + (x << 4) into imul x, 20 and c + (x << 2) + x into imad (not modelled). Model: kShlAddIsMul in fuseBits (amd-gcn4), read by compiledCost
(add = imul, shift free unless read elsewhere), not for GLSL. Little effect today: the FX front end does not read << from shaders and
takes integer + - * only in a few places, so the pair mostly comes from sopt's own candidates.

## sign() forms, open item 7 (2026-12-16)
383 OpBench / StageBench reports with all five forms. mad(saturate(mad(x, 1e38, 0.5)), 2.0, -1.0) is the cheapest or within 0.3 units except:
clamp(x * 1e38, -1.0, 1.0) on Turing, GTX 16 and RTX 20, all stages (12.1 against 16.0 total; sign 16.4), and in vertex shaders on RDNA 2 / 3 / 4
(about 2 less). The select form x > 0 ? 1 : (x < 0 ? -1 : 0) won in one run only (GTX 1660 #11, against 24 other runs of the card): rule removed
from library/rewrites.txt. signsel2 and signbits measure lower still, but are not sign (1 at 0). The Turing models cost sign 8, clamp form 8 and
the saturate form 9, so sopt offers none of them there: clamp's min / max run on the ALU pipe beside the fma, which the additive model cannot show.

## Search misses: what the search cannot reach, open item 9 (2026-12-22)
The "--seeds 3 wins ~68 regions" of 2026-11-08 is from before noise share, refine 3 and more points; not valid any more. Two plain corpus
runs of the same search now differ in 15 of 18450 regions. Eight small regions where another run found a cheaper form: given that form as a
library rule, sopt accepts it in all eight, so the verification is not the cause. Causes found:
- mad(v, p, q) with two constants is never stored (AffinePruned: the outer affine map is expected to supply it), so it cannot be reached
  inside a product or a max. --affine-leaves stores it for the free leaves v.
- -2 and -0.5 are not in the constant pool. --more-consts adds them.
- Only time: cCamera.fxh:240, Clarity2.fx:328 (found with 4-8 s).
- Not settled, probably regrouping with constants folded from several of the target's: WinUaeMaskGlow.fx:260 / 273, Clarity2.fx:327.
Single runs, one seed: Vignette.fx:73 12 -> 8 (8 s), vort_ColorChanges.fxh:138 13 -> 9 and Clarity2.fx:328 37 -> 36 (4 s);
WinUaeMaskGlow.fx:260 18 -> 20, worse (8 s: more entries per cost level). Both switches are off until a corpus A/B says otherwise.
Corpus A/B, 1 s, against a plain run (a12fb04 = 0.11.3), regions matched by package, file and code (an author updated one package between the
runs, so line numbers moved): better regions / points, worse regions / points.
- plain again 12 / 43, 7 / 17. Plain at 3 s 33 / 147, 9 / 76. (--seeds 3, by line: 17 / 71, 8 / 76.)
- both switches 129 / 384, 46 / 211; --affine-leaves alone 114 / 311, 25 / 135; --more-consts alone 33 / 136, 31 / 164.
- The best of plain and each (estimate for a round after the plain one): both 384 points, --affine-leaves 311, --more-consts 136, one round
  each 420, plain again 43.
- Gains: GetLinearizedDepth (ReShade.fxh:105) 13 -> 12, Vignette 15 -> 10, Glitch.fx:125 150 -> 116. Losses: CinematicDOF.fx:1054-1057
  (sign(a) == sign(b)) 45 -> 61.
- sopt-bench, 30 s, 26 problems: same best in 25, planted_2 10 -> 9; small complete searches take about twice as long.
So --extra-round. First version, one round from the normal rounds' finds: 94 / 211, 13 / 85 (no switches involved in the losses: CinematicDOF
is lost by the plain 3 s run as well), 56 of the gains missing. MartysMods_FILMGRAIN.fx:287 shows it: 9 from scratch, 13 from the finds.
Then a second search from scratch with both switches (all its rounds), kept when it is cheaper: 84 / 211, 9 / 77, no better. Job minutes on the
corpus: plain 934, first version 1209, second 1530, plain at 3 s 1250.
The real cause of most of it (2026-12-23): the part searches (subtrees.cpp, searchPart) are cached per run and the key did not hold the
switches, so the extra round got the plain search's parts back. Fixed: both switches and the seed are in the key. The seed had the same
fault, so the --seeds 3 figure above also comes from shared parts. Two regions, plain / old key / fixed: BeforeAfter 22 / 22 / 18,
Vignette 19 / 19 / 15.
Corpus with the fixed key: 128 / 411, 8 / 81 against plain; 124 / 351, 20 / 87 against plain at 3 s; 1699 job minutes. 64 of the 81 points are
the four CinematicDOF lines again. Default since 2026-12-25 (owner), named --no-second-search (was --extra-round, never released). Tests turn it
off, except fx_search_and_variants and affine_leaves_inside_product, so it cannot hide what the normal search loses; intrinsics.yml too (its
longest job, smoothstep_const, takes 4 of 5 hours). corpus.yml's limit per run is 10000 s now (was 6000).
Open: BeforeAfter.fx stays at 22 where the switches alone reach 14. The gains are measured on the default model (nvidia-ampere) only.
Forms lost when the second search won (2026-12-27): the 136 regions it won in the corpus, searched once each, best listed form per GPU family with
and without the normal search's forms. 85 different regions where it won again: 17 list a cheaper form for some family with both (20 have
one in the pool). Fermi 9 regions / 16 points, Gen6 10 / 11, RDNA 3 and 4 5 / 5 each, Ampere and Ada 4 / 4, Turing 1 / 2 (rcas.fxh:409,
motion.fxh:399, CRT-Yeetron.fx:76). Dearer (the list is short, other forms took the place): Fermi 5 / 14, Gen6 3 / 5, no other family. So both
searches' forms are kept now, whichever wins (driver.cpp, optimize). Not measured there: 17 regions of three packages (over 25 minutes each).
Corpus after the change (52043361212 against 51394266091, 45 packages, best listed form per family, weighted by Steam share), regions
where the Ampere cost is the same in both runs: 16 better, 3 worse (465 against 106 share points), nearly all of it on AMD. The 3 worse
(Zenteon_TurboGI.fx twice, BaBa_Sharpen_NIS.fx): see the next paragraph.
Run times: median 1.01 of the run before, 0.54 to 1.5 per package (GitHub's machines). Package 18 (RSRetroArch) hit the 10000 s limit; its
normal run already took about 8430 s before; rerun with 15000 s: 9778 s for both runs. The limit is 13000 s now.
Best form per GPU family (owner, 2026-12-28): of 2041 lists 1810 held one form. Not the limit of three: the step that drops dominated variants
(fx_main.cpp) looked at the chosen model's cost and the accuracy only. Now both the limit and that step keep, for every family with a
Steam share above 0, its cheapest form, with as few extra forms as possible (platforms.cpp, keepFamilyBest). DepthHaze.fx: GCN / RDNA 2
-40% -> -60%, RDNA 3 / 4 -50% -> -62%; Zenteon_TurboGI.fx:268 -56% -> -67% on GCN. Easy mode chooses among equals on the chosen card by the share-weighted
change, so it gets these too.
Package run 52204183135 (45 packages, no failures) against 52043361212: best listed form for some family, share-weighted, better in 154
regions, worse in 2; lists 2291 -> 2464 forms. RDNA 3 / 4 gain in over 100 regions each, Ampere in 19.
Hardware dot products on AMD (asked 2026-12-28): none for fp32 from GCN 4 to RDNA 4. RGA (gfx900, gfx1030, gfx1100, gfx1201): dot(c, Rec.709)
= mul + 2 fma, (c.g * 2.0 + c.r) * 0.333 = fma + mul. OpBench's dot3 "vs base" of ~1 unit on GCN / RDNA 1-2 is the base's fault: mad with two
constants is two instructions there (mov + mad), so mad3v is 6 and so is dot3 with its mad. fp16: RDNA 4 uses v_dot2_f16_f16 for two of
the three terms, plus conversions. TeraScale 2 has a real one (VLIW, dot4).

## SM 6 in real programs (2026-12-28, GTX 1660 621.47 and UHD 630; DirectX-Graphics-Samples 6cbc15a)
Two of Microsoft's samples, shaders swapped as DXIL, GPU timestamps around the dispatch, original and variant in turns.
- D3D12RaytracingProceduralGeometry (lib_6_3, fixed time step, 1280x701): 98 regions. No facts: 1 variant, none cheaper on Turing. With the
  scene's real ranges as facts: 12 of 98 cheaper (469 -> 387, 2% of the math). DXIL 3681 -> 3671. SOPT_GROUP 0 compiles to the original's
  code. Pictures: 6 frames, 0 pixels differ. Time: +0.17% (5 runs each of 300 frames, medians 6.70-6.77 against 6.70-6.76 ms): no gain.
- D3D12nBodyGravity (cs_6_0, own harness, 20480 particles): 1 / sqrt(d) cubed. rsqrt(d) * rsqrt(d) * rsqrt(d) (the cheapest by the
  models, 32 -> 20): 0% on both, the drivers do it already. rsqrt(d) / d (32 -> 24): -5.5 to -5.9% on the GTX 1660 (five runs, both orders),
  +9 to +10% on the UHD 630. Largest velocity difference 4e-6 of 12. So the models price the original too high (1 / sqrt should cost one
  rsqrt), and on Turing a second special function beside the fp32 math costs less than the multiplies it saves. Not changed yet.
- --assumed is not safe: Fresnel's f0 + (1 - f0) * pow(1 - saturate(dot(-I, N)), 5) became saturate(1 - 2 * dot) with I and N in
  [-1000, 1000]: random points almost never give a dot product between 0 and 1. The same can happen with facts much wider than the truth.
- Fixed on the way: enums and typedefs of a namespace as types (RayType::Enum), 1.#INF, a function with a default argument that calls a
  prototype, ObjectToWorld3x4 and the other transforms (matrix of stand-in rows, no region reads them), a static computed from a static that
  is not const; the name guess "pixel position" no longer for float3 (it gave [0, 7680] for a point in space and dropped abs()).
- Loads now: 326 of 376 shaders of the whole repository without extra -I (most of the 50: include folders not given). Left: default
  arguments written only on the prototype, prototypes without a body, work graphs, RWTexture1DArray, <...> includes.

## Reciprocal square roots, small test points, MXAO (2026-12-28)
- 1 / sqrt(x) and a / sqrt(x) cost one rsqrt on every card now, and the sqrt counts only where something else reads it (divCosts;
  length and distance too). fxc and DXC keep sqrt + div, the drivers join them. Checked: GTX 1660 and UHD 630 (n-body, forms swapped as DXIL:
  +0.1 to +0.4% against the rsqrt form, noise), RGA gfx1100 and gfx1201 (v_rsq_f32 alone, the same code as inversesqrt). RGA's Vulkan mode gave no code for
  gfx900 and gfx1030, so GCN and RDNA 2 are assumed. sqrt(1 / x) stays two: the UHD 630 is 12 to 14% slower with it, AMD emits rcp + sqrt
  (the GTX 1660 runs it as fast as rsqrt). The enumerator's running cost still counts both, so it can only miss, never list too cheap.
- Verification has points at small values of wide inputs (smallPoints in points.cpp: up to 4096, scaled by 2^-0 to 2^-24, inputs beyond +-2).
  The Fresnel mistake above is caught now (test small_points_of_wide_inputs fails with the old points at 4096 and 262144).
- MXAO (iMMERSE f57d3af) by hand, sopt-host + sopt-timer, 1920x1080, original and variant in turns, 300 frames. Changed: the reciprocal of the
  sample count taken once, and the constant part of the sample position computed before the loop, so a mad is left inside it.
  Extreme (192 samples), GTX 1660: DX11 -2.1%, DX11 performance mode -2.3%, DX12 -1.1%, Vulkan -2.6%; Very High (72) -1.2%; Medium (16, the
  default) nothing. UHD 630, Medium: -0.6% of 7.6 ms, 68% of the frames, so uncertain. Control pair (same code twice): within 0.1%. The
  reciprocal alone: nothing, the driver does it. Picture at Extreme: 0 pixels differ. sopt does not see this one: it looks at one region at a time and does not
  move work out of loops.

## Outside code review of c932c4b (2026-12-29)
Each finding checked in the code or by a test before anything was changed.
- Fixed: a source rewrite (int to uint, vertex shader, blend stage, zero guard) in a shared header was decided by the first effect that
  includes it. Reproduced: a % b in a header, one effect with a >= 0, another down to -500: both got the uint form. sharedRewrites (classic.cpp)
  keeps one only when every effect of the run that uses the function found the same edits (test fx_shared_header_rewrite).
- Fixed: the crash report used the heap; with the heap unusable it crashed again and hung without a word (sopt-crash-test, run by ctest). It
  is built in static memory now, written to the console first, and a crash inside it ends the process.
- Fixed: --isa measured the rewrites of two effects with the same file name on the first one (a folder per effect now). An empty
  intersection of V3's enclosures fails the box (never seen: 0 of about 776000 intersections). static_assert: at most 64 ops (63 now).
- Not changed: Windows quote() (file names cannot hold a quote character), isin's slack (a missed peak costs less than its 1e-15 margin up to
  |x| ~ 1e8), valueHash (only rejected candidates stop early, only accepted ones are compared), the 512-byte cache key (about 200 used), NaN in
  min / max (don't-care), PNGs checked by signature only.
Package run 52310424882 (9bef6b0, all 48 jobs) against 52204183135: 2365 common regions, 13 originals priced lower (all with a root); of the rest 13 better, 7
worse. The small test points removed wrong forms: the vignette of CRT-NewPixie.fx:267 was listed as "bit-exact" and off by up to 0.6 where
its product is between 0.2 and 2; Glitch.fx:70's noise by up to 1. The lost regions in lumenite_* and geometry-functions.fxh are the dropped "pixel
position" guess for a float3 (2dc1434).
