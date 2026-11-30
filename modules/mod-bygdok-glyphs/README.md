# Bygdok Glyphs

This module contains Bygdok Eternal's custom glyphs. See the
[implementation guide](../../wiki/custom-glyphs.md) for identifiers,
migrations, client-patch generation and the workflow for future glyphs.

Class trainers offer **Browse class major glyphs** and **Browse class minor
glyphs** to characters of their class.
The inventory contains standard 3.3.5a major and minor class glyphs, with
unlimited stock, plus the two custom major Paladin glyphs. The base prices
are 25 silver for major glyphs and 10 silver for minor glyphs; the normal
trainer-faction reputation discount applies. The glyph items retain their
individual level and class requirements. Trainers still provide their existing
training, quests and any other goods.

The inventory is built in memory at realm startup from loaded item templates; it does not
change global item prices or write vendor stock to the database. If another
module uses a reserved virtual vendor entry (9000101 through 9000111 for
major glyphs, or 9000201 through 9000211 for minor glyphs, for valid
classes), the glyph shop reports a conflict rather than replacing it.
The compatibility-only Battle Healer alias 900003 is not sold.
After a manual `.reload npc_vendor`, restart the realm to rebuild the
in-memory glyph inventories.

Both custom glyphs are major Paladin glyphs usable at level 10. For testing,
`.additem 900001` grants Glyph of the Battle Healer and `.additem 900005`
grants Glyph of the Divine Protector.

Battle Healer is now a **Seal of Light-only** glyph. With Light active, all
damage dealt is reduced by 50% and all healing done is increased by 50%.
Direct melee damage additionally heals the lowest-health-percentage living
*other* party or raid member within 40 yards for 50% of actual damage dealt,
rounded down. This heal also receives the 50% healing bonus, before heal
absorbs and overheal. For example, a 1,000-damage hit becomes 500 damage and
generates a 250-base heal amplified to 375. The Paladin is excluded, even when solo.
This replaces Light's ordinary healing proc.
Seal of Light costs no mana to activate while the glyph is equipped.
With Seal of Light active, Battle Healer also makes offensive,
mana-powered Paladin spells free at every rank, including the SBA damage
rotation. Healing/buff spells, other spell families, cooldowns and other cast
requirements are unchanged.
Holy Shock is free against a damage target, but retains its cost when healing.
Light healing is reported as visible spell **Battle Healer** (900008), not
the hidden passive glyph aura (900001/900003). This requires the updated
server SQL/native build and shared client MPQ. Targeting, heal absorbs,
overheal and threat formula remain unchanged. Script validation
reports a missing heal spell at startup instead of registering a broken handler.

While Battle Healer and Light are active, Art of War holds
up to three charges without multiplying its cast-time modifier. Successful
Crusader Strike hits guarantee one charge, including fully absorbed hits;
critical strikes do not generate a second charge from the talent.
Natural qualifying critical hits still generate charges normally.
Generating a charge refreshes the 15-second timer, including at the cap.
One charge expires every 15 seconds until none remain. Flash of Light or
Exorcism consumes one charge using the core's existing successful-cast
spell-modifier handling; failed casts do not consume charges.
Removing the glyph or Light immediately clamps remaining charges
to one and restores ordinary progression-adjusted Art of War behavior.
The rank-one talent retains its ordinary cast-time reduction; Crusader Strike
uses the rank-two proc if no rank-one talent/proc is present.
The core implementation is persisted in
[0028](../../patches/azerothcore-android/0028-battle-healer-art-of-war.patch).

**Seal of Wisdom is entirely stock:** no custom mana regeneration, seal-cost
waiver, free offensive casts or custom Art of War behavior under Wisdom.
The final replay-safe
[Light-design migration](data/sql/db-world/base/zzz_battle_healer_light_design.sql)
removes only obsolete custom Wisdom bindings after the legacy imports.
Compatibility script handlers also no longer energize or suppress Wisdom.
The stance multipliers are persisted in
[0029](../../patches/azerothcore-android/0029-battle-healer-light-stance.patch).
Protector patch 0021 uses independent trailing context so the native build
can still recognize it as already applied when patch 0029 is present.
Damage is halved before absorbs/resists for melee, spells and periodic
damage, without applying the multiplier twice to redirected damage.
Healing is increased in the shared heal-absorb pipeline, covering direct,
periodic and triggered heals, including the conversion heal. Both multipliers
stop immediately when Light or the glyph is absent. Receiving healing from
other characters does not gain the bonus; non-player units are not modified.
Direct health edits outside
the combat/healing pipeline are not spell damage or healing.

