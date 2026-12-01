# Bygdok Collectibles

A standalone first-acquisition loot and account-wide mount/companion collection
module for the pinned Bygdok AzerothCore branch. It removes repetitive farming,
not encounter difficulty, access requirements or progression.

## Behaviour

Normal creature loot is generated first, unchanged. For each enabled, reviewed
catalogue source, the module checks eligible nearby human characters. If at least
one has never acquired the item, and the item is absent from both normal and quest
loot, it adds **one shared copy**, not one per player.

Only the added row carries a recipient restriction. Bots auto-pass group rolls
for it and cannot receive it through master loot or direct looting. Humans who
were not eligible, or already owned it at generation, are not recipients either.
Natural drops have no module metadata and retain normal bot/human eligibility,
counts, rolls and probabilities. A natural drop suppresses the guarantee even
when a bot subsequently wins it.

The human test requires a real-client (non-headless) session, a non-random-bot
account, and Playerbots' `IsRealPlayer` or `IsSelfBot`. A human playing
their own character with selfbot assistance qualifies; autonomous party members,
alts and random bots do not. This does not require Playerbots to be enabled at
runtime. The vendored Playerbots and Individual Progression modules are build
dependencies; either can be disabled at runtime.

Group distribution methods remain in charge: humans still need to loot or win
the item. This is not an automatic award, mail reward or personal-loot system.
For master loot, the master assigns it to an eligible human using the normal
interface. A bot master has no special assignment automation added by this
module. Round-robin ownership is not reassigned.

## Configuration and installation

The repository manifest stages the module, its SQL and its configuration with
the server runtime. The Android **Mods > Bygdok Collectibles** card controls the
master switch; Configure exposes guarantee category and independent account
collection switches. Rebuild the server runtime
and APK to deploy source changes; JVM tests do not update a phone's worldserver.

The standalone defaults in [the configuration](conf/mod_bygdok_collectibles.conf.dist)
are:

| Category | Guarantee |
|---|---|
| Boss mounts | On |
| Boss companion pets | On |
| Legendary equipment | Off |
| Rare/epic equippable equipment | Off |
| Profession recipes | Off |
| Reviewed toys | On |

`BygdokCollectibles.AccountWideMounts = 1` and
`BygdokCollectibles.AccountWidePets = 1` enable sharing independently. They do
not depend on the guarantee categories or `BygdokCollectibles.Enable` (the
guarantee-generation switch). Android's Mods card master switch disables the
module through the repository's normal module-loading controls. Account and
character history, and spells already learned, are retained when disabled.

For manual installation, apply the world schema, then the generated catalogue
from [world SQL](data/sql/db-world/base), and **both SQL files** from
[characters SQL](data/sql/db-characters/base) to their corresponding databases.
Do not install only the module against an unpatched core.
On Android, the existing-module bootstrap marker is trusted only when the
character history, account collection and spell-provenance tables all exist.
An older realm automatically reapplies the idempotent character base SQL when
any are missing, without reimporting/replacing the world catalogue. A manual
server upgrade must likewise apply the new account SQL before startup.

Reloading configuration affects new encounters. Tracking remains active while
guarantees/categories are disabled. Existing restricted drops remain restricted
even after a config reload disables the module. Restart the server after changing
catalogue content, loot data or condition definitions; live catalogue/loot reload
is not supported.

## Catalogue generation and review

[The offline tools](tools/README.md) export the deployed world database, read
matching 3.3.5a spell/summon DBC data and classify mount-learning items, companion
learning items, legendary equipment, rare/epic equippable items and recipes.
Toys require explicit reviewed classification. Guaranteed-drop classification
remains offline; account sharing separately indexes loaded mount/companion spell
metadata once at startup. Neither feature mutates shared loot templates.

