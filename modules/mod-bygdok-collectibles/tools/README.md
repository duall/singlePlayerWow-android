# Offline collectible catalogue

The committed version 1 seed contains two reviewed direct boss mount paths:
Rivendare 10440 → item 13335 → learn spell 17481 (1%); and heroic Skadi
30807 → item 44151 → learn spell 59996 (1.5%). Both are mode 1,
non-quest, group 0, count 1. Their classifications were reviewed from the
item template's class 15/subclass 5 and mount descriptions; their direct
learned spells are the item's trigger-6 spell slots. The records come from the
pinned core's `data/sql/base/db_world` SQL at core revision
`32fd3472aa74961c91cb9bc942ee3e0a44b36779`. The seed is **not** a
comprehensive catalogue and is not generated from Spell.dbc. Runtime must
validate against the actual updated world; base dumps are not the deployed DB.

No accessible `Spell.dbc` or `SummonProperties.dbc` was found in the pinned
checkout/runtime locations inspected, nor a database client on PATH. An
investigated public DBC repository contained extraction scripts but not the
client DBCs. Obtain actual client DBCs and the fully updated world database for
the normal broad discovery workflow.

The generator is Python 3 standard library only. Run these commands from the
repository root, substituting paths and your database name:

```powershell
python modules\mod-bygdok-collectibles\tools\catalogue.py --database acore_world --client mysql --defaults-extra-file C:\secure\mysql.cnf --spell-dbc C:\game\dbc\Spell.dbc --summon-properties-dbc C:\game\dbc\SummonProperties.dbc --export-snapshot world.json --report candidates.json --sql catalogue.sql
python modules\mod-bygdok-collectibles\tools\catalogue.py --snapshot world.json --spell-dbc C:\game\dbc\Spell.dbc --summon-properties-dbc C:\game\dbc\SummonProperties.dbc --review review.json --report reviewed-candidates.json --sql reviewed-catalogue.sql
python -m unittest discover -s modules\mod-bygdok-collectibles\tests -p test_catalogue.py -v
```

`--defaults-extra-file` is the first client option; put credentials in the
client's protected option file, not in command arguments. Client stderr is
never printed because it could contain secrets. Export is read-only, but it
consists of separate queries: use a consistent, quiescent world database.
Both DBCs are required even for snapshot input. The deterministic snapshot is
a JSON object of table names mapped to lists of numeric row objects; exact
columns are defined by `TABLES` in the generator. `spell_dbc` and
`summonproperties_dbc` override the client DBC rows as in the pinned core.
Generated files may contain world data, so protect them appropriately.

### Reproduce the limited seed without DBCs

The curated extraction deliberately selects only the two reviewed direct
paths, their items, both Skadi templates and the conditions at the two loot
IDs. It is not a full world snapshot and cannot discover other loot paths.
`seed_snapshot.json`, `seed_review.json`, and `seed_report.json` record the
source, explicit review and result. The seed can be regenerated with:

```powershell
python modules\mod-bygdok-collectibles\tools\extract_seed.py --world-sql C:\path\to\azerothcore\data\sql\base\db_world --snapshot modules\mod-bygdok-collectibles\tools\seed_snapshot.json
python modules\mod-bygdok-collectibles\tools\catalogue.py --snapshot modules\mod-bygdok-collectibles\tools\seed_snapshot.json --review modules\mod-bygdok-collectibles\tools\seed_review.json --reviewed-items-only --report modules\mod-bygdok-collectibles\tools\seed_report.json --sql modules\mod-bygdok-collectibles\data\sql\db-world\base\z_bygdok_collectibles_catalogue.sql
```

In this explicit fallback, only `reviewed_items` are considered; no spell or
item categories are inferred. Each review pins the SHA-256 of the canonical
selected item fields, a category, and direct trigger-6 learned spells. A
changed item or a learned ID not present in the item's trigger-6 slots causes
an error. Source and path approvals and all structural safety checks still
apply. It cannot verify spell effects, spell overrides, or discover teaching
chains: these are review assertions, not a substitute for the normal DBC
workflow. Toy approvals still require `toy_items`. Pinned dump SHA-256:

