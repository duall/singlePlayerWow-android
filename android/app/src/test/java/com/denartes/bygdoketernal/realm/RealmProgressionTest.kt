package com.denartes.bygdoketernal.realm

import com.denartes.bygdoketernal.R
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Test

class RealmProgressionTest {
    private fun config(stage: String, enabled: String = "1", realmWide: String = "1") = """
        IndividualProgression.Enable = $enabled
        IndividualProgression.RealmWideProgression = $realmWide
        IndividualProgression.RealmProgressionStage = $stage
    """.trimIndent()

    @Test
    fun `all completed stages map to the active era`() {
        val labels = listOf(
            "Molten Core", "Blackwing Lair and Onyxia", "Blackwing Lair and Onyxia",
            "Ahn'Qiraj War Effort", "Ahn'Qiraj War", "Ahn'Qiraj", "Naxxramas",
            "The Dark Portal", "Karazhan", "Serpentshrine Cavern and Tempest Keep",
            "Hyjal Summit and Black Temple", "Zul'Aman", "Sunwell Plateau",
            "Wrath: Naxxramas, Eye of Eternity and Obsidian Sanctum", "Ulduar",
            "Trial of the Crusader", "Icecrown Citadel", "Ruby Sanctum", "Wrath completed"
        )
        labels.forEachIndexed { stage, label ->
            assertEquals(label, RealmProgression.fromConfig(config(stage.toString()))?.label)
        }
        assertEquals(R.drawable.tier_00_molten_core, RealmProgression.fromConfig(config("0"))?.artwork)
        assertEquals(R.drawable.tier_02_blackwing_lair, RealmProgression.fromConfig(config("1"))?.artwork)
        assertEquals(R.drawable.tier_08_karazhan, RealmProgression.fromConfig(config("8"))?.artwork)
        assertNull(RealmProgression.fromConfig(config("9"))?.artwork)
    }

    @Test
    fun `disabled mode and invalid stages are not shown as a realm era`() {
        assertNull(RealmProgression.fromConfig(config("0", enabled = "0")))
        assertNull(RealmProgression.fromConfig(config("0", realmWide = "0")))
        assertNull(RealmProgression.fromConfig(config("0") + "\nBygdok.Mod.Enabled = 0"))
        listOf("-1", "19", "1.5", "bad", "+1").forEach { stage ->
            assertThrows(IllegalArgumentException::class.java) {
                RealmProgression.fromConfig(config(stage))
            }
        }
    }

    @Test
    fun `settings editor validates the realm mode and stage`() {
        val mod = RealmMods.individualProgression
        val defaults = config("0")
        RealmModConfig.validate(mod, config("18"), defaults)
        listOf("-1", "19", "1.5", "+1", "bad").forEach { stage ->
            assertThrows(IllegalArgumentException::class.java) {
                RealmModConfig.validate(mod, config(stage), defaults)
            }
        }
        assertThrows(IllegalArgumentException::class.java) {
            RealmModConfig.validate(mod, config("0", realmWide = "2"), defaults)
        }
    }
}