Sources retain actual difficulty-template creature IDs and loot IDs, leaf
template identity, each reference-path node, mode masks and a provenance hash.
References are traversed recursively with cycle detection; grouped references
follow this pinned core's behaviour of processing all referenced child groups.
Before enabling candidates, review their source and exact path hash. Ambiguous
spells, unsafe paths and unreviewed toys remain disabled and appear in the report.

Example in PowerShell, with credentials in a private client defaults file:

```powershell
python modules\mod-bygdok-collectibles\tools\catalogue.py --database acore_world --client mysql --defaults-extra-file C:\secure\mysql.cnf --spell-dbc C:\game\dbc\Spell.dbc --summon-properties-dbc C:\game\dbc\SummonProperties.dbc --export-snapshot world.json --report candidates.json --sql catalogue.sql

python modules\mod-bygdok-collectibles\tools\catalogue.py --snapshot world.json --spell-dbc C:\game\dbc\Spell.dbc --summon-properties-dbc C:\game\dbc\SummonProperties.dbc --review review.json --report reviewed-candidates.json --sql reviewed-catalogue.sql
```

Commit the reviewed SQL, not credentials or a character database export. Generated
SQL replaces catalogue, source-path and learned-spell content, never acquisition
history or core loot tables. `enabled = 0` is an individual source/path override;
category switches remain an additional runtime gate.

The committed seed contains two reviewed mount sources extracted from the pinned
world SQL:

| Item | Actual source/loot entry | Learned spell | Original chance |
|---|---|---|---|
| Deathcharger's Reins (13335) | Baron Rivendare (10440) | 17481 | 1% |
| Reins of the Blue Proto-Drake (44151) | Heroic Skadi template (30807) | 59996 | 1.5% |

The seed is deliberately **not an exhaustive realm catalogue**. Full live world
data and matching DBCs were not available during implementation. Seed
classifications are explicitly reviewed and pinned to item metadata hashes;
they are not presented as DBC-effect verification. The reproducible seed
extraction command and review inputs are documented with the tools. Pets, toys
and further mounts require generating and reviewing the deployment's catalogue.

Startup validates enabled catalogue rows against current creature loot IDs and
every recorded path row. Invalid/stale sources are logged and skipped. Leaf
conditions are copied from loaded loot templates and evaluated through normal
core eligibility. Conditional or quest-restricted reference ancestors are
rejected rather than flattened unsafely. Effective mode masks use a conservative
intersection; paths with no common bit are not enabled.

## Persistent ownership

`mod_bygdok_collectibles_acquisitions` stores `(guid, item_entry, acquired_at)`
per character, independent of source and current item possession. History is
loaded with a sentinel so a database failure cannot masquerade as an empty
collection. Newly confirmed acquisitions are saved synchronously and verified;
an error logs explicitly and stops new guarantees until restart.

At login the module imports:

- Previously stored module acquisition history.
- Equipped, bagged and banked items, plus mail attachments.
- Retained core `recovery_item` history.
- Known collection/recipe spells recorded in the catalogue.

Successful item stores/equips, inventory transfers, mail retrieval, loot receipts,
group-roll rewards (including full-bag mail), and spell learning update history.
Permanent character deletion removes it in the character-deletion transaction.
Selling, consuming, destroying or trading an
acquired item does not reset its guarantee.

There is no trustworthy way to reconstruct a destroyed pre-installation toy
without retained history. Account-wide Transmog appearances are not evidence
that a particular character acquired an item and are deliberately not imported.
No kill, loot generation, failed inventory operation or loot-window opening
marks acquisition.

## Account-wide mounts and companion pets

Account sharing covers all permanent collection spells in the loaded world/DBC
data, **not just the reviewed boss catalogue**. Vendor, quest, achievement,
profession and other legitimate acquisitions use the same path. Mounts require
the mounts skill-line classification and a mounted aura; companions require
the companions skill line and a summon with `SUMMON_TYPE_MINIPET` properties.
Hunter/Warlock combat pets, guardians, vehicles and temporary spells are excluded.
Teaching-item chains and trainer requirements are indexed at startup, with cycle
detection. Restart after changing spell, trainer or item data.

