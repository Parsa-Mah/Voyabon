# AI-First Authoring, Communication, and Token-Efficiency Research

**Status:** research recorded in EV-171 (2026-12-31). The proposals in this document remain
recommendations/candidates for approval, not implemented behavior. Phase 8b is active (EV-170);
M8b.0 was delivered in EV-172 (see [`2d-runtime.md`](2d-runtime.md) §4.11 and
[`AIWorkflow.md`](AIWorkflow.md) EV-172); M8b.1 is complete (EV-173) and M8b.2-M8b.5 are not started. The existing teaching
surface remains as documented in [`ai-context.md`](ai-context.md).

**Scope:** ways for the creator, AI agents, and the Voyabon engine to communicate in both
directions toward the exact human intent; token-consumption optimization for agent/engine
interaction; and AI/game-research methods relevant to Voyabon's Phase 8b authoring/runtime work.
The companion document [`2d-runtime.md`](2d-runtime.md) covers runtime/scene/physics/audio/
animation/tilemap/particle/authoring research and external projects. External projects/papers are
reference-only; no code is copied and no new dependency is adopted here.

Related documents:

- [`ai-context.md`](ai-context.md) - current teaching layer, progressive disclosure, eval suite,
  and source list (the baseline this research extends).
- [`blueprint.md`](blueprint.md) - AI-native IDE vision.
- [`2d-runtime.md`](2d-runtime.md) - Phase 8b runtime/scene/authoring research.
- [`roadmap.md`](roadmap.md), [`status.md`](status.md), [`AIWorkflow.md`](AIWorkflow.md) (EV-171).

---

## 1. Current surface audit (measured 2026-12-31)

### 1.1 What exists

| Surface | State |
|---|---|
| Typed API | `voyabon-api` single mutation/query path; `Client::describe()` machine-readable method manifest; canonical JSON/ETags/atomic writes; schemas exported `voyabon schema --kind ...` |
| CLI | `voyabon` headless commands including validate/compile/check/run/simulate/balance/matchup/sensitivity/format-check/series/sealed/draft/tournament/index/asset/template/skills/eval/code/lsp/merge/history/handoff/token/service; mostly JSON/machine-readable |
| Legacy stdio MCP | 19 tools (cards/effects/compile/check/simulation/schema/assets/templates/diagnose_replay/skills); newline JSON-RPC, bounded 1 MiB line, read/write permissions |
| Modern service MCP | 21 tools on loopback HTTP (`2026-07-28` subset) including `search`/`execute` (code mode), resources (`voyabon://manifest`, schema, docs, examples, project objects, reports, skills), six workflow prompts |
| Code mode | `voyabon-code`: generated JS SDK + TypeScript declarations from `describe()`, deterministic search catalog, capability-bound QuickJS-ng runtime; per-call scopes/audit/approval, caps (32 default calls/1 s/128 KiB output; 64 KiB script; etc.); service `code.search`/`code.execute` and modern MCP `search`/`execute` |
| Agent Skills | 5 shipped `SKILL.md` skills with frontmatter (`name`, `description`, allowed-tools), reference files, project > docs > cwd precedence, validation/limits |
| Evals | `voyabon-eval` deterministic transcript suite (`evals/cardforge-baseline.json`, 8 tasks, held-out split), checks tool selection/schema/required tools/check pass/turn+token budgets/skill presence; fixtures validate harness, not model quality |
| Repo agent context | `AGENTS.md`, `AIHelper.md`, `llms.txt`, `documents/ai-context.md`; read-first workflow and hard rules |

### 1.2 Measured byte sizes (token estimates)

Raw `wc -c` measurements (token counts are approximate at ~4 bytes/token; actual tokenizers vary;
they are still useful for relative budgets and the tokenizer-cost conversation):

