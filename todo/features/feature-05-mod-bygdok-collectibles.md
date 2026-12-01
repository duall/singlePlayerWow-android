# Feature 05 – Bygdok Collectibles

## Overview

Implement a standalone module, `mod-bygdok-collectibles`, that guarantees the first drop of eligible collectable items.

The purpose of this module is to eliminate repetitive farming without removing gameplay difficulty or progression requirements.

Players must still legitimately reach and defeat the boss or complete the content associated with obtaining the collectable.

## Implementation Status and Core Boundary

**Implemented with automated/native compilation checks; live integration testing remains.**

The approved generic extension is maintained as
[0034-item-loot-eligibility.patch](../../patches/azerothcore-android/0034-item-loot-eligibility.patch)
against pinned core `32fd3472aa74961c91cb9bc942ee3e0a44b36779`. It adds a
true-by-default item/player/source eligibility veto and optional copy-preserving
script metadata on loot rows. All collectable classification, human/bot
distinctions, recipient selection and acquisition history remain in
[mod-bygdok-collectibles](../../modules/mod-bygdok-collectibles/README.md).

`MiscScript::OnAfterLootTemplateProcess` supplements the individual encounter
after normal rolls, before access lists are populated. It does not edit shared
templates or displace other group selections. The old corpse-wide eligibility
hook and `allowedGUIDs` are not used as item-specific access restrictions.

Group loot and need-before-greed call `AllowedForPlayer` before admitting a
player's roll. The patch also rechecks the new veto when resolving pending
votes, covering inventory, full-bag mail and disenchant paths. Master-loot
assignment, direct looting and AOE delivery already check `AllowedForPlayer`.
AOE stacking now preserves tagged rows, and mail receipt callbacks cover history.
See the module README for the audited distribution-path matrix.

The patch applies/reverses cleanly against the pin. Automated tests exercise
default/veto chaining, a 25-member mixed raid, natural-drop preservation,
copy provenance, ownership/history, categories, source validation and error
paths. Real Android object compilation covers the module, patched core and AOE
integration; Android JVM tests cover the module controls.

The committed reviewed seed covers Rivendare and heroic Skadi mounts. The full
world/DBC discovery and review workflow is implemented, but an exhaustive
deployment catalogue requires the deployed world data and matching DBCs.
Conditional reference ancestors and paths without a common loot-mode bit remain
disabled rather than broadening restrictions. The client loot-row capacity
limit is logged without deleting normal loot or claiming acquisition.

A full linked runtime, deployed database migration and live loot-method matrix
on the integration phone are still release validation requirements. No phone
deployment or end-to-end gameplay validation is claimed by the automated checks.

## Account-wide Mounts and Companion Pets

Mounts and non-combat companion pets are shared across eligible human characters
on the same account. This is independent of the guaranteed-drop catalogue:
vendors, quests, achievements, professions and other legitimate permanent spell
acquisitions also contribute. Hunter/Warlock combat pets, guardians, vehicles and
temporary spells are excluded using loaded spell skill lines, mounted effects
and minipet summon properties.

Configuration, exposed through Android's existing module Configure interface:

```ini
BygdokCollectibles.AccountWideMounts = 1
BygdokCollectibles.AccountWidePets = 1
```

Each switch is independent of the other and of guarantee-category switches.
Disabling sharing retains acquired account records and already learned spells.
Acquisition tracking remains active while sharing is off.

Persistent unique `(account_id, spell_id)` records distinguish owned-but-unlearned
items from learned spells. Only learned spells are synchronized; either form
suppresses new mount/pet guarantees account-wide when sharing is enabled.
Other categories remain character-specific. Character deletion never removes
account records. Existing character acquisition history is not replaced.
Android validates all three character tables even when a prior module-bootstrap
marker exists, applying the additive schema on older realms without rerunning
the world catalogue import. Manual server upgrades must apply the account SQL.

Existing login, learn-spell, update and logout hooks implement the feature
entirely in the module; no additional core patch is necessary. Native learning
is recorded immediately, newly created characters synchronize on first login,
and online eligible alts synchronize/recheck requirements within ten seconds.
Snapshots also cover permanent spell additions that bypass learning callbacks.
Synchronous verified writes, unique keys, persistent native/bot/shared provenance
and a reentrancy guard prevent duplicate evidence and recursive learning.

Eligibility retains class/race/faction, source-item/trainer level, riding,
profession, reputation and prerequisite requirements and normal module learning
vetoes. No skills, progression completion or encounter access are granted.
Individual Progression uses the lowest genuine acquisition stage observed for
each spell; shared copies cannot lower that floor.

