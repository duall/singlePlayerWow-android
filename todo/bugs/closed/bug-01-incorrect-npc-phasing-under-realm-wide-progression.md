# Bug: Incorrect NPC phasing under realm-wide progression CLOSED

## Description

The realm is currently at T0 progression, but Stormwind Keep contains NPCs from both the Vanilla and WotLK timelines.

The following NPCs are simultaneously visible:

- Anduin Wrynn
- Highlord Bolvar Fordragon
- Lady Katrana Prestor
- King Varian Wrynn

Varian should not be visible during T0 progression.

## Diagnostic information

King Varian Wrynn has the following properties:

| Property | Value |
|---|---|
| Creature entry | 29611 |
| Database GUID | 10495 |
| Phase mask | 1 |
| ScriptName | npc_king_varian_wrynn |

Varian was subsequently confirmed visible with GM mode disabled. Earlier
observations of the war effort recruiters were made with GM mode enabled; those
recruiters disappeared when GM mode was turned off.

## Relevant implementation context

We have previously customised `mod-individual-progression` to operate on a realm-wide progression model rather than its original character-specific progression model.

The upstream module implements progression-dependent NPC visibility, game object visibility and area phasing, including specific phasing logic for Stormwind City within `IndividualProgression.cpp`.

## Investigation requirements

- Identify the root cause of Varian being visible during T0 progression.
- Review the original upstream implementation against our customised implementation.
- Determine whether progression-dependent phasing and visibility checks correctly reference realm-wide progression.
- Verify that progression-related SQL changes have been correctly applied.
- Review all existing NPC, game object and area phasing logic for similar regressions introduced by the realm-wide progression modifications.
- Check whether progression-dependent phases are correctly applied and removed when players log in, change areas or the realm advances to a new progression stage.

## Expected behaviour

All progression-dependent NPCs, game objects and world states should reflect the realm's current progression stage, preserving the original module's intended behaviour.

At T0, Stormwind Keep should reflect its Vanilla-era state. Varian should only become visible at the progression milestone intended by the original module.

## Implementation constraints

- Resolve the underlying cause rather than implementing a Varian-specific workaround.
- Preserve existing NPC scripts and quest functionality.
- Do not reintroduce character-specific progression.
- Preserve the upstream module's intended progression milestones and world-state transitions.
- Update the relevant project documentation to reflect any changes made.

## Acceptance criteria

- Varian is not visible at T0.
- Stormwind leadership correctly reflects the current realm progression.
- All characters experience the same progression-dependent world state, subject to intentional quest-specific phasing and GM behaviour.
- NPC and game object visibility transitions correctly when realm progression advances.
- Existing quest chains and scripted NPC interactions remain functional.
- Any additional phasing regressions identified during the investigation are documented and resolved.

## Investigation and implementation (2026-12-01)

**Status: Varian fix implemented and built; deployment and in-game acceptance
testing remain outstanding. This bug remains open.** The wider NPC, game
object and area-phasing investigation is not complete.

### Findings

- The running realm reported realm-wide progression enabled at stage 0.
  Stages represent the last completed milestone, so stage 0 is the Molten Core
  era, not a completed Molten Core.
- The module intends to show Varian starting at stage 13, after TBC tier 5.
  Its `npc_ipp_wotlk` visibility check uses the progression helper, which
  reads the realm stage in realm-wide mode.
- The live database assigned Varian entry 29611 to `npc_king_varian_wrynn`,
  while the module's original SQL assigned `npc_ipp_wotlk`. Since a creature's
  effective AI script cannot be both at once, the live Varian lacked the
  module's visibility check. Varian remained visible after GM mode was turned
  off, confirming the reported symptom. His existing script contains combat
  and quest behavior and should not simply be replaced.
- A comparison of 234 explicit NPC template-script assignments found Varian
  was the only mismatch in that set. Representative spawn-specific bindings
  were also checked; this was not an exhaustive audit of every NPC, area,
  game object, world state or quest phase.
- The two visible Master Sergeant Maclure war effort recruiters disappeared
  with GM mode off: their progression visibility binding was present. The
  database nevertheless has two unconditional spawns approximately 0.38 metres
  apart, plus an event-controlled spawn at the same location. The duplicate
  unconditional spawn remains unresolved and may be apparent when the war
  effort is unlocked.
- The database's module bootstrap marker said `imported backup`, so it does not
  establish that all current module SQL was applied. The reason Varian's
  script assignment differs from the module SQL has not been established.

### Changes

- [Progression awareness scripts](../../modules/mod-individual-progression/src/IndividualProgressionAwarenessScripts.cpp)
  provide a separate WotLK visibility condition using the existing progression
  helper. It preserves the module's GM and disabled-module behavior.
- [Core patch 0033](../../patches/azerothcore-android/0033-scripted-object-visibility-conditions.patch)
  enables condition-script callbacks only for scripted object visibility
  conditions. The check is independent of the creature's AI script.
- [World SQL update](../../modules/mod-individual-progression/data/sql/db-world/base/bygdok_ipp_varian_visibility.sql)
  installs the condition for new and existing realms, preserves existing
  visibility alternatives and spawn-specific conditions, and restores Varian's
  original script where an older installation replaced it with
  `npc_ipp_wotlk`. The [legacy base SQL](../../modules/mod-individual-progression/sql/world/base/ipp_aware_npcs.sql)
  no longer replaces Varian's AI.
- [Realm progression documentation](../../wiki/realm-progression.md) records
  the stage-13 visibility rule and restart requirement.

### Verification and remaining work

- The progression, visibility and module-staging test run passed 17 tests.
  A subsequent focused run passed six tests, including the stage 0, 12 and 13
  boundary, GM bypass, disabled module, individual mode, migration replay and
  preservation of existing condition groups.
- The migration was executed twice against temporary MariaDB tables on the
  connected phone; it preserved existing conditions and restored the original
  AI binding in the test. The live world database was not changed.
- The full Android server runtime and debug APK builds succeeded. The APK was
  checked to contain the migration. It was not installed on the phone.
- **Pending:** deploy the rebuilt app, restart the realm, and verify Varian is
  hidden at stage 0 with GM mode off; verify stage 12, stage 13, GM behavior,
  and his quest and combat interactions. Check the migration on both an
  existing/imported realm and a fresh realm.
- **Pending:** investigate and resolve the duplicate Maclure spawn and
  complete the requested broader review of progression-dependent NPC, game
  object, area and world-state transitions, including login, area changes and
  realm advancement. Do not mark the acceptance criteria complete until these
  checks have been performed.

### User Acceptance Testing
- Varian Wrynn is no longer visible at tier 0. Bug closed.