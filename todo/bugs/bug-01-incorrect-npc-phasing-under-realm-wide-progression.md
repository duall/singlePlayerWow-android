# Bug: Incorrect NPC phasing under realm-wide progression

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

GM mode has been explicitly disabled and the character has relogged. The issue persists.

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