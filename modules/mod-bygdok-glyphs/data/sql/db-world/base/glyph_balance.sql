START TRANSACTION;
CREATE TEMPORARY TABLE `glyph_balance_check` (`error` varchar(80) NOT NULL PRIMARY KEY);
INSERT INTO `glyph_balance_check` VALUES ('glyph_balance_reserved_heal_conflict');
INSERT INTO `glyph_balance_check`
SELECT 'glyph_balance_reserved_heal_conflict' WHERE EXISTS (
    SELECT 1 FROM `spell_dbc` WHERE `ID` = 900009 AND NOT (
        `Name_Lang_enUS` <=> 'Divine Protector' AND `Attributes` = 0 AND
        `CastingTimeIndex` = 1 AND `RangeIndex` = 1 AND `EquippedItemClass` = -1 AND
        `Effect_1` = 10 AND `EffectDieSides_1` = 0 AND `ImplicitTargetA_1` = 1 AND
        `EffectAura_1` = 0 AND `ProcTypeMask` = 0 AND `SpellClassSet` = 0 AND `SchoolMask` = 2));
DROP TEMPORARY TABLE `glyph_balance_check`;
INSERT INTO `spell_dbc`
(`ID`, `CastingTimeIndex`, `RangeIndex`, `EquippedItemClass`, `Effect_1`,
 `EffectDieSides_1`, `ImplicitTargetA_1`, `SpellIconID`, `Name_Lang_enUS`,
 `EffectChainAmplitude_1`, `EffectChainAmplitude_2`, `EffectChainAmplitude_3`, `SchoolMask`)
SELECT 900009, 1, 1, -1, 10, 0, 1, 1, 'Divine Protector', 1, 1, 1, 2
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900009);

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT id, 'spell_battle_healer_crusader_strike' FROM
    (SELECT 35395 AS id UNION ALL SELECT 56575 UNION ALL SELECT 66003) AS spells
WHERE NOT EXISTS (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = id
    AND `ScriptName` = 'spell_battle_healer_crusader_strike');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT id, 'spell_battle_healer_art_of_war_talent' FROM
    (SELECT 53486 AS id UNION ALL SELECT 53488) AS spells
WHERE NOT EXISTS (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = id
    AND `ScriptName` = 'spell_battle_healer_art_of_war_talent');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`)
SELECT 53385, 'spell_divine_protector_divine_storm'
WHERE NOT EXISTS (SELECT 1 FROM `spell_script_names` WHERE `spell_id` = 53385
    AND `ScriptName` = 'spell_divine_protector_divine_storm');
COMMIT;
