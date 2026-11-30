-- Each specialization keeps the first old Wisdom/Light slot; any second
-- occurrence is cleared rather than granting the same glyph twice.
UPDATE `character_glyphs` SET
 `glyph1` = IF(`glyph1` IN (60000,60001), 60000, `glyph1`),
 `glyph2` = IF(`glyph2` IN (60000,60001), IF(`glyph1` = 60000, 0, 60000), `glyph2`),
 `glyph3` = IF(`glyph3` IN (60000,60001), IF(60000 IN (`glyph1`,`glyph2`), 0, 60000), `glyph3`),
 `glyph4` = IF(`glyph4` IN (60000,60001), IF(60000 IN (`glyph1`,`glyph2`,`glyph3`), 0, 60000), `glyph4`),
 `glyph5` = IF(`glyph5` IN (60000,60001), IF(60000 IN (`glyph1`,`glyph2`,`glyph3`,`glyph4`), 0, 60000), `glyph5`),
 `glyph6` = IF(`glyph6` IN (60000,60001), IF(60000 IN (`glyph1`,`glyph2`,`glyph3`,`glyph4`,`glyph5`), 0, 60000), `glyph6`)
WHERE 60000 IN (`glyph1`,`glyph2`,`glyph3`,`glyph4`,`glyph5`,`glyph6`)
   OR 60001 IN (`glyph1`,`glyph2`,`glyph3`,`glyph4`,`glyph5`,`glyph6`);
