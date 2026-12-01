# Bygdok Enchanting

## Status

`mod-bygdok-enchanting` has an experimental enchanting service, disabled by
default, with a Mods switch. It does not yet provide disenchanting or replace
or disable the existing NPC enchanter. Do not remove the existing module on
the assumption that this service is complete.

The staged module discovers direct permanent-enchant spells from the
Enchanting skill line and checks the corresponding enchantment and reagent
data. Spells with unsupported additional effects, profession-dependent or
self-only enchantments, missing reagents, or no reviewed progression
classification are excluded. Discovery logs the number of classified and
unclassified candidates, and reports mapped spells that fail validation.
The catalogue feeds a paginated trainer gossip menu. Equipment and recipes
are revalidated at purchase, and the customer chooses whether to provide
all materials or pay their vendor sell value with a configurable multiplier.
The service fee is based on the trainer cost or formula purchase price; no
player profession skill is granted. A reagent with a zero vendor sell price
uses the configurable `EnchanterNPC.ReagentFallbackPrice`, default 1 copper
per item before the material multiplier. This applies to many reagents across
Classic, TBC and Wrath. Missing item data or invalid fallback configuration
disable the affected trainer-supplied option; missing or zero acquisition
prices exclude the recipe entirely. No AH bot pricing is used.
See the [module README](../modules/mod-bygdok-enchanting/README.md) for
configuration and limitations.

Trainer detection uses the core's effective trainer record, its tradeskill
requirement, and its taught spells rather than NPC names or rank. In the
pinned core's base SQL, trainer IDs 94, 95, 96 and 114 all have Enchanting
skill requirements, with 29 corresponding creature-default-trainer rows.
That is a source-data check, not a verification of every trainer in an
installed realm or of NPCs with custom gossip scripts.
Focused tests exercise detection by trainer requirement, taught skill and
triggered recipe, as well as negative cases. Transaction tests cover failed
payment, changed enchantments, and materials split between carried stacks;
these tests do not replace in-game validation.

The mapping currently contains nine early Classic spells and eight reviewed
TBC and Wrath formulas. See the
[module README](../modules/mod-bygdok-enchanting/README.md) for its evidence.
Any further classification requires an independent review of its earliest
availability, including raid tier where applicable; level and expansion
alone are not reliable historical evidence.

The supported v20.0 client DBC archive was inspected directly: all seventeen
mapped spells belong to the Enchanting skill line, have one permanent-enchant
effect, nonempty reagents, and enchantment entries without self-only flags
or skill requirements. This verifies the raw catalogue inputs, not runtime
spell overrides, trainer menus, payment, or in-game behavior.

## Persistence investigation

Normal vendor purchases validate capacity and then mutate the character's
money and inventory in memory. Crafting consumes reagents before its spell
effects. The core normally saves character money and inventory later in a
database transaction, including during periodic saves and logout; the normal
commit is asynchronous. A process or persistence failure can therefore affect
ordinary transactions too. Requiring a special synchronous save merely because
disenchanting uses inventory would not by itself be justified by this
comparison.

Disenchanting has additional hazards: releasing native item loot can destroy
the equipment while materials remain in the loot window, and the automatic
loot-storage helper skips drops that do not fit. The existing persistent
item-loot facility is used for ordinary containers, not disenchanting: it
commits independently and reloads through the ordinary item-loot template.
It cannot atomically preserve a disenchant roll, fee and inventory mutation.
Generating again after a failed capacity check or disconnect can reroll.

The strict requested guarantees therefore require a focused core change, not
merely using the normal save path. A proportionate design would make one
generated disenchant result durable, validate the *combined* placement of all
its drops, and commit the source removal, fee, all outputs and roll state as
one outcome-aware operation. It must leave the character's in-memory
inventory consistent on commit failure; the current save path clears update
state before the asynchronous result is known. The exact API and handling
of an unknown commit outcome need design and failure-injection tests before
implementation. No disenchanting implementation or core change has been
made.
