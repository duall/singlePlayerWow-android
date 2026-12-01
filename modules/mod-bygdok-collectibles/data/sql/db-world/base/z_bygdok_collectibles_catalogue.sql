-- Generated deterministically by catalogue.py; apply schema first.
START TRANSACTION;
DELETE FROM `mod_bygdok_collectibles_path`;
DELETE FROM `mod_bygdok_collectibles_spells`;
DELETE FROM `mod_bygdok_collectibles_catalogue`;
INSERT INTO `mod_bygdok_collectibles_catalogue` VALUES (1370129305,13335,10440,10440,1,0,1,10440,0,'51aa8399f3d12c16819ea04d72b7879376629cdca3015b926c6113cfc8ea5b67');
INSERT INTO `mod_bygdok_collectibles_path` VALUES (1370129305,0,10440,13335,0,1.0,0,1,0,1,1);
INSERT INTO `mod_bygdok_collectibles_catalogue` VALUES (1180913057,44151,30807,30807,1,0,1,30807,0,'46634da128d343c4423d9784c68298b08cb153fb2a0c18c079b39d933e17b9b3');
INSERT INTO `mod_bygdok_collectibles_path` VALUES (1180913057,0,30807,44151,0,1.5,0,1,0,1,1);
INSERT INTO `mod_bygdok_collectibles_spells` VALUES (13335,17481);
INSERT INTO `mod_bygdok_collectibles_spells` VALUES (44151,59996);
COMMIT;
