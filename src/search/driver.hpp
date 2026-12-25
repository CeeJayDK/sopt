#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "search/enumerator.hpp"
#include "verify/problems.hpp"
#include "verify/verify.hpp"

namespace sopt {

struct Library;

struct Options {
  uint32_t numTests = 32;        // fingerprint points
  uint32_t stage2Points = 4096;  // CEGIS filter
  size_t v1Points = 1u << 20;    // dense sampling verification
  // V2: after V1, the cheapest v2Candidates alternatives are checked on every point of
  // the input domain when it has at most v2Max points (e.g. 256^3 for an 8-bit RGB
  // input). 0 disables.
  uint64_t v2Max = 1ull << 24;
  uint32_t v2Candidates = 20;
  // V3 (M7; verify/bound.hpp): a formal error bound by interval subdivision for the
  // cheapest v3Candidates accepted alternatives when V2 does not apply (continuous
  // domains); v3Time seconds / v3MaxBoxes boxes each. Adds a proof, rejects nothing.
  bool v3 = true;  // default (owner, 2026-09-28); --no-v3
  uint32_t v3Candidates = 3;
  double v3Time = 2.0;
  uint64_t v3MaxBoxes = 200000;
  uint32_t maxIterations = 8;    // CEGIS restarts
  uint32_t maxCexPerIteration = 64;
  uint32_t maxAlternatives = 50; // stop V1 verification after this many distinct variants
  uint64_t seed = 1;
  // Programs with compile-time inputs (preprocessor definitions): search with them set
  // to their current value, then generalize the candidates' numeric constants into
  // expressions of those inputs (e.g. 0.001001001 = 1 / (F - 1)) and verify over the
  // whole range. The search itself cannot build such constants at useful depths.
  bool specialize = true;
  // Owner's accuracy rule (Budget::vsExact): off = candidates must stay within the
  // budget of the float32 original everywhere.
  bool exactRule = true;
  // Also keep less accurate candidates (Budget::loose; 0 = off): up to maxLoose of them,
  // classified Klass::LessAccurate.
  double loose = 0.0;
  uint32_t maxLoose = 10;
  // Accuracy variants (owner, 2026-09-26): candidates that are not cheaper but clearly more
  // accurate than the original against exact math (Accepted::moreAccurate: error at most
  // 1/4 of the original's, needs the accuracy rule) are kept up to accuracySlack above the
  // target's static cost. Also enables SearchConfig::rational.
  bool accuracyVariants = true;
  uint32_t accuracySlack = 8;
  // Subtree search (M7, flag): when the bottom-up search hits a limit, search the
  // target's subexpressions of cost <= subtreeMaxCost (at most maxSubtrees, largest
  // first, subtreeTime seconds each) and offer the whole expression with the cheaper
  // forms put back as candidates (search/subtrees.hpp).
  bool subtrees = true;   // default (owner, 2026-09-27); --no-subtrees
  double subtreeTime = 1.0;
  uint32_t subtreeMaxCost = 64;
  uint32_t maxSubtrees = 24;
  // Cut points (M7; search/cuts.hpp): when the bottom-up search hits a limit,
  // split the target at nodes that the rest depends on for everything below them, search
  // both parts on their own (at most maxCuts cuts, cutTime seconds per part) and offer
  // the combinations as candidates.
  bool cuts = true;  // default (owner, 2026-09-27); --no-cuts
  double cutTime = 1.0;
  uint32_t maxCuts = 8;
  // Rewrite library (owner, 2026-09-29; search/library.hpp, flag --library): before the
  // search, the target is rewritten with the library's rules; the forms become candidates,
  // the cheapest verified one starts the best-so-far bound, and its subexpressions are
  // extra shared leaves and subtree / cut points. libraryRules: the rules (nullptr = the
  // default library, library/rewrites.txt). Default (owner, 2026-09-29); --no-library.
  bool library = true;
  const Library* libraryRules = nullptr;
  uint32_t librarySteps = 4;
  uint32_t libraryForms = 256;
  // Experiments (owner, 2026-10-11; behind flags until the bench decides):
  // --library-regroup: the library also matches chains of || / && / min / max regrouped into pairs (exact: these
  //   are associative and commutative), so a rule for two values applies to any two of the chain.
  // --fp-coincidence: the fingerprint points also hold every input at 0 and every pair of inputs at 0 together:
  //   Bool expressions that differ only there (z != 0 || w != 0 vs z != 0) stay apart in the bank.
  bool libraryRegroup = false;
  bool fpCoincidence = false;
  // Points where exact math is not finite (the original is finite only by float rounding, e.g. x / (y + 1e-10) at
  //   y = -1e-10) are don't-care, like points where the original is not finite. Default since 2026-11-10 (owner);
  //   --no-exact-undefined turns it off.
  bool exactUndefined = true;
  // Verification points at jumps (floor / ceil / round / trunc / frac change their integer part) and at cancellations
  //   (an add / sub / mad / dot crosses zero), found like the comparison boundaries (owner, 2026-11-10: results
  //   there must not depend on the seed). --no-jump-points / --no-cancel-points turn them off.
  bool jumpPoints = true;
  bool cancelPoints = true;
  // Search experiments (owner, 2026-11-05: the goal is the most optimal shaders; corpus decides):
  // --fp-more: fingerprint points also at the special points that did not fit, threshold points and inputs pairwise
  //   equal (on top of the random points). --keep-survivors: candidates that passed stage 2 stay candidates after a
  //   CEGIS restart (they were dropped). --full-restarts: each restart gets the whole time limit (it got what was
  //   left, at least a tenth). --seeds N: the search runs with N seeds, each starting from the earlier seeds' finds
  //   (as a later run starts from sopt-cache.txt); the cheapest result is kept.
  bool fpMore = false;
  bool keepSurvivors = true;   // default (owner, 2026-11-08, corpus); --no-keep-survivors
  bool fullRestarts = true;    // default (owner, 2026-11-08, corpus); --no-full-restarts
  // --bound-recheck: when nothing that passed full verification is at or below the bound the search started with
  //   (a library form or an earlier find that passed stage 2 only), search once more without that bound.
  bool boundRecheck = false;
  // --keep-accepted: a restart after full verification (another candidate gave a counterexample) keeps the forms
  //   that passed it as candidates, as --keep-survivors does for the restart after stage 2.
  bool keepAccepted = false;
  uint32_t seeds = 1;
  // --refine N: up to N rounds with the same seed, each starting from the earlier rounds' finds (their parts become
  // shared leaves); stops after a round that finds nothing cheaper (2026-11-08, cause of --seeds' wins).
  uint32_t refine = 3;  // default (owner, 2026-11-08, corpus); --refine 1 turns it off
  // After those rounds a second search from scratch with --affine-leaves and --more-consts, kept when it is cheaper. As
  // the only search the two switches lose regions (more entries per cost level).
  // The tests turn it off: it would hide what the normal search no longer finds.
  bool secondSearch = true;  // default (owner, 2026-12-25, corpus); --no-second-search
  bool noiseShare = true;  // default (owner, 2026-11-08, corpus); --no-noise-share; see followsExact
  bool noiseParts = true;  // the noise guard on every part too (owner, 2026-11-12); --no-noise-parts; see followsExact
  // --parts-always: subtree and cut searches also when the bottom-up search finished within its limits. "Finished" only means
  // nothing cheaper in the bank's space (no vector constructors, no helpers), so a region found its form only when it ran out of time.
  bool partsAlways = true;  // default (owner, 2026-11-09, corpus at 5 s); --no-parts-always
  // The previous run's results (owner, 2026-10-09: "the next run could start with the variants found in the previous
  // run"; sopt-fx keeps them in sopt-cache.txt): candidates over this program's inputs, verified again like the
  // library's forms; the cheapest that passes stage 2 starts the best-so-far bound. previousOnly: nothing about the
  // region changed, so no search runs; the earlier candidates are only verified again.
  std::vector<Expr> previous;
  bool previousOnly = false;
  // Scheduling measures (owner, 2026-10-08; scheduleMetrics, search/reshape.hpp): reshaped forms
  // of the target (math grouped by rate, the last fetch entering last) are candidates, accepted
  // candidates carry the performance mode cost, tail and critical path, ties are broken by them,
  // and candidates up to accuracySlack above the target that improve the other mode's cost or the
  // tail are kept (Accepted::otherModeFaster / betterScheduling). --no-schedule.
  bool schedule = true;
  // The performance mode cost (uniforms folded) is the main cost and the normal cost the
  // secondary one (--perf-mode-first); default the other way round (owner).
  bool perfFirst = false;
  unsigned threads = 0;          // 0 = hardware concurrency
  SearchConfig search;
};

struct Accepted {
  Expr expr;
  std::string text;
  uint32_t cost = 0;
  Klass klass = Klass::Within;
  Metrics worst;  // worst case over all semantic profiles
  bool exhaustive = false;  // verified on the whole domain (V2), worst is over all of it
  // V3 (Options::v3): proven within the budget on the whole domain, or on this share of
  // its volume; proofBound: the largest proven |candidate - original| bound.
  bool proven = false;
  double provenFraction = 0.0;
  double proofBound = 0.0;
  // Input values where it still fails (e.g. a division by zero at one value); owner:
  // kept and marked, the user decides; never picked by SOPT_AUTO.
  std::vector<ProblemRange> problems;
  // Clearly more accurate than the original against exact math (Options::accuracyVariants).
  bool moreAccurate = false;
  // Scheduling measures (Options::schedule): the cost without and with performance mode (cost
  // is one of them, Options::perfFirst), the tail after the last fetch and the critical path.
  uint32_t normalCost = 0;
  uint32_t perfCost = 0;
  uint32_t tail = 0;
  uint32_t critical = 0;
  // Not cheaper by the main cost, but cheaper by the other mode's cost (normally: faster in
  // performance mode), or a shorter tail: kept for that (Options::schedule).
  bool otherModeFaster = false;
  bool betterScheduling = false;
};

struct RunResult {
  uint32_t targetCost = 0;
  uint32_t targetNormalCost = 0, targetPerfCost = 0, targetTail = 0, targetCritical = 0;  // see Accepted
  std::string targetText;
  std::vector<Accepted> accepted;
  Metrics targetExact;  // the original's error against the exact values (accuracy rule)
  // The float32 original does not follow exact math (max error vs exact > 10% of its
  // range, e.g. frac(sin(x) * 43758.5) noise): the accuracy rule and the error-scale
  // floor of Rel budgets were off.
  bool exactOff = false;
  SearchStats search;  // stats of the final iteration
  uint32_t iterations = 0;
  uint64_t counterexamples = 0;
  uint64_t rejectedStage2 = 0;
  uint64_t rejectedV1 = 0;
  uint64_t rejectedProfiles = 0;
  uint32_t boundRechecks = 0;  // --bound-recheck: searches run again without the starting bound
  uint64_t rejectedV2 = 0;
  uint64_t v2Checks = 0;  // candidates checked on every point (V2)
  uint32_t subtreeSearches = 0;  // Options::subtrees: subexpressions searched (not cached)
  double subtreeSec = 0.0;
  double v3Sec = 0.0;  // Options::v3
  uint32_t libraryForms = 0;     // Options::library: rewritten forms tried
  uint32_t libraryBest = 0;      // ... cost of the cheapest one that passed stage 2 (0 = none)
  uint32_t previousBest = 0;     // Options::previous: cost of the cheapest that passed stage 2 (0 = none)
  uint32_t cutSearches = 0;  // Options::cuts: parts searched (not cached)
  double cutSec = 0.0;
  uint64_t v2Points = 0;  // domain size when V2 applied, else 0  // passed ref but failed mix/fma/gpu
  double searchSec = 0.0;
  double verifySec = 0.0;
  double totalSec = 0.0;
};

RunResult optimize(const Program& prog, const Options& opt);
// optimize() for programs with compile-time inputs (see Options::specialize).
RunResult optimizeSpecialized(const Program& prog, const Options& opt);

}  // namespace sopt
