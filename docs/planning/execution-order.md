# NextMUD development plan

Import operator-supplied MajorMUD 1.11p Worldgroup NT data into a versioned,
indexed binary world pack. Keep the originals unchanged. The independent C++20
engine loads the world from the pack alone, without Worldgroup, Btrieve or the
original DLLs. Target 1,024 simultaneous players in one shared world.

**Next: Phase 2, timed exit resets.** The [Phase 0 specification](compatibility.md) covers
the offline inputs, pack format, synthetic checks and unverified gameplay rules.
See the [feasibility study](feasibility.md) for architecture and capacity targets.
[Import and standalone verification](../setup.md#import-and-verify-a-world-pack)
work on the stock NT data. The [local console](../setup.md#explore-a-world-pack)
supports basic exploration. Multiplayer and the load test are still planned.

| Phase | Deliverable | Estimated effort |
| --- | --- | ---: |
| [0](#phase-0-research-and-specification) | Compatibility specification | 1–3 weeks |
| [1](#phase-1-world-pack-import-and-verification) | World pack importer and verifier | 3–6 weeks |
| [2](#phase-2-world-exploration) | Local exploration | 2–4 weeks |
| [3](#phase-3-multiplayer-foundation) | Shared persistent world | 3–6 weeks |
| [4](#phase-4-core-gameplay) | Character progression and economy | 4–8 weeks |
| [5](#phase-5-combat-and-magic) | Playable encounters | 6–12 weeks |
| [6](#phase-6-advanced-world-behavior) | Scripted interactions and social systems | 6–12 weeks |
| [7](#phase-7-compatibility-and-security) | Tested release candidate | 4–10 weeks |
| [8](#phase-8-enhancements) | Optional extensions and native client | Scope separately |

These are planning ranges for one experienced developer working full-time, not
commitments. The original estimate was 2–3 months to local exploration, 3–5 to
basic multiplayer, 5–9 to a playable alpha, 8–15 to substantial compatibility
and 12–24 or more to mature validation. Re-estimate later phases after the first
combat comparisons. Permission delays and Phase 8 are outside those ranges.

## How to verify progress

Complete each phase's acceptance checks and review the result before relying on
it in the next phase. Record the version, evidence, failures and remaining gaps.
Keep classic behavior as the baseline; record intentional differences separately.
[Release each verified milestone](../releasing.md) automatically, starting with
`v0.1.0` for the compatibility baseline and brand pack. Use SemVer and mark all
`0.x` milestones as GitHub pre-releases until the project is complete at `1.0.0`.
A milestone can deliver part of a phase without claiming the whole phase is complete.

Use synthetic data in public tests. Keep authorized installation media, private
transcripts, accounts and generated game content out of the repository.

Add one failing behavior test at a time, make it pass, then refactor. Use CMake's
`Ninja` generator for local and CI builds and run tests with CTest. Later phases
extend the suite through the same public inputs players and operators use.

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

## Phase 0: Research and specification

- Pin the first source format to MajorMUD 1.11p-WG3NT. Distinguish it from
  DOS releases, earlier field maps, edited realms and optional MajorMUD Plus.
- Specify archive paths, populated files versus templates, Btrieve page formats,
  record layouts, keys, encodings, variable fields and update ordering.
- Specify the [world pack](compatibility.md#world-pack-v1) layout, byte order,
  indexes, checksums and version rules. Define how to identify equivalent content
  independently of the source archive and pack format version.
- Catalog commands, prompts, timers, text directives and combat rules. Mark each
  as observed, documented, inferred or unknown. Record source and version.
- Define [synthetic fixtures](compatibility.md#acceptance-cases) and authorized
  comparisons. Target Linux x86-64 first. Keep the SSH deployment decision
  separate from offline import and verification.

**Acceptance:** A reviewer can trace each supported input to evidence and a
planned test. The specification lists unknowns, unsupported inputs and permission
boundaries. Unresolved rights do not become assumptions of permission.

**Offline result (1.11p-WG3NT):** The read-only scan matched all 38,754
updates to distinct definitions, checked [fixed fields](compatibility.md#fixed-fields)
and [resources](compatibility.md#resources), and identified four unresolved text
links and 230 rooms without a bundled map. The [acceptance cases](compatibility.md#acceptance-cases)
cover these inputs and a synthetic pack checksum vector. Runtime comparisons
and content-hosting rights remain open.

## Phase 1: World pack import and verification

1. **Complete.** The [native test](../../tests/installshield.cpp) indexes a
   synthetic `.Z` with a populated database and a same-named empty template
   in both entry orders. The [indexer](../../src/installshield.cpp) also found
   all 90 distinct paths in the 1.11p-WG3NT `.Z` during a local read-only check.
2. **Complete for the stock archive profile.** `--import` with `--check-archives`
   accepts the outer ZIP or its extracted directory. The native check decoded
   19 InstallShield DCL streams and 88 files from five nested ZIPs on the local
   1.11p-WG3NT input. It returned 102 files (149,329,429 bytes) in memory after
   replacing the nested archives with their members. Synthetic ZIP and directory
   inputs returned identical bytes. No installer ran and the source ZIP checksum
   was unchanged.
3. **Complete for the stock database layouts.** `--check-records` reads Btrieve
   5.x and 6.x pages, selects active copies, follows text fragments and checks
   bounded NT character fields. The native reader matched all eleven [baseline counts](feasibility.md#installation-media),
   including 26,720 rooms and 3,467 text records. A separate read-only comparison
   matched all 38,754 update images or prefixes and confirmed 110 short texts.
   `--check-records` stops before update processing.
4. **Complete for matching stock updates.** `--check-world` decoded all ten
   definition types and applied 38,754 updates in sequence in memory. It kept
   the full text for 110 [short updates](compatibility.md#updates-and-text) and
   read 264 help bodies, 10 UI bodies, one ANSI map and 88 descriptions. A
   changed image or conflicting prefix fails rather than guessing a merge rule.
5. **Complete for the documented references.** The world check resolved 62,352
   exits and all measured room references to shops, monsters, items, texts and
   spells. It reported four unresolved text links and 230 rooms with unavailable
   maps separately. Synthetic tests reject duplicate keys, missing parts and
   broken cross-map exits, even when a same-number room exists locally.
6. **Complete for pack v1.** `--output` writes a temporary pack and publishes
   it atomically after [the same reader](../../src/pack.cpp) used by `--verify`
   checks all 14 sections. The local pack was 40,815,732 bytes. Indexed lookups
   matched all 38,754 definitions and 363 resources by key and bytes. Standalone
   verification reproduced the exit count and warnings. A killed writer and a
   file-size limit both left the previous pack intact. Synthetic tests cover
   reordered ZIP and directory inputs, corrupt indexes and failed publication.

With an existing private `content/` directory:

```sh
./nextmud --import ./local/WCCNT8PJ.ZIP --output ./content/world.pack
./nextmud --pack ./content/world.pack --verify
```

**Acceptance:** Import an authorized copy and report the [baseline counts](feasibility.md#installation-media),
including 26,720 rooms and 38,754 numbered updates. Resolve 62,352 exit targets
and report 110 preserved short text updates. Check 264 help bodies, 10 UI bodies,
one ANSI map and 88 descriptions. Report unresolved text links and missing maps
separately from broken exits. Verify the pack without the source files present.
Compare indexed lookups, representative fields and update effects against
expected values. Equivalent ZIP and directory inputs must produce
byte-identical packs. Neither command changes the originals or writes live state.

An interrupted or failed import leaves any previous pack intact. Verification
never rewrites the pack. Test corrupt source fixtures, truncated packs, bad
indexes, checksum mismatches and unsupported versions. Each must produce a
useful diagnostic and a nonzero exit status.

## Phase 2: World exploration

- **Complete.** `--pack <file> --console` starts from a verified v1 pack with
  no source files or second update pass. Each [session](../../src/explore.hpp)
  owns its position and arrival verbosity. Rendering is separate from command processing.
- **Complete for basic exploration.** The console shows rooms, supported exits,
  help, maps and prompts in UTF-8. Enter refreshes the short view. A directional
  look inspects a supported neighbor without moving. Local checks exercised a
  return trip, the bundled map, all 264 help resources, 131 topic headings and
  all 20 menu entries. Of 426 distinct keywords, 397 identify one page, 15
  resolve by exact heading and 14 remain ambiguous.
  [Synthetic tests](../../tests/explore.cpp) cover room views, help lookup,
  denied movement and a round trip across maps.
- **Complete for supported commands.** [Fixed shortcuts](../setup.md#explore-a-world-pack)
  distinguish `s` from `st` and `q` from `qu`. Movement, inspection and door
  commands accept the same direction spellings.
- **Complete for simple paired doors.** An optional [level-one character](../../src/character.cpp)
  derives Picklocks from the selected race and class. The console keeps door
  changes local to one session. Synthetic tests cover denial, unlocking, opening,
  closing from the opposite side and returning. Local checks exercised all 195
  stock race/class combinations: 75 with Picklocks and 120 without.
- **Complete for simple hidden passages.** Directional searches use Perception.
  The synthetic `passage_round_trip` transcript checks denied movement,
  discovery and a separate search to return. All 195 stock race/class
  combinations completed the round trip locally with `--practice-search`.
- **Complete for temporary inventory and simple key doors.** Character sessions
  can take, carry and drop portable items. Local checks exercised all 195 stock
  race/class combinations. No loose keys occur in the stock rooms. Synthetic
  tests cover matching keys, charge use, shared door state and failed transfers.
- **Complete for simple paired gates.** Characters can look through closed
  gates but must open them to pass. Local checks found 59 supported pairs.
  With `--practice-gate`, all 75 skilled stock combinations completed a
  round trip and all 120 unskilled combinations failed to pick the gate.
- **Complete for manual relocking.** Characters can relock eligible doors
  and gates from either permitted side. All 75 skilled stock combinations
  relocked a door, picked it again and returned. Synthetic tests cover key
  doors, asymmetric modifiers and hidden exits.
- **Complete for temporary HP and directional bashing.** Characters can bash
  simple ordinary doors and gates. Damage reduces HP and zero ends the session.
  Local checks covered all 195 combinations and 39,000 controlled attempts.
  Regeneration, combat and respawns remain in Phase 5.
- **Complete for bundled house descriptions.** Full views repeat the house
  title and short views omit the body. Local checks matched 52 references
  to 47 embedded files and verified the fallback for 83 missing files.
  `--practice-house` starts at a resolved house with a return route.
- **Complete for simple class, race and level exits.** Characters can look
  through these exits even when movement is denied. Local checks covered
  42 supported directions across all 195 race/class combinations. The three
  [practice starts](../setup.md#explore-a-world-pack) produced 223 round
  trips and 362 denials.
- **Complete for room level caps and arena entry.** The console checks the
  destination after the exit. At the `--practice-arena` entrance all 195
  combinations returned at full HP and at the minimum HP. One point below
  the minimum, all could inspect the arena but none could enter. Only
  synthetic rooms denied entry on level: all stock caps admit level one.
- **Complete for fresh-session locks.** All 582 supported ordinary door
  pairs and 59 gate pairs start locked, including 31 door pairs and six
  gate pairs stored as open. Local checks replayed all 74 affected sides
  and confirmed the stock practice starts did not change.
- **Complete for exit feedback.** Room views and `exits` share the same
  heading and empty-list marker. Closed doors give different feedback for
  inspection and movement. Gates still permit inspection.
- **Complete for default reset counts.** Accept 0 and 1 on either side of
  ordinary doors and gates. This adds 27 door pairs and four gate pairs.
  Local checks replayed all 62 added directions and confirmed that both
  practice starts stayed the same for all 195 character combinations.
- **Pending.** Verify [reset timing](compatibility.md#local-exploration)
  and one-sided relocking before enabling timers. Check other gate, key
  and door types and other hidden exit forms. Combat-related permissions wait for Phase 5.
  Test changes to access rules on synthetic worlds before enabling them on stock packs.

**Acceptance:** A repeatable console transcript traverses linked rooms, discovers
an exit, demonstrates both denied and successful movement and returns to the
starting room. The same scenario runs without a socket or database service.

## Phase 3: Multiplayer foundation

- Add native nonblocking sockets, session management, bounded input and output,
  terminal negotiation and opt-in Telnet for trusted test environments.
- Implement accounts, character creation, visibility, communication, disconnects
  and reconnects. Do not send reusable credentials over plaintext Telnet.
- Introduce a single owner for world state, a monotonic scheduler and a separate
  snapshot and transaction journal. Bind saves to the pack's content identity
  and the save schema version.

**Acceptance:** Two clients see each other, exchange messages and observe the
same movements. A slow reader cannot stall the world. Disconnect, reconnect and
restart preserve committed characters and locations without duplicate sessions.
The server starts with the pack alone on a fresh deployment. It rejects saves
for different content unless explicitly migrated.

## Phase 4: Core gameplay

- Extend the Phase 2 character and inventory model with the remaining attributes,
  equipment, encumbrance effects, currency, shops, banking, experience and progression.
- Make transfers between players, shops, banks and the ground atomic. Preserve
  committed changes through restart and reject invalid actions without side effects.

**Acceptance:** Two players racing for one item produce exactly one owner. A
buy, equip, sell, deposit and withdraw scenario reconciles balances and inventory
before and after restart. Test weight limits and progression thresholds.

## Phase 5: Combat and magic

- Schedule monster spawning, AI, combat rounds, regeneration and respawns.
- Implement attacks, armor, mitigation, spell effects, duration, resistance,
  death, recovery, loot and experience awards.
- Use controlled time and randomness in tests. Compare outcomes with authorized
  observations; treat community calculators as hypotheses, not definitive rules.

**Acceptance:** Replay a seeded multiplayer encounter with melee, a timed spell,
death, loot and respawn. Verify ordering and single awards. Compare randomized
outcomes over repeated trials and document unresolved formula differences.

## Phase 6: Advanced world behavior

- Implement a restricted text-block interpreter for conditions, actions, NPC
  interactions and quest progress. Validate references and bound execution and
  recursion. Do not expose shell commands or arbitrary file access.
- Add traps, hidden locations, scripted exits, parties, gangs, gang houses and
  advanced commands. Report unsupported directives and affected content.

**Acceptance:** A quest changes an NPC response and unlocks a route only for
eligible players. Party and gang permissions survive reconnect. Cyclic, malformed
and unsupported scripts fail safely without blocking unrelated players.

## Phase 7: Compatibility and security

- Compare prompts, spacing, colors, line endings, combat messages and timing
  against authorized transcripts. Exercise MegaMUD navigation and automation.
- Resolve the [SSH deployment trade-off](feasibility.md#networking-and-ssh).
  Verify negotiated key exchange, host identity and player authentication. Test
  rejection of disallowed fallback, shell access and forwarding.
- Add operator controls and verify authorization, backups, restore, interrupted
  writes, crash recovery and rollback to a compatible snapshot and journal.
- Load-test the whole deployment, including the SSH gateway if used. Exercise
  active players, crowded rooms, slow readers, reconnect bursts, combat and saves.

**Acceptance:** Report results against the [performance targets](feasibility.md#capacity-and-performance)
on named hardware with a reproducible workload. Record client compatibility,
security checks, recovery results and known deviations. Resolve content-hosting
rights and any dependency exceptions before public deployment.

## Phase 8: Enhancements

- Keep verified classic behavior available. Make changes to balance, capacity or
  legacy mechanics explicit and optional rather than silently changing saves.
- Scope improved administration, additional data versions, edited realms and
  custom worlds independently. Define save migration and rollback for each.
- Build the native client on the secure transport. Add a structured interface
  only if terminal output cannot support the required features.

**Acceptance:** Each enabled enhancement has a test for its new behavior and a
regression test with it disabled. Classic clients still work. Demonstrate a
reversible migration before changing persistent formats.
