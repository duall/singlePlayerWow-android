CREATE TABLE IF NOT EXISTS mod_bygdok_collectibles_account (
    account_id INT UNSIGNED NOT NULL,
    spell_id INT UNSIGNED NOT NULL,
    learned TINYINT UNSIGNED NOT NULL DEFAULT 0,
    required_stage TINYINT UNSIGNED NOT NULL DEFAULT 0,
    acquired_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (account_id, spell_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS mod_bygdok_collectibles_spell_origins (
    guid INT UNSIGNED NOT NULL,
    spell_id INT UNSIGNED NOT NULL,
    origin TINYINT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (guid, spell_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