While Seal of Righteousness is active, Divine Protector doubles total armor
and generated threat, prevents critical hits from NPCs and adds 50% of qualifying direct
melee damage to an absorb shield. The shield is capped at 20% of maximum
health and lasts 10 seconds, refreshed by qualifying hits. Righteousness
costs no mana to activate while the glyph is equipped. Seal casts still use
the normal global cooldown.
Both Seal of Righteousness IDs (20154 and 21084) are supported.
Armor recalculates on seal/glyph application and removal and on normal stat
updates; the bonus does not persist when either requirement is removed.
With both active, incoming physical and magic damage processed by the core's
absorb/resist pipeline is reduced by another 20% (integer reduction rounded
down), before shield consumption. It is damage reduction, not shield absorption,
and does not require a remaining shield. Direct health removal that bypasses
that pipeline is not changed.
Auto-attacks and single-target direct melee abilities also cleave two other
enemies for 30% base physical damage each, within 8 yards of the primary
target. Only enemies already fighting the party are eligible; CC targets
are excluded. Cleave generates normal threat but cannot cleave again.
Divine Storm additionally heals the Paladin for 25% of actual maximum health
once per successful cast, not per enemy hit, while the glyph and either
Righteousness seal are active. Its existing group healing is unchanged.
The visible Holy heal **Divine Protector** (900009) bypasses progression
healing adjustments; healing absorbs and overheal still apply.
The replay-safe [balance SQL](data/sql/db-world/base/glyph_balance.sql) adds
this heal and additive Crusader Strike, Art of War talent and Divine Storm
script bindings. It requires matching server and client updates.

Damage-derived glyph effects bypass a second Individual Progression adjustment:
Light healing (900008, plus 900001 and legacy 900003), Protector cleave (900005), and the
progression aura 89505's percentage effect modifier on fresh shields (900007).
The original melee damage remains progression-scaled; healing absorbs, overheal,
secondary-target armor/resistance, shield consumption and the max-health cap
still apply. Other spells and other shield modifiers retain their normal behavior.
The shield exemption is persisted in core patch
[0027](../../patches/azerothcore-android/0027-glyph-progression-scaling.patch).
It requires a rebuilt server and realm restart, not a client patch change.
The same patch preserves both Art of War procs (53489/59578) from that progression
effect modifier, so its -100% Flash of Light/Exorcism cast-time reduction
remains instant instead of being weakened to -77%, only while Battle Healer
and Light are active. Normal cast times, cooldowns and GCD remain unchanged.

The optional [Bygdok Glyph Tooltips addon](../../client-addons/BygdokGlyphTooltips/README.md)
can show the shield's remaining absorption. The module answers self-only addon
requests with the actual current absorb amount; polling occurs only while the
player is viewing the shield tooltip. Install the updated APK and addon for
this display; the MPQ alone cannot show the live remaining amount.

The old Light item 900003 is retained only as an alias for Battle Healer, so
existing owned items remain usable. Character migration replaces old Light
glyphs with Battle Healer and clears duplicate old glyph slots per
specialization. Back up character databases before upgrading.

Build the server APK with `npm run build`; deploy only when ready. Copy the
shared [enUS client patch](../../client-patches/enUS/patch-enUS-4.MPQ) to
the client separately, without overwriting an unrelated patch. Install and
enable the [BygdokGlyphProgression addon](../../client-addons/BygdokGlyphProgression/)
in the client's `Interface/AddOns` directory to open glyphs at level 10.
The server and client must be updated together. The archive is client-derived;
observe applicable distribution rights.

## Targeted glyph diagnostics

Enable the existing **Server Stall Diagnostics** setting and restart the realm
after installing a diagnostic build. `Server.log` then includes
`BYGDOK_GLYPH_LIGHT_CHECK`, `LIGHT_HANDLER`, `LIGHT_TARGET`, `LIGHT_HEAL`,
`SHIELD_CHECK` and `SHIELD_AMOUNT` (all with the `BYGDOK_GLYPH_` prefix).
Each glyph aura samples at most one proc per second; related handler/target/
result lines belong to that sample. Diagnostics do not change proc eligibility.
Target summaries show missing/self/offline/dead/map/phase/range exclusions.
Healing results show requested, modified, effective, absorbed and overheal
amounts. Shield results show source spell (0 for auto-attacks), proc damage,
previous amount, 50% addition, max health, 20% cap, requested amount and the
actual aura amount after application or refresh. `present=false` explicitly
reports a shield that was not present after the cast.
Reproduce briefly, then retrieve `Server.log` over ADB or share the glyph lines.
No in-game chat output is generated.

Run `python -m unittest scripts.tests.test_glyph_of_wisdom
scripts.tests.test_glyph_combat_patch scripts.tests.test_glyph_tooltips
scripts.tests.test_glyph_slot_progression scripts.tests.test_paladin_seal_levels -v`
and consult the guide for the C++ and disposable-database prerequisites.
The Art of War lifecycle regression executes the actual patched aura and
spell-modifier methods from the cached core; set `BYGDOK_CORE_SOURCE` if the
cache cannot be discovered. Client/Lua tests require `mpyq` and `lupa`.
Tests and a successful build do not substitute for verification on a live
realm and matching client.