**Migration safety:** each existing character consolidates on first genuine
human login. Offline characters require that login; bulk importing all offline
alts on human accounts could import PlayerBot collections because historical
human/bot provenance is unavailable. Headless/random bots never contribute or
receive sharing; real-client selfbot assistance qualifies. Subsequent bot-earned
spells on human accounts are marked and excluded from migration. The first
human login is the trust boundary for pre-installation spells whose bot
provenance cannot be recovered.

Legacy acquisition stages are likewise unavailable: import conservatively uses
the character's current IP stage. This can defer an older collection on an
earlier-progression alt until genuine earlier-stage acquisition is observed.
These limitations are explicit rather than silently bypassing progression or
claiming to reconstruct missing history.

Automated coverage includes migration/new characters, persistence/restart/
deletion, all-source classification, combat-pet exclusion, bot isolation,
eligibility, progression provenance, independent configuration, recursion,
duplicate records, account-aware guarantees and database errors. Live deployment
migration and client testing remain release checks.

## Configurable Collectable Categories

The module should support configurable categories, allowing guaranteed first drops to be enabled or disabled independently.

| Category | Guaranteed First Drop |
|---|---|
| Boss mounts | Yes |
| Boss companion pets | Yes |
| Legendary equipment | No |
| Rare equipment | No |
| Profession recipes | No |
| Collectable toys | Yes |

These values represent the default configuration.

## Generated Collectable Catalogue

Develop an offline generation script that analyses the installed world
database, associated spell metadata and creature loot sources. It should produce
reviewable candidates and deterministic SQL, rather than require manual entry
of hundreds of item IDs or classify items repeatedly at runtime.

| Category | Candidate identification |
|---|---|
| Boss mounts | Items teaching mount spells, associated with legitimate boss loot |
| Boss companion pets | Items teaching companion-summoning spells, associated with legitimate boss loot |
| Legendary equipment | Legendary-quality equippable items |
| Rare equipment | Rare- and epic-quality equippable items |
| Profession recipes | Recipe-class items |
| Collectable toys | Novelty-item candidates requiring explicit manual review |

Follow teaching/triggered spell relationships rather than treating every summon
spell as a companion. Use spell metadata matching the pinned server data; do not
assume the world's spell override table contains every DBC spell.

Resolve reference loot recursively, detect cycles, and retain the complete source
path and its restrictions. Account for shared loot IDs, difficulty-specific
creature templates, loot-mode masks, grouped entries, quest requirements and
conditions on both references and final items. Ambiguous or unsupported paths
must be reported for review, not silently enabled. Boss identification also
requires review; an elite creature is not necessarily a boss.

Commit the reviewed SQL catalogue within the standalone module. At runtime,
load and validate it once; preserve normal loot and log invalid or stale entries.
The catalogue must identify at least:

| Field | Purpose |
|---|---|
| `item_entry` | Collectable item ID |
| `creature_entry` | Legitimate creature or boss source |
| `loot_mode` | Applicable encounter loot-mode mask |
| `category` | Independently configurable category |
| `enabled` | Individual source/item override |

The item ID alone cannot be the primary key: an item can have multiple legitimate
sources and restricted source paths. Retain additional path/difficulty metadata
where necessary to avoid broadening availability. Catalogue overrides must never
override encounter restrictions.

## Drop Behaviour

When an eligible collectable would normally be available from a defeated boss:

1. Match the actual loot source, difficulty, loot mode and source-path restrictions against the reviewed catalogue.
2. Check whether the module, category and individual catalogue entry are enabled.
3. Identify human players who satisfy the existing encounter and item-loot eligibility checks.
4. Check whether those humans have already acquired the collectable.
5. If at least one eligible human has not acquired it, guarantee availability of one copy for eligible unacquired humans, not one copy per player.
6. Restrict only module-added guaranteed rows to eligible unacquired humans; naturally occurring rows retain ordinary loot behaviour, even if a bot wins them.
7. Record acquisition only after successful receipt or confirmed existing ownership/learning, not on kill, generation or opening the loot window.
8. If no eligible unacquired human exists, preserve the original drop behaviour.

The module must preserve existing loot eligibility, encounter requirements and progression restrictions.

| Scenario | Behaviour |
|---|---|
| Eligible human has not acquired the collectable | Guaranteed drop |
| All eligible humans have already acquired it | Original drop chance |
| Only a PlayerBot has not acquired it | Original drop chance |
| Human is not eligible for loot | Original drop chance |
| Multiple eligible unacquired humans | Maximum one guaranteed copy of each collectable per encounter |

Do not add another copy when the item already dropped naturally. Natural drops
remain untagged and retain normal counts, probabilities and distribution rules.
The cap applies to guaranteed copies, not a global rewrite of normal loot.
Prevent duplicate insertion, including repeated loot-window opens and AOE-loot
handling. Do not generate another guaranteed copy for each eligible human or
because a previously generated copy has already been looted.

