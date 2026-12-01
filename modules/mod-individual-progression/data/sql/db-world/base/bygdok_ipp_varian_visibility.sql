-- Preserve Varian's quest and combat AI if an older module install replaced it.
UPDATE `creature_template` SET `ScriptName` = 'npc_king_varian_wrynn'
WHERE `entry` = 29611 AND `ScriptName` = 'npc_ipp_wotlk';

-- Each existing visibility alternative needs the progression gate. GUID-specific
-- conditions take precedence over entry-level conditions in AzerothCore.
INSERT INTO `conditions`
(`SourceTypeOrReferenceId`, `SourceGroup`, `SourceEntry`, `SourceId`, `ElseGroup`,
 `ConditionTypeOrReference`, `ConditionTarget`, `ConditionValue1`, `ConditionValue2`,
 `ConditionValue3`, `NegativeCondition`, `ErrorType`, `ErrorTextId`, `ScriptName`, `Comment`)
SELECT 30, 0, 29611, groups.`SourceId`, groups.`ElseGroup`, 31, 1, 3, 29611, 0, 0, 0, 0,
       'condition_ipp_wotlk_visibility', 'Varian requires Wrath progression'
FROM (
    SELECT DISTINCT `SourceId`, `ElseGroup` FROM `conditions`
    WHERE `SourceTypeOrReferenceId` = 30 AND `SourceGroup` = 0 AND `SourceEntry` = 29611
    UNION
    SELECT 0, 0 FROM DUAL
    WHERE NOT EXISTS (
        SELECT 1 FROM `conditions`
        WHERE `SourceTypeOrReferenceId` = 30 AND `SourceGroup` = 0
          AND `SourceEntry` = 29611 AND `SourceId` = 0
    )
) AS groups
WHERE NOT EXISTS (
    SELECT 1 FROM `conditions` existing
    WHERE existing.`SourceTypeOrReferenceId` = 30 AND existing.`SourceGroup` = 0
      AND existing.`SourceEntry` = 29611 AND existing.`SourceId` = groups.`SourceId`
      AND existing.`ElseGroup` = groups.`ElseGroup` AND existing.`ConditionTypeOrReference` = 31
      AND existing.`ConditionTarget` = 1 AND existing.`ConditionValue1` = 3
      AND existing.`ConditionValue2` = 29611 AND existing.`ConditionValue3` = 0
      AND existing.`NegativeCondition` = 0 AND existing.`ScriptName` = 'condition_ipp_wotlk_visibility'
);