| File | SHA-256 |
|---|---|
| item_template.sql | `bd4859be01946ca1521f7896f558f665e1e1d98890757a3df30e717b62768cc6` |
| creature_template.sql | `0066e4fd35b809986dd325487515087f5a95f4ffe50ea03846c8d8bf5196870a` |
| creature_loot_template.sql | `92ebbddabe4fa8baed2ca553dddf69c061bbdf79831c18da33a5ea526dc347a1` |
| conditions.sql | `1a40806e454211118e0b459e09eb70e0e09807987ead6b321bbd371b93ffeb7d` |

Initially all paths are disabled. Examine the candidates and diagnostics,
check each source and every path against the live world and encounter rules,
then create a review file, for example:

```json
{
  "approved_sources": [10440],
  "approved_paths": ["replace-with-the-full-64-character-path-hash"],
  "toy_items": []
}
```

These illustrative IDs are not an approval or a claim about a drop. Add actual
creature IDs to `approved_sources` (including each difficulty template), full
candidate hashes to `approved_paths`, and manually classified item IDs to
`toy_items`. `approved_sources` also admits non-boss source overrides. A toy
requires all three approvals. Review never overrides structural safety issues.
Changes in creature, row values or path change the SHA-256 identity and revoke
path approval. `id` is the first 32 bits of that hash, with collisions rejected;
hash input is canonical compact JSON of `creature_entry` and the complete path.
Apply `bygdok_collectibles_schema.sql` before the generated SQL, after backing
up existing module data. The generated SQL replaces all three content tables in
one transaction. The shipped seed also replaces existing content, so apply it
only when that is intended.

Categories are mount (0), companion (1), legendary equipment (2), rare/epic
equipment (3), recipe (4), and manually reviewed toy (5). Equipment means
equippable weapon/armor. Mount/companion classification follows item-use spell
learn/trigger chains, mounted aura and summon-property minipet type, not names.
Learned spell IDs are exported separately. Miscellaneous usable items are toy
candidates, not automatically toys. Missing metadata, ambiguous classifications,
unapproved sources/paths, conditional ancestors, quest reference nodes,
repeated reference rolls, zero mode intersections, and ambiguous entry/item
lookups are disabled or reported. Cycles, broken references and missing items
are diagnostics. Some bespoke spell scripts, complex effects, alternative toy
classes, and non-boss sources require further manual investigation; the
generator makes no claim to discover them all.

Each path starts with creature loot and continues through reference loot.
`loot_entry` is the selected creature template's actual `lootid`;
`creature_entry` is the actual difficulty template entry, not the normal
creature entry. `loot_mode` is the bitwise AND of all path masks. The leaf is identified by
`leaf_entry` and `leaf_reference`. Leaf conditions must be copied by runtime;
ancestor conditions are unsupported and disable the path. Runtime must query
each node by entry/item, compare every stored field, enforce the reference link,
and reject stale or newly conditioned ancestors. Do not rely on `path_hash` as
live-world validation. A mode intersection is not a substitute for checking
all runtime eligibility rules.

In the pinned core, a reference with a nonzero group ID belongs to the parent
group, and `LootGroup::Process` invokes the referenced template with group ID
zero. The generator therefore traverses all child rows, without treating the
parent group ID as a child selector. The parent group and leaf groups remain
recorded; a guarantee must supplement completed normal loot rather than displace
the parent's group roll. Core checks each path mask against the encounter mask
separately; the path-wide intersection is conservative and may omit valid
multi-bit encounter-mask combinations.

The version sentinel has one row `(id,version)=(1,1)`; schema installation
uses `INSERT IGNORE`, never silently overwriting a different existing version.
The exact table definitions and indexes are in the schema SQL. Empty content
tables are valid and distinct from a missing version sentinel.
