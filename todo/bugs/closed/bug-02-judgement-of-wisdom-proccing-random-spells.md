# Bug 02 – Judgement of Wisdom Proccing Random Spells CLOSED

## Description

Casting Judgement of Wisdom incorrectly triggers unrelated spells on the player.

Two instances of this behaviour have been observed:

- Judgement of Wisdom summoning an ice totem.
- Judgement of Wisdom triggering Tea with Sugar, restoring significant amounts of health and mana.

The second instance is consistently reproducible.

## Steps to reproduce

1. Log in as a Paladin.
2. Engage an enemy.
3. Cast Judgement of Wisdom.
4. Observe the combat log for unintended spell casts.

## Expected behaviour

Judgement of Wisdom should execute its intended spell effects and associated legitimate procs only.

## Actual behaviour

Judgement of Wisdom triggers unrelated spells, including Tea with Sugar (spell ID 19199).

During a Deadmines run, Tea with Sugar accounted for 8,024 effective healing, representing 69% of the player's total healing.

## Investigation requirements

- Trace the complete Judgement of Wisdom spell execution chain.
- Compare the implementation against upstream AzerothCore.
- Investigate triggered spell resolution, spell effect values, aura procs, spell bindings and custom Paladin modifications.
- Investigate whether the previously observed ice totem incident shares the same root cause.
- Establish whether other Judgements, spells or classes are affected.
- Add temporary diagnostic logging if required.

## Acceptance criteria

- The underlying root cause is identified and documented.
- Judgement of Wisdom no longer triggers unintended spells.
- Intended Judgement functionality remains intact.
- Glyph of the Divine Protector and Glyph of the Battle Healer continue functioning as designed.
- No unrelated spell behaviour is adversely affected.
- The fix addresses the underlying issue rather than suppressing individual unintended spells.
- Relevant findings and implementation changes are documented in the Wiki.

## Constraints

Do not assume that the custom glyphs or PlayerBots are responsible without supporting evidence.

Do not blacklist individual spells as a workaround.

Prioritise identifying whether this is an isolated Paladin issue or a systemic spell execution defect.

## Investigation and implementation (2026-12-01)

**Status: fixed in source and regression-tested; rebuilt runtime deployment and
in-game acceptance checks remain outstanding.**

The pinned core (`32fd3472aa74961c91cb9bc942ee3e0a44b36779`) and upstream
AzerothCore both read a seal's effect-2 dummy aura with `GetAmount()` to select
the Judgement damage spell. That amount has already passed through caster
spell modifiers. Individual Progression's aura 89505 applies a percentage
all-effects modifier, inadvertently scaling an embedded **spell ID**.

The actual shared client DBC contains these identities:

- Seal of Command 20375: effect 2 base points 20424 plus one = 20425
  (Judgement of Command). At -6%, truncation produces **19199**, Tea with Sugar.
- Seal of Righteousness 21084: effect 2 base points 20186 plus one = 20187.
  At -6%, truncation produces **18975**, Summon Ice Totem.

Thus both reported effects have a deterministic explanation, not random spell
selection or evidence of memory corruption. The earlier session's seal and
live aura values were not captured, so the ice-totem reproduction establishes
the mechanism, not the exact historical character state.

The chain is Judgement of Wisdom 53408 -> Wisdom debuff 20186 plus
seal-specific Judgement damage. Wisdom's legitimate on-hit mana proc is 20268;
it is not Tea with Sugar. There is also a second embedded identity:
Judgement of Command 20425 uses its effect-0 value to cast 20467. Its handler
used `GetEffectValue()`, exposing that ID to caster modifiers as well.

[Patch 0032](../../patches/azerothcore-android/0032-judgement-unmodified-spell-identities.patch)
resolves both identities from the effect's `CalcValue()` **without a caster**.
This retains DBC base-point/die-side decoding while excluding caster scaling.
Damage, healing, legitimate Wisdom mana returns, glyph conditions and
progression tuning are unchanged. No spell blacklist, client patch or SQL
migration is required; the normal runtime build applies the patch.

All three Judgements share the affected selector; the problem is not exclusive
to Wisdom. Other seals with embedded Judgement IDs are protected too.
Other class/item/quest scripts also dispatch effect values as spell IDs, so
this is an unsafe interaction between identity-valued effects and generic
modifiers, not proof of a global spell-table defect. No other class's failure
has been reproduced; their behavior has not been changed or claimed verified.
Neither custom glyph nor PlayerBots is required for the reproduced failure.

### Verification

- C++ regression harness reproduces Tea with Sugar and Summon Ice Totem using
  the old selector, then verifies unmodified identities for Command,
  Righteousness, Vengeance and Corruption across -100% through +100% modifiers.
- Covers Command's second-stage identity, absent/irrelevant seal effects,
  default Judgement damage, absent targets and missing spell records.
- Patch application, reverse-check and reversal pass against the actual cached
  pinned core using the runtime builder's `--ignore-space-change` flag.
- The complete patched Paladin translation unit compiles with the cached
  Android compiler and build configuration; this is not a full runtime rebuild.
- Judgement identity, glyph combat and glyph behavior suites: 16 tests passed.
  Two additional test classes were skipped: client MPQ tests require `mpyq`,
  and MariaDB integration requires an explicitly configured test database.
- Pending: rebuild/install the runtime and verify all three Judgements, expected
  Wisdom mana returns, Battle Healer with Light, and Divine Protector with
  Righteousness on the running realm. Do not mark the work item complete yet.

### User Acceptance Testing

- It seems to be fixed. I can now cast Judgement without seeing odd spell effects in the combat log. Marking as closed.