The existing player login, successful spell-learning, player-update and logout
hooks suffice. Synchronization calls normal `Player::learnSpell`, preserving
other modules' learning vetoes; **no additional core patch is required**.

### Persistence, synchronization and guarantees

- `mod_bygdok_collectibles_account` has a unique `(account_id, spell_id)` key,
  a permanent learned flag, acquisition timestamp and progression floor.
- `mod_bygdok_collectibles_spell_origins` records native-human, bot and shared
  spell provenance per character. It prevents shared/bot spells from being
  re-imported as independent human acquisitions after a relog or restart.
- Native learning is recorded immediately. Other eligible online characters
  synchronize within ten seconds; login also synchronizes, including first login
  of new characters. The periodic/logout snapshot catches permanent spells added
  directly by scripts that bypass the learning callback.
- Account writes and provenance writes are synchronous and verified. Failed
  reads are not treated as empty collections: errors are logged and account
  sharing/new guarantees stop until restart. A per-character reentrancy guard
  prevents recursive learning events from contributing new acquisition evidence.
- Acquiring an unlearned teaching item records account ownership but **does not
  teach its spell**. Once learned, eligible alts may learn it. With sharing
  enabled for that category, either form of account ownership suppresses the
  supplemental guarantee for all characters on the account, even an alt that
  cannot yet learn/use it. Natural loot is untouched.
- Existing character item-acquisition history remains intact. Other collectible
  categories stay character-specific. Permanent character deletion clears only
  character history/provenance, never account collection records.

### Eligibility and progression

Before sharing, the module checks spell class/race fit, spell level, prerequisite
spells, and applicable teaching-item or trainer requirements. Item checks include
core faction, class, race, level, riding/profession skill, required-spell and
module item-use checks, plus required reputation. Trainer-only mounts retain
their trainer level, skill and prerequisite abilities. Normal spell casting,
location and usage restrictions remain in the core; sharing grants neither
riding/profession skills nor progression completion.

With Individual Progression enabled, an account spell also retains the **lowest
genuine acquisition stage** observed for it. An alt must reach that stage (unless
excluded from IP). Native acquisition at an earlier stage can lower the floor;
learning a shared copy cannot. Realm-wide progression and IP-excluded accounts
use IP's configured semantics.

Legacy spell records do not contain their original acquisition stage. Migration
uses the source character's current stage conservatively; consequently a vanilla
mount imported from a late-progression character may be deferred on an earlier
alt until a genuine earlier-stage acquisition is observed. This avoids silently
opening late-progression collections on fresh characters.

### Safe migration and PlayerBots

Existing collections consolidate automatically when each character first logs
in through a genuine client. Known permanent spells and existing tracked item
history are imported without deleting/replacing any character data. Offline
alts need one human login before their legacy spells join the collection.
Migration and acquisition recording continue when sharing switches are off.

There is deliberately **no bulk import of every offline character on a human
account**: this branch does not retain historical human/bot learning provenance,
and same-account alts can have been autonomous bots. Such a bulk import could
contaminate human collections. A bot/headless login does not contribute, including
before its AI is attached; random-bot accounts never contribute or receive
sharing. Selfbot assistance on an actual human client remains eligible. Bot
learning on human accounts is marked and excluded from subsequent login imports.
For pre-installation spells on a character later played by a human, the first
human login is the migration trust boundary; older bot provenance cannot be
reconstructed.

## Generic core patch

[0034-item-loot-eligibility.patch](../../patches/azerothcore-android/0034-item-loot-eligibility.patch)
is maintained alongside the existing Android core patches. It contains no
collectible classification, bot detection, item IDs, config or acquisition logic.

It adds:

1. `GlobalScript::CanLootItem(Player const*, LootItem const&, ObjectGuid)`:
   a true-by-default additional veto after existing eligibility checks. Any
   module may veto; no module can use it to bypass core conditions.
