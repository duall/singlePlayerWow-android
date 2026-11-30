-- The module bootstrap and core updater can both apply this migration.
UPDATE `trainer_spell` SET `ReqLevel` = 10 WHERE `SpellId` = 20165;
UPDATE `trainer_spell` SET `ReqLevel` = 14 WHERE `SpellId` = 20166;