| Artifact | Bytes | Rough token estimate |
|---|---:|---:|
| `voyabon schema --kind all` output (project schema bundle) | 60,679 | ~15k |
| `voyabon schema --kind api` (API manifest alone) | 31,837 | ~8k |
| `documents/ai-context.md` | 35,245 | ~8.8k |
| `AGENTS.md` | 21,755 | ~5.4k |
| `AIHelper.md` | 17,948 | ~4.5k |
| `llms.txt` | 21,415 | ~5.4k |
| 5 shipped `SKILL.md` bodies (all loaded) | 28,969 | ~7.3k |
| 5 shipped skill reference files (all loaded) | 17,485 | ~4.4k |
| `documents/2d-renderer.md` | 109,050 | ~27k |
| `documents/engine-design.md` | 170,299 | ~43k |
| `documents/roadmap.md` | 153,911 | ~39k |
| `documents/AIWorkflow.md` | 609,624 | ~152k |

Findings: progressive disclosure is already the right architecture, but the **full schema bundle
(~15k tokens), full API manifest (~8k), and any accidental full-doc dump are expensive per turn**;
tool catalogs/tool outputs and repeated tool descriptions are the largest controllable costs, as
the external research below confirms. Long-term decision/evidence logs must be linked/searched,
not loaded wholesale. The manifest/schema are static per build and good candidates for stable
prompt caching plus on-demand slice/search.

---

## 2. Research findings: creator ↔ AI ↔ engine communication

### 2.1 Human-AI interaction principles and intent

- **Mixed-initiative user interfaces (Horvitz, CHI 1999):** principles for agents that must guess
  about user needs: consider uncertainty about goals/actions, weigh user cost/benefit of
  interruption, minimize cost of poor guesses, exploit inexpensive evidence, ask only when
  valuable, and make initiative-switching natural. Directly applicable to when an agent should
  ask a clarifying question vs proceed with a reversible default.
- **Guidelines for Human-AI Interaction (Amershi et al., CHI 2019, 18 validated guidelines):**
  make clear what the system can do, make clear how well it can do it, time services based on
  context, show contextually relevant information, match relevant social norms, mitigate social
  biases, support efficient invocation/dismissal/correction, scope services when in doubt, make
  clear why the system did what it did, remember recent interactions, learn from user behavior,
  update/adapt cautiously, encourage granular feedback, convey consequences of actions, provide
  global controls, notify users about changes, and provide help/documentation. These map cleanly
  to Voyabon's permission/approval/audit, previews/diffs, deterministic replay evidence, and
  structured diagnostics.
- **Intent as an interaction object (2026 taxonomy; 198 co-creative systems across 11 SIGCHI
  venues):** six facets of intent; systems address different forms of incomplete intent with
  different strategies; intent is rarely represented as an interaction object and authorship
  provenance is rarely tracked. Voyabon's project documents are already shared objects, but
  creator intent/acceptance criteria are not yet explicit engine artifacts.
- **Back-Briefing (2026 arXiv 2612.18539):** direct answering forces users to verify completion;
  proactive questioning interrupts; a concise task brief delivered with the answer lets users
  gauge progress quickly. For Voyabon: agents should return a compact brief of goal, assumptions,
  changes, evidence/tests, and open questions alongside results.
