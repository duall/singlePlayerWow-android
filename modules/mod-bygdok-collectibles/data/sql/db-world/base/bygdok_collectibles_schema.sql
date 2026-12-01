CREATE TABLE IF NOT EXISTS `mod_bygdok_collectibles_version` (
  `id` tinyint unsigned NOT NULL,
  `version` int unsigned NOT NULL,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
INSERT IGNORE INTO `mod_bygdok_collectibles_version` (`id`,`version`) VALUES (1,1);

CREATE TABLE IF NOT EXISTS `mod_bygdok_collectibles_catalogue` (
  `id` int unsigned NOT NULL,
  `item_entry` int unsigned NOT NULL,
  `creature_entry` int unsigned NOT NULL,
  `loot_entry` int unsigned NOT NULL,
  `loot_mode` smallint unsigned NOT NULL,
  `category` tinyint unsigned NOT NULL,
  `enabled` tinyint unsigned NOT NULL DEFAULT 0,
  `leaf_entry` int unsigned NOT NULL,
  `leaf_reference` tinyint unsigned NOT NULL,
  `path_hash` char(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `path_hash` (`path_hash`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `mod_bygdok_collectibles_path` (
  `catalogue_id` int unsigned NOT NULL,
  `node_index` int unsigned NOT NULL,
  `entry` int unsigned NOT NULL,
  `item` int unsigned NOT NULL,
  `reference` int NOT NULL,
  `chance` float NOT NULL,
  `quest_required` tinyint unsigned NOT NULL,
  `loot_mode` smallint unsigned NOT NULL,
  `group_id` tinyint unsigned NOT NULL,
  `min_count` tinyint unsigned NOT NULL,
  `max_count` tinyint unsigned NOT NULL,
  PRIMARY KEY (`catalogue_id`,`node_index`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `mod_bygdok_collectibles_spells` (
  `item_entry` int unsigned NOT NULL,
  `spell_id` int unsigned NOT NULL,
  PRIMARY KEY (`item_entry`,`spell_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
