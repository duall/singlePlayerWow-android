-- The app and AzerothCore's updater both import this base file. Check existing
-- records before inserting missing ones so replay never overwrites another mod.
START TRANSACTION;

CREATE TEMPORARY TABLE `glyph_of_wisdom_check` (`error` varchar(80) NOT NULL PRIMARY KEY);
INSERT INTO `glyph_of_wisdom_check` VALUES
('glyph_of_wisdom_missing_item_template'),
('glyph_of_wisdom_reserved_id_conflict');
INSERT INTO `glyph_of_wisdom_check`
SELECT 'glyph_of_wisdom_missing_item_template'
WHERE NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 41109);

INSERT INTO `glyph_of_wisdom_check`
SELECT 'glyph_of_wisdom_reserved_id_conflict' WHERE
  EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900001 AND NOT (
    `Name_Lang_enUS` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND `Attributes` = 192 AND
    `CastingTimeIndex` = 1 AND `ProcTypeMask` = 20 AND `ProcChance` = 100 AND
    `RangeIndex` = 1 AND `EquippedItemClass` = -1 AND `Effect_1` = 6 AND
    `EffectDieSides_1` = 1 AND `ImplicitTargetA_1` = 1 AND `EffectAura_1` = 4 AND
    `SpellIconID` = 1 AND `SpellClassSet` = 10 AND `EffectChainAmplitude_1` = 1 AND
    `EffectChainAmplitude_2` = 1 AND `EffectChainAmplitude_3` = 1 AND `SchoolMask` = 1))
  OR EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900002 AND NOT (
    `Name_Lang_enUS` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND `Attributes` = 268435456 AND
    `Targets` = 131072 AND `CastingTimeIndex` = 6 AND `InterruptFlags` = 63 AND
    `ProcChance` = 101 AND `RangeIndex` = 1 AND `EquippedItemClass` = -1 AND
    `Effect_1` = 74 AND `EffectMiscValue_1` = 60000 AND
    `EffectSpellClassMaskA_1` = 536870912 AND `SpellVisualID_1` = 12369 AND
    `SpellVisualID_2` = 12369 AND `SpellIconID` = 3267 AND
    `EffectChainAmplitude_1` = 1 AND `EffectChainAmplitude_2` = 1 AND
    `EffectChainAmplitude_3` = 1 AND `RequiredAreasID` = -1 AND `SchoolMask` = 1))
  OR EXISTS (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60000 AND NOT (
    `SpellID` = 900001 AND `GlyphSlotFlags` = 0 AND `SpellIconID` = 3124))
  OR EXISTS (SELECT 1 FROM `item_dbc` WHERE `ID` = 900001 AND NOT (
    `ClassID` = 16 AND `SubclassID` = 2 AND `Sound_Override_Subclassid` = 0 AND
    `Material` = 4 AND `DisplayInfoID` = 58832 AND `InventoryType` = 0 AND `SheatheType` = 0))
  OR EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900001 AND NOT (
    `name` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND `class` = 16 AND `subclass` = 2 AND `spellid_1` = 900002))
  OR EXISTS (SELECT 1 FROM `spell_proc` WHERE `SpellId` = 900001 AND NOT (
    `SchoolMask` = 0 AND `SpellFamilyName` = 0 AND `SpellFamilyMask0` = 0 AND
    `SpellFamilyMask1` = 0 AND `SpellFamilyMask2` = 0 AND `ProcFlags` = 20 AND
    `SpellTypeMask` = 0 AND `SpellPhaseMask` = 2 AND `HitMask` = 0 AND
    `AttributesMask` = 0 AND `DisableEffectsMask` = 0 AND `ProcsPerMinute` = 0 AND
    `Chance` = 100 AND `Cooldown` = 0 AND `Charges` = 0))
  OR EXISTS (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 900001
    AND `ScriptName` NOT IN ('spell_glyph_of_wisdom', 'spell_glyph_of_light'));
DROP TEMPORARY TABLE `glyph_of_wisdom_check`;

INSERT INTO `spell_dbc`
(`ID`, `Attributes`, `CastingTimeIndex`, `ProcTypeMask`, `ProcChance`,
 `RangeIndex`, `EquippedItemClass`, `Effect_1`, `EffectDieSides_1`,
 `ImplicitTargetA_1`, `EffectAura_1`, `SpellIconID`, `Name_Lang_enUS`,
 `SpellClassSet`, `EffectChainAmplitude_1`, `EffectChainAmplitude_2`,
 `EffectChainAmplitude_3`, `SchoolMask`)
SELECT 900001, 192, 1, 20, 100, 1, -1, 6, 1, 1, 4, 1, 'Glyph of Wisdom',
 10, 1, 1, 1, 1 WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900001);

INSERT INTO `spell_dbc`
(`ID`, `Attributes`, `Targets`, `CastingTimeIndex`, `InterruptFlags`,
 `ProcChance`, `RangeIndex`, `EquippedItemClass`, `Effect_1`,
 `EffectMiscValue_1`, `EffectSpellClassMaskA_1`, `SpellVisualID_1`, `SpellVisualID_2`,
 `SpellIconID`, `Name_Lang_enUS`, `EffectChainAmplitude_1`, `EffectChainAmplitude_2`,
 `EffectChainAmplitude_3`, `RequiredAreasID`, `SchoolMask`)
SELECT 900002, 268435456, 131072, 6, 63, 101, 1, -1, 74, 60000, 536870912, 12369,
 12369, 3267, 'Glyph of Wisdom', 1, 1, 1, -1, 1
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900002);

INSERT INTO `glyphproperties_dbc` (`ID`, `SpellID`, `GlyphSlotFlags`, `SpellIconID`)
SELECT 60000, 900001, 0, 3124 WHERE NOT EXISTS
  (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60000);

INSERT INTO `item_dbc`
(`ID`, `ClassID`, `SubclassID`, `Sound_Override_Subclassid`, `Material`,
 `DisplayInfoID`, `InventoryType`, `SheatheType`)
SELECT 900001, 16, 2, 0, 4, 58832, 0, 0
WHERE NOT EXISTS (SELECT 1 FROM `item_dbc` WHERE `ID` = 900001);

INSERT INTO `spell_proc` (`SpellId`, `ProcFlags`, `SpellPhaseMask`, `Chance`)
SELECT 900001, 20, 2, 100 WHERE NOT EXISTS
  (SELECT 1 FROM `spell_proc` WHERE `SpellId` = 900001);

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT 900001, 'spell_glyph_of_wisdom' WHERE NOT EXISTS
  (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 900001 AND `ScriptName` = 'spell_glyph_of_wisdom');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT 20166, 'spell_seal_of_wisdom_glyph' WHERE NOT EXISTS
  (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 20166 AND `ScriptName` = 'spell_seal_of_wisdom_glyph');

CREATE TEMPORARY TABLE `glyph_of_wisdom_item` LIKE `item_template`;
INSERT INTO `glyph_of_wisdom_item` SELECT * FROM `item_template` WHERE `entry` = 41109;
UPDATE `glyph_of_wisdom_item`
SET `entry` = 900001, `name` = 'Glyph of Wisdom', `spellid_1` = 900002;
INSERT INTO `item_template` SELECT * FROM `glyph_of_wisdom_item`
WHERE NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900001);
DROP TEMPORARY TABLE `glyph_of_wisdom_item`;
COMMIT;
