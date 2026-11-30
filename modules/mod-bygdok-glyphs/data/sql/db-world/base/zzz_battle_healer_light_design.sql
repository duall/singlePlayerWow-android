-- Remove only obsolete custom Wisdom bindings after the legacy glyph imports.
DELETE FROM `spell_script_names`
WHERE (`spell_id` = 900001 AND `ScriptName` = 'spell_glyph_of_wisdom')
   OR (`spell_id` = 20166 AND `ScriptName` = 'spell_seal_of_wisdom_glyph');