Distribution must work with existing group loot methods and mod-playerbots.
An item-specific eligibility restriction may cause bots to auto-pass; merely
changing their preferred need/greed vote is insufficient if they can still take
the guaranteed item through another loot path.

## Existing Ownership and Persistent Acquisition

Track acquisition per character in the characters database, keyed by character
GUID and item entry. This history supplements existing character data:

- For mounts and companions, check associated known collection spells,
  including the learned spell behind an item's teaching spell.
- Check inventory, equipped items and bank storage for applicable collectables.
- Consult trustworthy existing acquisition history where available.
- Persist confirmed prior ownership so selling, consuming, destroying or trading
  an item later does not restore its guarantee.
- Track successful acquisitions regardless of whether a category is currently
  enabled, and clean up records when a character is deleted.
- Keep acquisition history independent of catalogue source rows: obtaining an
  item from one source also counts when encountering another legitimate source.

Do not claim to reconstruct unavailable history. For example, a toy destroyed
before installation may leave neither an item nor a learned spell nor an
acquisition record. Document such limitations rather than inventing ownership.
Database errors must be reported and must not be interpreted as proof that an
item has never been acquired.

## Compatibility and Validation

Preserve mod-individual-progression encounter access and item conditions, and
use mod-playerbots' human/bot distinction rather than assuming a player-session
object represents a human. Selfbot assistance on the human's own character
qualifies; autonomous party members, alts and random bots do not. Retained core
`recovery_item` history is imported, but account-wide Transmog appearances are
not attributed to individual characters.

Validation must cover solo play; human-plus-bot parties and raids; all-bot
groups; multiple humans; ineligible humans; group loot, need-before-greed,
master loot, free-for-all and round-robin; AOE loot; full bags; repeated opens;
known spells and banked items predating installation; deletion after acquisition;
logout and restart; source references and conditions; and disabled categories.

Compare normal-loot outcomes with the module disabled and with no qualifying
human. Verify that unrelated grouped drops are not displaced and that the
one-guaranteed-copy cap holds in a 25-player raid. Do not claim compatibility
from a successful compile alone.

## Design Principles

**Eliminate repetitive farming, not gameplay difficulty.**

The module should reward legitimate completion of content rather than requiring players to repeat the same encounter potentially hundreds of times.

For example, a player must still reach and defeat Baron Rivendare to obtain his mount. However, the mount is guaranteed on the first eligible kill if the player has not previously acquired it.

Once acquired, the mount returns to its original drop probability.

## Acceptance Criteria

- [x] A standalone `mod-bygdok-collectibles` module is implemented.
- [x] Collectable categories can be enabled or disabled independently through configuration.
- [x] Default category settings match the configuration table above.
- [ ] Eligible collectables are guaranteed to drop if the player has not previously acquired them.
- [ ] Previously acquired collectables retain their original drop probabilities.
- [ ] Existing boss encounters, loot eligibility and progression restrictions remain unchanged.
- [x] The module does not modify drop rates for items outside enabled categories.
- [x] Persistent acquisition storage and restart reload are implemented and covered by automated tests.
- [x] Account mount/companion records, human-login migration and account-aware guarantees are implemented without further core patches.
- [x] Non-catalogue collections, bot/combat-pet exclusion, deletion persistence, eligibility and independent Android settings have automated coverage.
- [ ] Live multi-character account synchronization, legacy migration and progression restrictions pass on the integration phone.
- [x] An offline generator produces deterministic, reviewable catalogue SQL from world and spell data.
- [x] Catalogue rows preserve legitimate sources, difficulties, loot modes and supported reference-path restrictions; unsupported paths are disabled/reported.
- [x] Guarantees apply to eligible, unacquired human characters only.
- [x] At most one guaranteed copy of each collectable is generated per encounter, including with multiple humans.
- [x] Item-specific bot exclusions and natural-drop preservation are implemented and covered by automated tests/source-path audits.
- [x] Known mount/companion spells, inventory and bank ownership predating installation are recognised.
- [x] Acquisition persists after item consumption, sale, destruction or transfer.
- [x] No shared loot-template mutation or global probability changes occur.
- [ ] Compatibility with mod-individual-progression, mod-playerbots and AOE loot is verified.
- [x] Required hooks are confirmed, with explicit prior approval for the generic core patch.
- [x] Module and repository documentation explain configuration, catalogue generation/review, tracking limitations and validation status.
- [x] Naturally occurring drops suppress supplemental copies and retain ordinary distribution.
- [ ] Full deployed world/DBC catalogue is generated and reviewed beyond the two-source seed.
- [ ] Linked runtime, live database persistence and all supported loot methods pass on the integration phone, including full loot-window/capacity cases.