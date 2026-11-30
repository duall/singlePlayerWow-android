package com.denartes.bygdoketernal.realm

import com.denartes.bygdoketernal.R

data class RealmEra(val label: String, val artwork: Int?)

object RealmProgression {
    fun parseStage(value: String): Int? =
        value.takeIf { it.matches(Regex("-?[0-9]+")) }?.toIntOrNull()?.takeIf { it in 0..18 }

    private val eras = listOf(
        RealmEra("Molten Core", R.drawable.tier_00_molten_core),
        RealmEra("Blackwing Lair and Onyxia", R.drawable.tier_02_blackwing_lair),
        RealmEra("Blackwing Lair and Onyxia", R.drawable.tier_02_blackwing_lair),
        RealmEra("Ahn'Qiraj War Effort", R.drawable.tier_03_aq_war_effort),
        RealmEra("Ahn'Qiraj War", R.drawable.tier_04_aq_war),
        RealmEra("Ahn'Qiraj", R.drawable.tier_05_ahn_qiraj),
        RealmEra("Naxxramas", R.drawable.tier_06_naxxramas),
        RealmEra("The Dark Portal", R.drawable.tier_07_dark_portal),
        RealmEra("Karazhan", R.drawable.tier_08_karazhan),
        RealmEra("Serpentshrine Cavern and Tempest Keep", null),
        RealmEra("Hyjal Summit and Black Temple", null),
        RealmEra("Zul'Aman", null),
        RealmEra("Sunwell Plateau", null),
        RealmEra("Wrath: Naxxramas, Eye of Eternity and Obsidian Sanctum", null),
        RealmEra("Ulduar", null),
        RealmEra("Trial of the Crusader", null),
        RealmEra("Icecrown Citadel", null),
        RealmEra("Ruby Sanctum", null),
        RealmEra("Wrath completed", null)
    )

    fun fromConfig(text: String): RealmEra? {
        val mod = RealmMods.individualProgression
        val values = RealmModConfig.values(text)
        if (!RealmModConfig.enabled(mod, text) ||
            values["IndividualProgression.RealmWideProgression"]?.lowercase() !in setOf("1", "true")
        ) return null
        val stage = values["IndividualProgression.RealmProgressionStage"]?.let(::parseStage)
        require(stage != null) {
            "IndividualProgression.RealmProgressionStage must be an integer from 0 to 18"
        }
        return eras[stage]
    }
}
