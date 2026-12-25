# CLAUDE.md

SweetOpt (sopt / sopt-fx): a superoptimizer for ReShade FX, plain HLSL (SM 5 / 6: pixel, vertex, compute; the other stages' math too) and GLSL (fragment, vertex, compute) shaders.
It finds cheaper, verified alternatives to small pure arithmetic regions and writes them as user-selectable variants.
Also in this repo: GPU Blueprint (OpBench, TexBench, ShaderInfo: GPU measurement tools for Windows), Test Host (ReShade
on every API without a game), the web page (site/) and ReShade patches (tools/reshade). Design and milestones:
`docs/design.md` (Danish).

**History:** every decision, measurement and report up to 2026-10-09 is in `docs/notes/history.md` (the former, much
longer CLAUDE.md). grep it for a topic before re-deriving anything. New detailed notes (reports, bench numbers, findings)
go there or in the topic's own doc; CLAUDE.md keeps only rules, commands, layout, invariants and open items, in short form.

## Working with the owner
- Christian (CeeJay, SweetFX / ReShade). Communicates in Danish; wants brief, direct answers. Hardware (2026-10-20):
  GTX 1660 + UHD 630, a NUC (Iris 540), test PCs with a GT 530 and an AMD Radeon HD 6450 (TeraScale 2), a GT 1030 at
  his parents'. No modern AMD card (those numbers come from RGA and testers' reports).
- **Tokens are limited** (owner, 2026-10-09: weekly usage ran out fast). Keep turns lean: no long explanations, avoid
  re-reading large files, prefer GitHub Actions for heavy or repetitive work (they cost no tokens), batch tool calls.
- Do not implement your own improvisations or design changes without asking first. The agreed plan is fine; flag the rest.
- No personal data in the repository (GDPR, 2026-10-05): no names, handles or other details of testers next to reports,
  results or notes; a report is described by its hardware and driver only. Telling the owner in chat who uploaded a
  report is welcome (so he can thank them), never anywhere else.
