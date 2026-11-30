-- Run after the original glyph migrations. Retain the old Light item as a
-- compatibility alias so already-owned copies apply the combined glyph.
START TRANSACTION;
CREATE TEMPORARY TABLE `battle_healer_check` (`error` varchar(80) NOT NULL PRIMARY KEY);
INSERT INTO `battle_healer_check` VALUES ('battle_healer_missing_legacy_glyphs'), ('battle_healer_legacy_conflict');
INSERT INTO `battle_healer_check`
SELECT 'battle_healer_missing_legacy_glyphs' WHERE
  NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900001)
  OR NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900002)
  OR NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900004)
  OR NOT EXISTS (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60001)
  OR NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900001)
  OR NOT EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900003);
INSERT INTO `battle_healer_check`
SELECT 'battle_healer_legacy_conflict' WHERE
  EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900001 AND NOT (
    `Name_Lang_enUS` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND
    `Effect_1` = 6 AND `EffectAura_1` = 4 AND `ProcTypeMask` = 20))
  OR EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900002 AND NOT (
    `Name_Lang_enUS` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND
    `Effect_1` = 74 AND `EffectMiscValue_1` = 60000))
  OR EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900004 AND NOT (
    `Name_Lang_enUS` IN ('Glyph of Light', 'Glyph of the Battle Healer') AND
    `Effect_1` = 74 AND `EffectMiscValue_1` IN (60000, 60001)))
  OR EXISTS (SELECT 1 FROM `glyphproperties_dbc` WHERE `ID` = 60001 AND NOT (
    `SpellID` IN (900001, 900003) AND `GlyphSlotFlags` = 0 AND `SpellIconID` = 3124))
  OR EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900001 AND NOT (
    `name` IN ('Glyph of Wisdom', 'Glyph of the Battle Healer') AND
    `class` = 16 AND `subclass` = 2 AND `spellid_1` = 900002))
  OR EXISTS (SELECT 1 FROM `item_template` WHERE `entry` = 900003 AND NOT (
    `name` IN ('Glyph of Light', 'Glyph of the Battle Healer') AND
    `class` = 16 AND `subclass` = 2 AND `spellid_1` = 900004));
DROP TEMPORARY TABLE `battle_healer_check`;
UPDATE `spell_dbc` SET `Name_Lang_enUS` = 'Glyph of the Battle Healer' WHERE `ID` IN (900001, 900002, 900004);
UPDATE `spell_dbc` SET `EffectMiscValue_1` = 60000 WHERE `ID` = 900004;
UPDATE `glyphproperties_dbc` SET `SpellID` = 900001 WHERE `ID` = 60001;
UPDATE `item_template` SET `name` = 'Glyph of the Battle Healer', `RequiredLevel` = 10
WHERE `entry` IN (900001, 900003);
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT 900001, 'spell_glyph_of_light' WHERE NOT EXISTS
 (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 900001 AND `ScriptName` = 'spell_glyph_of_light');
COMMIT;