- **Ambiguity/clarification research (2024-2026):** models often recognize ambiguity when asked
  to judge it but rarely ask clarifying questions in normal QA/code generation
  ([2605.25284](https://arxiv.org/abs/2605.25284)); targeted clarification improves coding
  assistants ([2507.21285](https://arxiv.org/abs/2507.21285)); benchmarks like ClarifyCodeBench
  and CONTRA evaluate whether agents ask high-value questions vs silently assume. Implication:
  clarifying behavior must be explicitly designed/evalled, not left to model defaults.
- **Intent alignment via human communication strategies (2024 arXiv 2405.05678):** human-human
  communication uses strategies that can inform intent specification between humans and AI;
  supports structured briefs/examples/acceptance criteria over one-shot prompts.

### 2.2 AI and game design/mechanisms research

- **AI for Games in the Foundation Model Era (2026 survey, arXiv 2609.16679):** organizes the
  literature into six roles: playing/acting, modeling players and games, designing games,
  building/maintaining games, runtime generation/adaptation, and evaluation. Voyabon's
  opportunities span designing, building, runtime adaptation, and evaluation.
- **Game Generation via LLMs (2024):** LLM framework generates game rules and levels in a video
  game description language; supports a closed representable language over unrestricted code.
  Voyabon already has a closed card effect DSL + schema + deterministic simulation; the next
  step is letting agents iterate on scenes/prefabs/rules with verifier feedback.
- **Automatic Game Design via Mechanic Generation (2019):** composable mechanic representation +
  constraint solver/planner to generate mechanics subject to design/playability requirements.
- **Mechanic Maker (2024):** synthesizes game mechanics from examples via symbolic learning
  program synthesis; non-programmers could create mechanics; supports example-driven intent and
  program synthesis over an existing DSL.
- **PCG survey with LLM insights (2024):** maps search-based, ML, noise, and LLM methods and
  hybrids; **Narrative-to-Scene Generation (2025):** LLM pipeline turns narrative into 2D tile
  scenes using spatial predicates + asset retrieval; future authoring assistant potential.
- **RuleSmith (2026):** multi-agent LLM self-play + surrogate optimization (Gaussian-process
  Bayesian optimization with expected-improvement sampling) over a parameterized rule space finds
  balanced configurations; Voyabon's deterministic simulation/balance/sensitivity already gives
  cleaner, cheaper feedback for the inner loop.
- **Procedural personas (2018) / autonomous balancing agents (2023):** MCTS personas and
  autonomous agents can playtest/assess balance where human playtesting is unavailable. Existing
  deterministic AI policies in `voyabon-duel` are a seed for persona-based automated playtests.

### 2.3 Proposed bidirectional communication model

The engine does **not** embed an LLM (existing non-goal, keep it model-agnostic). Bidirectional
communication is mediated by explicit artifacts, tools, resources, and response protocols shared
between human, external agent, and engine.

**Creator → AI / engine:**

1. **Intent Brief:** a short structured + prose statement of the desired result: goal, player
   experience/what should feel true, non-goals, constraints (scope, performance, determinism,
   content boundary), references/examples, and **acceptance checks** (what must be true; mapped
   to `check`, simulation/balance criteria, replay/state checks, visual acceptance).
2. **Shared project artifacts:** existing canonical JSON cards/decks/templates/assets and new
   scene/prefab/2D docs are the source of truth; ETags/diffs let either side edit safely.
3. **Examples/references:** a known-good card/deck/template/scene, visual references, existing
   replays/balance baselines; examples teach taste/constraints better than prose lists.
4. **Feedback/corrections:** direct manipulation in the editor, approval/rejection with comments
   in the AI Ops queue, structured diagnostics, and edit history produce training-free steering.

**AI → creator:**

1. **Back-Brief before/with work:** restate goal + acceptance checks + assumptions + planned
   changes + open questions in a compact block. If ambiguity changes the outcome, ask a small
   number of high-impact questions with options and a recommended default; otherwise proceed
   with a reversible default and state the assumption. Surface uncertainty and limits (e.g.
   "balance sample is small", "this cannot be verified without a device").
2. **Previews and evidence, not claims:** diffs, preview renders/screenshots, deterministic
   simulation/checksum results, replay/golden tests, balance deltas, and exact commands run.
   Migrate "trust me" answers to verifiable artifacts.
3. **Granular control:** every write is previewable/approvable (existing queue/preconditions),
   reversible in the document/command layer where practical, and auditable; AIOps/editor show
   what changed and why.
4. **Completion brief:** changed files/entities, evidence/tests, unresolved issues/risks, next
   options.

**AI ↔ engine (the teaching/verification loop):**

1. **Discover** via compact metadata/resources (`describe()`, resource index, skills metadata,
   schema/search) rather than preloading all docs.
2. **Query** compact summaries/lists, then fetch targeted objects; stable IDs/URIs link to
   detail; paginate/truncate with explicit next actions.
3. **Propose/mutate** only through typed API methods (scopes/approvals/ETags/atomic writes);
   prefer semantic operations and patches with optional dry-run preview over whole-document
   dumps.
4. **Verify** through deterministic `check`/`simulate`/`validate`/replay/diagnose and scene
   `simulate`/snapshot tools; structured errors say what/where/why/what next; deterministic
   state hashes/replays make disagreements reproducible.
5. **Learn/iterate** through evals, skills, and concise notes/memory rather than fine-tuning;
   the engine supplies stable contracts and fast feedback.

**Proposed protocol artifacts (recommend prototype through docs/skills/MCP prompts/evals, then
decide whether persistence is warranted by an EV):**

- **Intent Brief contract:** fields like `goal`, `non_goals`, `constraints`, `references`,
  `acceptance_checks`, `open_questions`; can be session-local text at first. A persistent
  project document (e.g., under a new path) would require an explicit scope/format decision and
  package/sealed/schema coverage; not in M8b.0.
- **Back-Brief block:** short "Goal / Assumptions / Plan / Acceptance checks / Questions"
  header for agent responses; can be codified in skills/prompts and evaluated in transcripts.
- **Clarification policy:** ask only when the answer changes the design/implementation; include
  options + default; group questions; record answers as acceptance checks. Add eval tasks for
  ambiguous prompts so agents are measured on asking vs assuming.
- **Change proposal:** diff + rationale + evidence (tests/simulations/screenshots) + risks +
  rollback; aligns with existing approvals/review workflow.

---

## 3. Research findings: token consumption and context engineering

### 3.1 External findings (with sources)

- **Context is a finite attention budget:** Anthropic "Effective context engineering for AI
  agents" (2025-09-29) argues for "the smallest set of high-signal tokens", warns about context
  rot as tokens grow, recommends just-in-time retrieval with lightweight identifiers, compaction/
  structured note-taking, sub-agents returning condensed summaries, and stable prompt structure.
  "Lost in the Middle" (Liu et al., 2023) shows long-context performance degrades and depends on
  information position; Chroma context-rot research (2025) similarly reports accuracy decline
  with input length, even inside advertised windows.
- **Tool output/definition overhead is dominant:** Anthropic "Code execution with MCP"
  (2025-11-04) reports reducing token usage from **150,000 to 2,000 tokens (98.7%)** by letting
  agents load tool definitions on demand and filter/transform data in code; Cloudflare reported
  similar "Code Mode" findings. "Writing effective tools for agents" (2025-09-11) emphasizes
  workflow tools, namespacing, meaningful context, token-efficient responses, actionable errors,
  and evaluation-driven iteration. The 2026 ITR paper (arXiv 2602.17046) reports up to **95%
  per-step context-token reduction** and +32% relative tool routing by retrieving only the
  minimal system instructions/tool subset per step; Tool Attention (2604.21816) and
  Tool-Schema Compression (2605.26165: 44-50% schema savings; +20.5 pp average exact-match at
  8K context when compressed schemas make RAG fit) address the "MCP/tools tax".
- **Skill/document size matters:** SkillReducer (2603.29919) studied 55,315 public skills and
  found 26.4% lack routing descriptions, >60% of body content is non-actionable, and reference
  files can inject tens of thousands of tokens; its two-stage approach reports **48% mean
  description compression and 39% mean body-token reduction**. Tool-output compression work
  (DTOC 2609.26121; "Tools Need Not Speak in Text" 2611.06500; RECOMP 2310.04408; LLMLingua
  2310.05736) targets the observation side; "Notation Matters" (2605.29676) warns that
  token-optimized alternative formats (TOON/TRON) can increase tokens in some non-live tool
  categories, so format changes must be benchmarked end-to-end, not assumed good.
- **Retrieval/agent memory:** RAG (Lewis et al., 2020), Self-RAG (2023), GraphRAG (2024),
  MemGPT (2023) hierarchical memory, ReAct (2022), Reflexion (2023), Toolformer (2023), DSPy
  (2023): retrieval/just-in-time context, critique/reflection on feedback, and declarative
  pipeline optimization all reduce blind context dumping and improve task focus. "Search-Based
  Context Engineering" (2612.02484) treats system prompt/tool-call budget/history parameters as
  a multi-objective accuracy/token search; FlowPlan (2611.13241) reduces coding-agent token cost
  via abstraction-guided planning/verification.
- **Agent skills/open standard:** Anthropic Agent Skills (2025-10-16) and `agentskills.io`
  specify progressive disclosure via small metadata then body then references; this matches
  Voyabon's existing `SKILL.md` structure and should be optimized/measured.

### 3.2 Practical token-efficiency design for Voyabon

Priority order (measure first; avoid losing correctness/safety for token savings):

1. **Instrument and budget tokens in evals.** Extend `voyabon-eval` reporting and tests to
   record per-call/per-turn token usage (model-reported or conservative text estimator),
   tool-call counts, repeated calls, response byte/token sizes, and skill/context bytes; add
   budgets per skill/description and per tool response, with held-out tasks. This turns token
   optimization into a regression gate rather than folklore. (No live model calls in the gate.)
2. **Lazy tool/schema discovery everywhere:** keep code mode `search`/`execute` and extend
   compact search results/detail levels (name only / summary / full schema) as in
   Anthropic's guidance and ITR; avoid emitting `schema --kind all` or full `describe()` unless
   requested—make summaries/slices the default for agent-facing calls, while `--kind all` stays
   available for tooling. Legacy stdio MCP compatibility stays (19 tools), but descriptions
   should stay concise and stable.
3. **Projection, pagination, and summaries:** list endpoints return minimal identity/summary
   fields (id, kind, ETag, counts, diagnostic summary) not full objects; support `fields`/
   `detail=summary|full`, explicit bounded `limit`/cursor/offset with `next` guidance, sorting
   by id, and total counts without dumping all items. Prefer `inspect`/`summary` before `get`.
4. **Delta/patch-first mutation APIs for large documents:** for scenes/prefabs/2D docs, add
   typed semantic patch operations and/or JSON Patch with `expectedEtag`, optional dry-run/preview
   returning minimal diff + validation errors; whole-document replacement remains available.
   Return the changed ETag + applied op summary instead of echoing the whole document. Keep one
   mutation path (typed API) and existing ETag/atomic/approval rules.
5. **Compact machine output by default, readable files on disk:** project JSON stays pretty/
   canonical for Git/diffs; tool/CLI JSON responses can be compact (no pretty indentation) or
   support `--json` compact/pretty; return bounded numbers of diagnostics/examples (e.g., top-N
   errors plus total and remediation) and let agents request full detail by URI/file/offset.
   Benchmark any custom notation before adopting it (Notation Matters caution); likely plain
   JSON with fewer fields is safer than exotic formats.
6. **Actionable compact errors:** stable code, message/field/path, minimal context, and
   remediation hint; avoid dumping framework traces or duplicating the input document in errors;
   keep error ordering deterministic and consistent.
7. **Skills and repo docs:** tighten routing descriptions and body actionability (SkillReducer
   evidence), keep references lazy, deduplicate overlapping instructions (link instead of copy),
   never preload full `AIWorkflow.md`/roadmaps; use the compact `AIHelper.md` + targeted searches;
   add token/size budgets to the skill validation/gates where deterministic.
8. **Caching and context layout:** keep stable content (schemas, skills metadata, manifest
   headers) at stable positions so host prompt caches can hit; use MCP `_meta`/`ttlMs`/
   `cacheScope` capabilities where applicable; resource URIs + local retrieval beat pasted
   documents; recommend host agents compact long sessions/use notes/subagents (engine cannot
   control host context, but docs/skills can teach the pattern).
9. **Code mode as first-class token saver:** encourage multi-step scripted inspection/filtering
   (search → execute) so raw data stays in the sandbox and only compact results return; ensure
   output caps and concise `structuredContent`; generated SDK should stay small/searchable;
   progressively expose API subsets rather than all methods in prompts.
10. **Measure use, not guesses:** track which tools/skills/resources are actually used in eval
    transcripts and real sessions; keep usage counters local/opt-in per existing privacy
    decisions (G-20 not scheduled); do not add telemetry silently.

Expected impact: largest gains from tool-definition/schema laziness, summary/projection and
patch APIs, and avoiding giant document echoes; skill/description tightening yields meaningful
but smaller gains. All changes preserve permissions, approvals, audit, error clarity, and
determinism; never truncate security/approval-critical data.

### 3.3 Proposed Phase 8b API/surface implications (for M8b.2 approval)

- Scene/prefab/2D-asset API shape should be **summary-first and patch-friendly**: e.g., list IDs/
  ETags/counts; inspect a scene as a compact tree/summary with entity IDs/component names and
  counts; get a single entity/document on demand; patch with expected ETag/dry-run; validate
  returning bounded diagnostics; step/simulate accepting a compact input script and returning
  checksum + bounded state diff/events; render/snapshot on demand returning an image/URI or
  headless DrawList hash, not raw pixel buffers in JSON.
- Resource URIs should use stable IDs/ETags and on-demand retrieval (`voyabon://project/scene/
  <id>`, entity slices, snapshots/reports) with pagination/field selection where appropriate;
  schema export split by kind; code-mode SDK searchable by namespace.
- Add authoring skills (`scene-authoring`/`runtime-testing` etc. when features land) with short
  routing descriptions and reference files loaded on demand, plus eval tasks with token/turn
  budgets; add prompts for intent/back-brief/clarification review if adopted.
- Keep the typed API as the sole mutation path; no direct file writes, no second SDK, no
  embedded model/LLM in the engine.

---

## 4. Novel/differentiating AI-first methods (feasibility)

See [`2d-runtime.md`](2d-runtime.md) §6.2 for the full game-engine/system candidate table. AI-
focused candidates and their grounding:

| Candidate | Grounding | Feasibility / next step |
|---|---|---|
| **Intent Brief + Back-Briefing + clarification policy as engine protocol** | Horvitz 1999; Amershi 2019; intent taxonomy 2026; Back-Briefing 2026; ambiguity/clarification papers 2024-2026 | Low code cost: docs/skills/MCP prompts + eval tasks measuring clarification quality and token/turn budgets; optional persisted brief later with explicit EV |
| **Verifier-in-the-loop mechanic/scene synthesis (CEGIS-style)** | Mechanic Maker 2024; Automatic Game Design via Mechanic Generation 2019; Game Generation via LLMs 2024; CEGIS literature; existing DSL/schema/simulation/check | Prototype as agent skill/prompt workflow using existing check/balance/replay/structured errors; no new mutation path; measure with evals |
| **Token-efficient semantic authoring API (summary/patch/step/diff)** | Anthropic code execution/tool guidance; ITR/Tool Attention/TSCG/SkillReducer; existing API/ETags/code mode | Design into M8b.2 typed API and adapters; measure via eval token metrics and tool response budgets |
| **Trace-to-test synthesis / deterministic repro export** | Existing replay/checkpoint/diagnose; deterministic simulation testing; Twin 2026 validates models by interaction | Export a failing/observed scenario as a deterministic test fixture/replay; feasible in runtime/replay tooling after M8b.1; reduces agent iteration cost |
| **Persona/automated balance lab** | Procedural personas 2018; autonomous balance agents 2023; RuleSmith 2026; existing deterministic AI policies + balance/sensitivity | Prototype with existing AI policies/balance; deterministic surrogate search over integer parameters; future phase candidate |
| **Deterministic constraint-based scene/tilemap generation with verifier** | WFC paper 2017; PCG survey 2024; Narrative-to-Scene 2025 | Optional generator API/seeded workflow after tilemaps exist; generates proposed docs/diffs through typed API, never bypasses validation |

---

## 5. Proposed interaction/schema contracts (draft, not implemented)

### 5.1 Intent Brief (session-local prototype)

```
goal: <desired player experience / outcome>
non_goals: [ ... ]
constraints: [scope, determinism, content boundary, perf, format ...]
references: [project card/deck/template/scene ids, images, replays, baselines]
acceptance_checks:
  - kind: check | simulation | balance | replay | schema | visual
    target: <command/tool/scene/metric>
    expectation: <what must be true>
open_questions: [ {question, options, default} ]
```

### 5.2 Back-Brief / completion response pattern

```
Goal: ...
Assumptions: ...
Changes: ... (ids/paths, ETags, minimal diff)
Evidence: ... (commands/tests/simulations/checksums/screenshots)
Open questions / limits: ...
```

### 5.3 Clarification policy (for skills/prompts/evals)

- Ask only when the answer changes behavior/data/acceptance; otherwise choose a documented
  reversible default and state it.
- Prefer 1-3 targeted questions with options + recommended default; bundle related questions.
- Record resolved answers as acceptance checks/brief updates.
- Measure in evals: ambiguous task should trigger clarification/assumption disclosure; clear
  task should not waste turns asking.

### 5.4 Token/metrics evaluation plan

- Add deterministic token estimate and/or host-reported token totals to eval transcripts/results;
  report `tokens_per_task`, `tool_calls`, `context_bytes_loaded`, `response_bytes` and per-tool
  response size distributions; enforce per-task budgets.
- Add regression fixtures for: full schema request vs targeted kind/search; list vs get;
  whole-doc update vs patch; verbose diagnostic vs bounded; skill description/body sizes;
  code-mode multi-step script vs many single calls.
- Keep held-out split; report both quality and token metrics; never optimize tokens by hiding
  safety/approval/error information.

---

## 6. Open questions for user approval

1. Adopt the **Intent Brief + Back-Briefing + clarification policy** as documented skills/
   prompts/evals first? Should an intent brief ever become a persisted project/session artifact
   (requires a new document-path/format/EV decision)?
2. Approve token-efficiency priorities: summary/projection/patch APIs, compact agent-facing
   JSON, lazy tool/schema exposure, skill/doc budgets, token metrics in evals. Any strict global
   tool-response token budget to enforce?
3. Which novel AI-first methods get prototypes/evals now (verifier-in-the-loop DSL/skill,
   trace-to-test) vs future phases (persona balance lab, constraint scene generation)?
4. Confirm the engine remains model-agnostic/no-embedded-LLM (existing non-goal) and that
   bidirectional communication is via artifacts/tools/resources/prompts/external agents.

---

## 7. Sources

- Human-AI interaction/intent: Horvitz, *Principles of Mixed-Initiative User Interfaces*
  (CHI 1999, <https://erichorvitz.com/chi99horvitz.pdf>); Amershi et al., *Guidelines for
  Human-AI Interaction* (CHI 2019, <https://doi.org/10.1145/3290605.3300233>); *How Systems Treat
  Intent: A Faceted Taxonomy of Intent for Human-AI Co-Creation* (arXiv:2611.30793); *Less Effort,
  More Gains: Back-Briefing for Efficient Human-AI Collaboration* (arXiv:2612.18539); *Beyond
  Prompts: Learning from Human Communication for Enhanced AI Intent Alignment*
  (arXiv:2405.05678); *Knowing but Not Showing: LLMs Recognize Ambiguity but Rarely Ask Clarifying
  Questions* (arXiv:2605.25284); *Curiosity by Design: An LLM-based Coding Assistant Asking
  Clarification Questions* (arXiv:2507.21285); ClarifyCodeBench (arXiv:2607.00711); CONTRA
  (arXiv:2610.01769); *Asking Multimodal Clarifying Questions in Mixed-Initiative...
  * (arXiv:2402.07742); *Goals as a Representational Layer for Human-AI Collaboration*
  (arXiv:2611.08757); *CoAuthor* (arXiv:2201.06796).
- Game AI/PCG/mechanics: *AI for Games in the Foundation Model Era* (arXiv:2609.16679); *Game
  Generation via Large Language Models* (arXiv:2404.08706); *Automatic Game Design via Mechanic
  Generation* (arXiv:1908.01420); *Mechanic Maker* (arXiv:2410.01096); *Procedural Content
  Generation in Games: A Survey...* (arXiv:2410.15644); *Narrative-to-Scene Generation*
  (arXiv:2509.04481); *RuleSmith* (arXiv:2602.06232); *Automated Playtesting with Procedural
  Personas* (arXiv:1802.06881); *Assessing Video Game Balance using Autonomous Agents*
  (arXiv:2304.08699); *Twin: Playing an Unknown Game with a Test-Time Digital Twin*
  (arXiv:2608.14490); *WaveFunctionCollapse is constraint solving in the wild*
  (<https://doi.org/10.1145/3102071.3110566>); *Game Description Language / GVGAI*
  (arXiv:1802.10363).
- Context/token/agent research: Anthropic, *Effective context engineering for AI agents*
  (<https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents>),
  *Code execution with MCP*
  (<https://www.anthropic.com/engineering/code-execution-with-mcp>), *Writing effective tools for
  agents* (<https://www.anthropic.com/engineering/writing-tools-for-agents>), *Equipping agents
  for the real world with Agent Skills* (<https://www.anthropic.com/research/equipping-agents-for-the-real-world-with-agent-skills>);
  *Lost in the Middle* (arXiv:2307.03172); Chroma *Context Rot*
  (<https://research.trychroma.com/context-rot>); *Instruction-Tool Retrieval* (arXiv:2602.17046);
  *Tool Attention* (arXiv:2604.21816); *Tool-Schema Compression* (arXiv:2605.26165);
  *SkillReducer* (arXiv:2603.29919); *DTOC* (arXiv:2609.26121); *Tools Need Not Speak in Text*
  (arXiv:2611.06500); *Notation Matters* (arXiv:2605.29676); *FlowPlan* (arXiv:2611.13241);
  *Search-Based Context Engineering* (arXiv:2612.02484); *GenericAgent* (arXiv:2604.17091);
  *From Tool Orchestration to Code Execution* (arXiv:2602.15945); *ProtoGuard* (arXiv:2612.48936);
  *LLMLingua* (arXiv:2310.05736); *RECOMP* (arXiv:2310.04408); *MemGPT* (arXiv:2310.08560);
  *ReAct* (arXiv:2210.03629); *Reflexion* (arXiv:2303.11366); *Toolformer* (arXiv:2302.04761);
  *Self-RAG* (arXiv:2310.11511); *DSPy* (arXiv:2310.03714); *RAG* (arXiv:2005.11401); *GraphRAG*
  (arXiv:2404.16130); Agent Skills specification (<https://agentskills.io/specification>);
  *12-Factor Agents* (<https://github.com/humanlayer/12-factor-agents>); AGENTS.md
  (<https://agents.md/>) and llms.txt (<https://llmstxt.org/>).
- Existing Voyabon teaching docs/source: `documents/ai-context.md`, `documents/mcp-conformance.md`,
  `documents/engine-design.md`, `documents/AIWorkflow.md`, `src/api`, `src/mcp`, `src/code`,
  `src/skills`, `src/eval`, `skills/`, `evals/`.
- External repositories and licenses: see [`2d-runtime.md`](2d-runtime.md) §3.