- Only what the repo needs goes online (owner, 2026-10-27): plans, handoffs, briefs, questions and personal details go
  in local notes (`../sopt-notes`, outside the repo). CI logs stay code-free (no lines of other authors' effects).
- Fewer instructions at equal measured speed are still better (less power; faster once the bottleneck moves).
- When asking the owner to test or download something, repeat the links in that message (CI run / artifact links).
- Versions: raise the last digit of `project(sopt VERSION ...)` in CMakeLists.txt for every build sent to the owner or
  testers (now 0.11.4, test build; 0.11.3 draft release 2026-12-16; 0.11.0 released 2026-11-30); the next test build is 0.11.5.
- CHANGELOG.md: one `## <version>` section per release, add to the top section as things land (release.yml copies it).
  Changelog, release notes and README.md are for laymen (owner, 2026-10-10): plain English, short, what changes for the
  user, no option names or internals (those go in docs/notes/history.md, docs/technical.md).
- PNGs sent to the owner or committed: ECT -5 first (`ect -5 -strip -quiet`, oxipng -o 4 as fallback).
- Commits: no model IDs anywhere in the repo. End commit messages with the session's attribution trailer.

## Commands
- Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j8`
- Tests: `ctest --test-dir build --output-on-failure` (or `build/sopt-tests [filter]`)
- CLI: `build/sopt examples/screen.sopt --stats`; library check: `build/sopt --check-library [--library-file F]`
- FX: `build/sopt-fx -I <reshade-shaders>/Shaders -o out <dir or .fx>... [--isa --sass --backends]`
  (`--list --skips` shows regions / facts / skip reasons; `--region F[:L]` searches matching regions only)
- Bench (run before / after any search or cost change, back to back, same machine):
  `build/sopt-bench --examples examples --time 30` and `build/sopt-bench --planted 12 --size 3 --inputs 3 --time 30`
- Measurement tools (live in the session scratchpad; rebuild / fetch when missing): `SOPT_FXSTAT` (RTI fxstat),
  `SOPT_RGA` (RGA 2.14 Linux), `SOPT_PTXAS` / `SOPT_NVDISASM` (pip nvidia-cuda-nvcc-cu12 / nvidia-cuda-nvdisasm),
  `SOPT_FXC` (sopt-fxc.exe under Wine with Microsoft's d3dcompiler_47.dll). OpBench / TexBench shaders can be compiled
  with fxc under Wine through a harness that #includes the .cpp (history: "f16/harness.cpp").
- Windows tools cross-build with mingw for Wine checks; the real Windows builds come from CI (MSVC).

## Releases and CI
- CI (ci.yml) on every push: Linux/MSVC builds, tests, artifacts SweetOpt-<v>-windows-x64, GPU-Blueprint-<v>, Test-Host-<v>.
- Release: PR to main (check for a PR template), owner merges, run release.yml manually on main = draft release, owner
  publishes (this session cannot push tags). The steam-survey workflow runs by itself on the 4th and 12th of each month
  (Steam publishes early in a month, for the month before): never run it by hand before a release (owner, 2026-10-19).
- pages.yml builds the site (tools/site/build.py) from docs/opbench / texbench; optimize-pngs.yml compresses report PNGs.
- After adding OpBench / StageBench reports: rerun `tools/windows/gen_expected.py` (writes tools/windows/expected.hpp,
  family values per stage: cs from docs/opbench, ps / vs from docs/stagebench).
- 0.7.0 released 2026-10-09. Next: the open review items (open item 1), then fp16 step 2.
- effect-packages.yml (monthly / manual): sopt-fx on every package in ReShade's EffectPackages.ini; fails on crashes,
  timeouts and variants that do not parse. Check its summary before a release.
- Bot pushes (report-intake, steam-survey, optimize-pngs) start no CI run; release.yml runs the tests itself.
- intrinsics.yml (manual, or on changes to bench/intrinsics): each intrinsic alone searched deep per model (default
  1800 s, 4 models, one job each); bench/intrinsics/summary.py prints what got cheaper and how deep each search got.

## GPU Blueprint report intake (only when the owner says "check Dropbox")
The scheduled check is disabled (trigger trig_01RggLdp3vQTNdxhpVXZhXFa, owner 2026-10-09: tokens). Procedure:
1. Dropbox list_folder "/Apps/GPU Blueprint/Reports" (recursive; was /Uploads/GPU Blueprint until 2026-10-09); touch no other folder. Uploads: "<uploader> - <file>".
2. Per zip: Dropbox download_link (single use, never preview) + curl, unzip in a fresh folder. Fallback: Dropbox fetch
   (text files concatenated, each after a line with its name; no PNGs).
3. Valid: OpBench / TexBench / StageBench CSVs with "# OpBench <v>" / "# TexBench <v>" / "# StageBench <v>" (+ "# stage: ps|vs") headers and numeric rows; ShaderInfo .txt
   starting with "GPU: "; TexBench order PNGs next to a valid TexBench CSV; a tool header + "# stopped:" with fewer rows
   goes to docs/stopped/<tool>-<gpu>[-stage] (which cards / drivers fail, and where). Everything else is junk.
4. Save to docs/opbench, docs/texbench (+ PNGs), docs/stagebench (`<gpu>-ps|vs`), docs/shaderinfo as `<vendor>-<gpu>.csv|.txt|-order*.png` (never
   overwrite: -2, -3 ...), a short note per GPU in docs/notes/history.md (family match, drift, consensus, new / odd;
   TexBench time and scores), gen_expected.py if OpBench reports came in, commit, push.
5. Only after the push delete every file in the folder. 6. Tell the owner per GPU what came in (uploader name in chat).
- Action (owner's wish, no tokens): .github/workflows/report-intake.yml + tools/site/report_intake.py (every 6 h on main,
  commits reports + docs/notes/intake-log.md, regenerates expected.hpp, then deletes the uploads). Needs the repo secrets
  DROPBOX_APP_KEY / DROPBOX_APP_SECRET / DROPBOX_REFRESH_TOKEN (app-folder app "GPU Blueprint") and the repo variable
  DROPBOX_FOLDER=/Reports (app-relative). On main since 0.7.0; check its runs if reports stop arriving.

## Layout
(Per-file map with a flow diagram: docs/code-map.md; update it when files are added, moved or change purpose.)
- `src/ir`: ops (`ops.cpp`: op table, exactness, cost models, `CostModel::opCost` / `divCost` / `binaryCost`, HalfCosts),
  float32 evaluator (`evalNode`), hash-consed Expr DAG (`expr.cpp`: dagCost / nodeCosts / divCosts / fusedArg /
  foldedNodes (AMD omod / min3, fuse bits) / scheduleMetrics, printers incl. `toGlsl`), `.sopt` parser.
- `src/verify`: sample points (incl. special values, threshold points), block evaluation, budgets, accuracy rule
  (`verify/exact`), V2 exhaustive, V3 interval bounds (`bound.cpp`), problem inputs (`problems.cpp`).
- `src/search`: `enumerator` (bottom-up by cost, observational equivalence, affine / inner fits, top-down split, two-phase,
  best-so-far bound, overflow, disk bank), `driver` (CEGIS, stage-2 filter, V1 verification, library pre-pass, cache),
  `library.cpp` (rewrite rules from library/rewrites.txt), `subtrees.cpp`, `cuts.cpp`, `generalize.cpp`, `reshape.cpp`.
- `src/measure`: `isa` (fxstat + RGA, or RGA GLSL mode), `sass` (ptxas + nvdisasm), `backends` (SPIR-V alu, fxc DXBC).
- `src/fx`: `frontend` (loadEffect, extractRegions, ranges, facts, budgets; HLSL / GLSL modes), `variants` (compiledCost,
  variant files, report, easyPicks, sopt-found.md), `platforms` (12 GPU families, Steam shares), `classic.cpp` /
  `hoist.cpp` / `blend.cpp` (classical rewrites: tables, vertex shader moves, blend stage).
- `src/cli`: `main.cpp` (sopt), `fx_main.cpp` (sopt-fx), `console` (titles, progress bars, window title progress).
- `third_party/reshadefx`: ReShade 6.8.0 FX lexer / preprocessor / parser with small hooks (symbolic macros, HLSL / GLSL
  modes, named expressions); `src/fx/codegen` records its codegen as a dataflow graph.
- `tools/windows`: opbench (OpBench; StageBench = the same source with SOPT_STAGEBENCH), texbench (TexBench), shaderinfo (ShaderInfo), benchkit.hpp (shared console /
  timing), host (sopt-host), timer (sopt-timer ReShade add-on), GPU-Blueprint.bat / SweetOpt.bat / Test-Host.bat menus,
  docs/*.html (shipped guides), stage.ps1, expected.hpp. `tools/reshade`: ReShade patches, IEEE754 test effect.
  `tools/bitsearch`: integer decoder search (sopt-bitsearch). `tools/site`: site build, Steam share script. `tools/sweetfx`: proposed SweetFX changes, BlendModes.fxh.
- Data: docs/opbench, docs/texbench (+ FINDINGS.md), docs/shaderinfo; data/steam-gpu-share.txt; library/rewrites.txt
  (+ library/found/); docs/inexact-tricks.md (every not-exact / conditional trick with its limits: add new ones there).
- `bench/bench.cpp` + `examples/*.sopt` (`# expect:`).

## Invariants (do not break)
- CPU evaluation is the float32 reference: never FP contraction or fast-math (`-ffp-contract=off`, MSVC `/fp:precise`),
  `f` suffixes, no double inside evaluation. `eval_golden_exact_ops` hashes must match on MSVC, GCC and Clang.
- Every non-leaf op costs >= 1 in every cost model (fusedAdd too); bank entries in cost order, operands at lower index.
- Undefined inputs are don't-care (points where the target is not finite are skipped).
- Accuracy rule: a candidate passes a point within the budget of the float32 original or at least as close to the exact
  value (double, metrics only); not for Exact budgets. Less accurate candidates are listed as such (`--loose`).
  Rel budgets are relative to max(|t|, error scale). Noise guard: if the original itself is far from exact math (hashes),
  exact-based rules are off.
- Verification points include coincidence points (every input on its range in eighths, and 0): == / != candidates
  that are wrong only where inputs meet (x + y == z) were passed by random samples (2026-10-10).
- Six verification profiles incl. gpu+ / gpu- (inexact ops one float step off). Inexact ops (rcp, rsqrt, div, exp, log,
  sin, cos, pow, exp2, log2) are never bit-exact.
- Contraction rule: `fusedArg` in expr.cpp (an add/sub over a single-use mul or div is one fma).
- Divisions cost as compilers emit them: one reciprocal per distinct divisor (shared with rcp(b)), a multiply per
  component, nothing for a compile-time divisor (`divCosts`, checked with RGA and ptxas).
- Pure helpers (lerp, step, smoothstep, dot, length, normalize, distance) are not enumerated; their expansions are.
- Every new search technique goes behind a flag and must improve the bench before becoming default (unless the owner
  decides). Tests of what the bank alone reaches turn off overflow, shared leaves, subtrees, cuts, top-down, two-phase,
  library.
- `precise` regions keep float semantics. Variants that rely on `precise` are never written (`needsPrecise`): drivers
  cancel `(x + c) - c` even then on some card and API pairs (2026-11-03, docs/inexact-tricks.md).
- Variants of regions with assumed (unproven) ranges are not written; facts files / `--ask` supply ranges.
- acos / asin / atan / atan2 / float % are built as fxc writes them: their ReShade FX variants are DirectX-only
  (`fxcOnly`: guard `__RENDERER__ < 0x10000`, no easy pick), GLSL regions with them are skipped (owner, 2026-11-13).
- TEXCOORD is [0, 1] by convention only where what the vertex shader writes depends on the vertex number alone
  (`inputConvention`; plain HLSL / GLSL: always, there are no passes).

## Facts worth keeping in mind
- Cost models (all from OpBench, docs/opbench): nvidia-ampere (default since 2026-10-10: largest Steam group), rdna3 (RX 7900 GRE), amd-rdna2, amd-rdna4, amd-gcn5, amd-gcn4,
  amd-terascale2, nvidia-fermi (GT / GTX 400 / 500, from StageBench ps, 2026-10-31), nvidia-maxwell1 (GM107/108) / maxwell2 (GM20x; "nvidia-maxwell" still accepted) / pascal / turing (GTX 16) / turing-rtx (RTX 20, same fp32 table; split 2026-10-21 for fp16 in
  pixel shaders) / ampere (RTX 30, also the RTX 2050) / ada (RTX 40) / blackwell, intel-gen6 (Sandy Bridge, 2026-10-24) / gen7.5 / gen9 / gen12 / xe2 (Arc B),
  plus rdna3-rga (old instruction counts), nvidia (ptxas), generic, search (enumeration order). New cards that differ
  get their own model, identical ones share. amd-gcn4 (Polaris) added 2026-11-08: GCN 5 with sin / cos 32, no fp16 gain, no GFX9 fused integer ops.
- min16float: ReShade writes it as min16float only on D3D10-12 (D3D9 float, OpenGL mediump = ignored, Vulkan
  RelaxedPrecision = ignored by AMD's compiler). fp16 is faster only on AMD GCN 5 / RDNA 2 (packed) and Intel Gen9 / Gen12,
  NVIDIA Turing for vec3 mad only (in pixel / vertex shaders only on RTX 20); not on Xe2, Ampere+, RDNA 3 / 4 (HalfCosts in ops.cpp; per-family table in history,
  2026-10-12). One cost model per GPU family (owner, 2026-10-12); driver splits are listed in history.md.
- ReShade FX has no wave intrinsics / SM6 features (owner: ReShade adds features once widely supported).
- fxc -O3 folds (x + c) - c and assumes no NaN / inf on inputs; drivers turn x / const into a multiply and share
  reciprocals.

## Open items (details: docs/notes/history.md)
1. Ponytail code review 2026-10-09, all items done 2026-10-10 (PR #21): -o on a source folder refused, complete cache
   key, tools/site/test_report_intake.py + expected.hpp check in ci.yml, shared search options (src/search/options.cpp,
   `parseSearchOption`: add new search flags there, not in main.cpp / fx_main.cpp / bench.cpp).
2. fp16 variants (owner's go): step 1 done (OpBench max16 / log2_16 / mad16v3 / mix16, HalfCosts). Next: step 2 fp16
   evaluator (half / float / mixed profiles), 3 half variants with conversions at region edges in the GPU-family table,
   4 output only for D3D10-12, 5 corpus A/B + sopt-timer test on the owner's NUC (Gen9 should gain, GTX 1660 control).
3. Uniform zero guard: done 2026-10-28 (fx/guard.cpp, switch Z, --no-zero-guard; SweetFX: CAS, Tonemap, Vibrance).
4. STOKE-style stochastic search: built 2026-10-28, bench: identical bests; removed 2026-11-05 (history).
5. Waiting on others: IEEE 754 test results for crosire (tools/reshade/IEEE754.md); ReShade patches (UPSTREAM.md);
   intrinsics report (tools/reshade/INTRINSICS.md: missing intrinsics, round / clamp / smoothstep / saturate across APIs).
6. Planned / parked: `--poly` approximation mode; test package from the full corpus run; M5 rest (probe effect, facts
   database, `__DEVICE__` paths); M4 harness results merged into reports; Layer.fx 2.0 (questions asked); noise mode;
   driver-statistics (ShaderInfo) as a measured source (wait for reports); pruning sopt options (later).
10. Stage-aware costs (owner, 2026-10-16): pixel shader costs for pixel shaders, compute for compute (StageBench,
   docs/stagebench); investigate every cs / ps / vs difference (fxc or driver?) before modelling it (history: mulpre).
   (x << k) +- x as fxc's / DXC's imul: done 2026-12-16 (kShlAddIsMul, GCN 4 only; GCN 5 and RDNA cost the same
   both ways, TeraScale 2 pays about half an op: not modelled).
11. Re-optimize what sopt found (owner, 2026-10-25, for when sopt has improved): run the current sopt on every found
   rule's original (library/found/, 1165 from the 0.6.4 corpus run; library/rewrites.txt's "found by sopt" rules) and
   compare with the found replacement; owner, sopt and Claude then try to beat them by hand too. An Action, not tokens. Not yet
   (owner, 2026-10-27): each improvement of sopt may find more, so it runs once sopt stops improving much.
9. Search misses (owner, 2026-11-05 / 08; corpus A/B in history). Goal: fewer regions where the search misses, by
   fixing causes, not by relying on seed luck. Default since 2026-11-08: keep stage-2 survivors across a CEGIS restart,
   full time per restart (--no-keep-survivors / --no-full-restarts). Off: --fp-coincidence (fixed, small plus),
   --td-spread (small plus), --fp-more (mixed), --td-pairs, --td-random-points (worse), --library-regroup (rarely finds
   anything). --affine-leaves, --more-consts
   (forms the bank could not hold) win 129 regions and lose 46 as the only search, so a second search from scratch uses them after the
   normal one: default since 2026-12-25 (128 regions better, 8 worse, 80% more time; --no-second-search; history 2026-12-22).
7. sign() fast forms: 383 reports (2026-12-16): mad(saturate(mad(x, 1e38, 0.5)), 2.0, -1.0) is the cheapest nearly
   everywhere, clamp(x * 1e38, -1.0, 1.0) on Turing (12 against 16) and in AMD vertex shaders; the select form is dropped.
   Open: the Turing models price clamp = sign (8), so sopt does not offer it there (min / max run beside the fma).
8. Intrinsics sopt still skips (75 effects, 2026-10-10): mul() (matrices) 18, fwidth 8 (needs neighbours: never). Done
   2026-10-10 (+42 regions): float % / %= (fxc's fmod), all / any (also of a vector comparison), asin / acos (fxc's
   A&S polynomial), a bool read as float (cond ? 1 : 0), atan / atan2, mul() of matrix variables (2026-10-28), uniform
   matrices (2026-10-31, rows as inputs M[r]).
