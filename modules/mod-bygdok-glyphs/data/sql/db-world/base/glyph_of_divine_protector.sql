-- Replay-safe reserved ID checks for the new glyph and its shield.
START TRANSACTION;
CREATE TEMPORARY TABLE `divine_protector_check` (`error` varchar(80) NOT NULL PRIMARY KEY);
INSERT INTO `divine_protector_check` VALUES ('divine_protector_conflict'), ('divine_protector_missing_template');
INSERT INTO `divine_protector_check`
SELECT 'divine_protector_missing_template'
WHERE NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 41109);
INSERT INTO `divine_protector_check`
SELECT 'divine_protector_conflict' WHERE
  EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900005 AND NOT (
    `Name_Lang_enUS` = 'Glyph of the Divine Protector' AND `Attributes` = 192 AND
    `ProcTypeMask` = 20 AND `ProcChance` = 100 AND `Effect_1` = 6 AND `EffectAura_1` = 4))
  OR EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900006 AND NOT (
    `Name_Lang_enUS` = 'Glyph of the Divine Protector' AND `Effect_1` = 74 AND `EffectMiscValue_1` = 60002))
  OR EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900007 AND NOT (
    `Name_Lang_enUS` = 'Divine Protector Shield' AND `DurationIndex` = 1 AND
    `Effect_1` = 6 AND `EffectDieSides_1` = 0 AND `EffectAura_1` = 69 AND `EffectMiscValue_1` = 127))
  OR EXISTS (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60002 AND NOT (
    `SpellID` = 900005 AND `GlyphSlotFlags` = 0 AND `SpellIconID` = 3124))
  OR EXISTS (SELECT 1 FROM `item_dbc` WHERE `ID` = 900005 AND NOT (
    `ClassID` = 16 AND `SubclassID` = 2 AND `DisplayInfoID` = 58832))
  OR EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900005 AND NOT (
    `name` = 'Glyph of the Divine Protector' AND `class` = 16 AND `subclass` = 2 AND
    `spellid_1` = 900006 AND `RequiredLevel` = 10))
  OR EXISTS (SELECT 1 FROM `spell_proc` WHERE `SpellId` = 900005 AND NOT (
    `ProcFlags` = 20 AND `SpellPhaseMask` = 2 AND `Chance` = 100))
  OR EXISTS (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 900005
    AND `ScriptName` <> 'spell_glyph_of_divine_protector');
DROP TEMPORARY TABLE `divine_protector_check`;

INSERT INTO `spell_dbc`
(`ID`, `Attributes`, `CastingTimeIndex`, `ProcTypeMask`, `ProcChance`, `RangeIndex`,
 `EquippedItemClass`, `Effect_1`, `EffectDieSides_1`, `ImplicitTargetA_1`, `EffectAura_1`,
 `SpellIconID`, `Name_Lang_enUS`, `SpellClassSet`, `EffectChainAmplitude_1`,
 `EffectChainAmplitude_2`, `EffectChainAmplitude_3`, `SchoolMask`)
SELECT 900005, 192, 1, 20, 100, 1, -1, 6, 1, 1, 4, 1,
 'Glyph of the Divine Protector', 10, 1, 1, 1, 1
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900005);

INSERT INTO `spell_dbc`
(`ID`, `Attributes`, `Targets`, `CastingTimeIndex`, `InterruptFlags`, `ProcChance`, `RangeIndex`,
 `EquippedItemClass`, `Effect_1`, `EffectMiscValue_1`, `EffectSpellClassMaskA_1`, `SpellVisualID_1`,
 `SpellVisualID_2`, `SpellIconID`, `Name_Lang_enUS`, `EffectChainAmplitude_1`,
 `EffectChainAmplitude_2`, `EffectChainAmplitude_3`, `RequiredAreasID`, `SchoolMask`)
SELECT 900006, 268435456, 131072, 6, 63, 101, 1, -1, 74, 60002, 536870912, 12369,
 12369, 3267, 'Glyph of the Divine Protector', 1, 1, 1, -1, 1
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900006);

INSERT INTO `spell_dbc`
(`ID`, `CastingTimeIndex`, `DurationIndex`, `RangeIndex`, `EquippedItemClass`, `Effect_1`,
 `EffectDieSides_1`, `ImplicitTargetA_1`, `EffectAura_1`, `EffectMiscValue_1`,
 `Name_Lang_enUS`, `EffectChainAmplitude_1`, `EffectChainAmplitude_2`, `EffectChainAmplitude_3`, `SchoolMask`)
SELECT 900007, 1, 1, 1, -1, 6, 0, 1, 69, 127,
 'Divine Protector Shield', 1, 1, 1, 1
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900007);

INSERT INTO `glyphproperties_dbc` (`ID`, `SpellID`, `GlyphSlotFlags`, `SpellIconID`)
SELECT 60002, 900005, 0, 3124 WHERE NOT EXISTS (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60002);
INSERT INTO `item_dbc` (`ID`, `ClassID`, `SubclassID`, `Sound_Override_Subclassid`, `Material`,
 `DisplayInfoID`, `InventoryType`, `SheatheType`)
SELECT 900005, 16, 2, 0, 4, 58832, 0, 0 WHERE NOT EXISTS (SELECT 1 FROM `item_dbc` WHERE `ID` = 900005);
INSERT INTO `spell_proc` (`SpellId`, `ProcFlags`, `SpellPhaseMask`, `Chance`)
SELECT 900005, 20, 2, 100 WHERE NOT EXISTS (SELECT 1 FROM `spell_proc` WHERE `SpellId` = 900005);
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT 900005, 'spell_glyph_of_divine_protector' WHERE NOT EXISTS
  (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 900005 AND `ScriptName` = 'spell_glyph_of_divine_protector');
CREATE TEMPORARY TABLE `divine_protector_item` LIKE `item_template`;
INSERT INTO `divine_protector_item` SELECT * FROM `item_template` WHERE `entry` = 41109;
UPDATE `divine_protector_item` SET `entry` = 900005, `name` = 'Glyph of the Divine Protector',
 `spellid_1` = 900006, `RequiredLevel` = 10;
INSERT INTO `item_template` SELECT * FROM `divine_protector_item`
WHERE NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900005);
DROP TEMPORARY TABLE `divine_protector_item`;
COMMIT;
