-- A visible heal identity; the passive glyph aura is hidden from the client combat log.
START TRANSACTION;
CREATE TEMPORARY TABLE `battle_healer_heal_check` (`error` varchar(80) NOT NULL PRIMARY KEY);
INSERT INTO `battle_healer_heal_check` VALUES ('battle_healer_heal_reserved_id_conflict');
INSERT INTO `battle_healer_heal_check`
SELECT 'battle_healer_heal_reserved_id_conflict' WHERE EXISTS (
    SELECT 1 FROM `spell_dbc` WHERE `ID` = 900008 AND NOT (
        `Name_Lang_enUS` <=> 'Battle Healer' AND `Attributes` = 0 AND
        `CastingTimeIndex` = 1 AND `RangeIndex` = 1 AND `EquippedItemClass` = -1 AND
        `Effect_1` = 10 AND `EffectDieSides_1` = 0 AND `ImplicitTargetA_1` = 21 AND
        `EffectAura_1` = 0 AND `ProcTypeMask` = 0 AND `SpellClassSet` = 0 AND `SchoolMask` = 2));
DROP TEMPORARY TABLE `battle_healer_heal_check`;
INSERT INTO `spell_dbc`
(`ID`, `CastingTimeIndex`, `RangeIndex`, `EquippedItemClass`, `Effect_1`,
 `EffectDieSides_1`, `ImplicitTargetA_1`, `SpellIconID`, `Name_Lang_enUS`,
 `EffectChainAmplitude_1`, `EffectChainAmplitude_2`, `EffectChainAmplitude_3`, `SchoolMask`)
SELECT 900008, 1, 1, -1, 10, 0, 21, 1, 'Battle Healer', 1, 1, 1, 2
WHERE NOT EXISTS (SELECT 1 FROM `spell_dbc` WHERE `ID` = 900008);
COMMIT;