2. Optional shared `LootItem::customData`, using the existing `DataMap`, so
   immutable script metadata survives vector relocation and loot-row copies.
   Natural rows leave it null.
3. A second check of the new veto when resolving pending group-roll votes, before
   awarding, mailing or disenchanting the item. Eligibility can change during
   the roll countdown.
4. The existing group-roll reward callback for successfully mailed roll rewards,
   allowing modules to observe those receipts as well as inventory receipts.

The old corpse-level hook lacks item context and is not used to exclude bots.
No Playerbots changes are required.

| Distribution path | Enforcement |
|---|---|
| Group loot / need before greed | `CanRollOnItem` calls `AllowedForPlayer`; bots auto-pass restricted rows |
| Roll resolution, including need/greed mail and disenchant | New veto is rechecked in `CountTheRoll` |
| Master-loot assignment | `HandleLootMasterGiveOpcode` checks the target's `AllowedForPlayer` |
| Direct looting / free-for-all / round-robin | `Player::StoreLootItem` checks `AllowedForPlayer` |
| AOE direct/full-bag mail | Existing item eligibility check before delivery; receipt callback emitted for mail |
| AOE aggregation | Restricted rows follow group rules and stay on the original corpse; metadata-bearing rows cannot stack into ordinary rows |

AOE users may therefore need to click the original boss corpse for its
guaranteed item. This preserves distribution and source conditions rather than
turning the AOE window into a route around them.

The 3.3.5 client supports only 18 visible loot rows. Existing quest rows are
reserved conservatively as well as normal rows. If no row is available, the
module logs the source/item and leaves existing loot intact; it does not delete
normal drops, silently award items or claim acquisition. Enabling broad equipment
categories can reach this engine limit. Resolve capacity/catalogue scope before
using such a configuration on content that produces full loot windows.

## Validation

- The maintained patch applies to, and reverses cleanly from, the pinned core.
- Executable C++ tests cover default/veto chaining, a 25-member mixed raid,
  human-only shared copies, natural drops, item-copy provenance, known spells,
  ownership persistence, disabled categories, restart/deletion, DB failure,
  source paths, modes, difficulty templates, all-bot/selfbot cases and capacity.
- Source-path audits cover each distribution entry in the table above.
- Offline generator tests cover classification, source/reference restrictions,
  deterministic SQL, review safety and seed reproducibility.
- Android JVM tests cover registration, configuration, independent category
  and account-sharing preferences, boolean validation and toggling without
  losing history/settings.
- Executable account tests cover non-catalogue mounts/companions, exclusion of
  combat pets and temporary spells, human-login migration, new characters,
  restart/deletion, cross-account isolation, independent switches, level/riding/
  profession/faction/race/class/reputation/prerequisite checks, learning/item-use
  vetoes, trainer-only mounts, progression/provenance, bot/selfbot isolation,
  direct spell additions, recursive callbacks, account-owned guarantees and
  fail-closed persistence. SQL tests check additive/idempotent schema creation
  and unique account keys.

Run the Python tests with a native C++17 compiler and `AC_CORE_SRC` set to the
patched pinned checkout (or use the existing WSL native build cache):

```powershell
python -m unittest scripts.tests.test_bygdok_collectibles -v
python -m unittest discover -s modules\mod-bygdok-collectibles\tests -p "test_catalogue.py" -v
python -m unittest scripts.tests.test_stage_server_modules scripts.tests.test_aoe_loot_upgrade -v

Set-Location android
.\gradlew.bat :app:testDebugUnitTest --tests com.denartes.bygdoketernal.realm.RealmModConfigTest --console=plain
```

Compilation against real pinned Android headers and CMake loader registration
are separate checks from the behavioral harness. A full linked runtime, deployed
MariaDB migration and live client loot-method matrix on the integration phone
remain release checks; unit tests do not establish end-to-end gameplay validation.
