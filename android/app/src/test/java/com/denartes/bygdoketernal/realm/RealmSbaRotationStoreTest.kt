package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmSbaRotationStoreTest {
    @Test
    fun `working copy retains a submitted draft while the server is stopped or processing`() {
        val root = Files.createTempDirectory("sba-working-copy").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val key = SbaRotationKey(2, 2)
            val defaults = File(root, "defaults/${key.fileName}")
            requireNotNull(defaults.parentFile).mkdirs()
            defaults.writeText(configuration())
            val candidate = configuration().replace("\"name\": \"Standard\"", "\"name\": \"Pending\"")
            val revision = store.submit(key, candidate)
            assertEquals(revision, JSONObject(store.loadWorking(key)).getString("revision"))
            assertEquals(defaults.readText(), store.load(key))
            val pending = File(root, "pending/${key.fileName}")
            val processing = File(root, "pending/${key.fileName}.processing")
            Files.move(pending.toPath(), processing.toPath())
            assertEquals(revision, JSONObject(store.loadWorking(key)).getString("revision"))
            assertTrue(processing.delete())
            assertEquals(defaults.readText(), store.loadWorking(key))
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `copy across specialisations replaces only chosen rotation with independent ids and conditions`() {
        val root = Files.createTempDirectory("sba-copy").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val destinationKey = SbaRotationKey(2, 2)
            val sourceKey = SbaRotationKey(2, 1)
            val source = configuration()
                .replace("\"specialisationIndex\": 2", "\"specialisationIndex\": 1")
                .replace("\"id\": \"divine-storm\",", "\"id\": \"divine-storm\", \"conditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"level\",\"operator\":\">=\",\"value\":10}]},")
            val destination = configuration()
            val copied = JSONObject(store.copyRotation(sourceKey, source, "standard", "singleTarget",
                destinationKey, destination, "standard", "cleave"))
            val rotations = copied.getJSONArray("profiles").getJSONObject(0).getJSONObject("rotations")
            val entries = rotations.getJSONArray("cleave")
            assertEquals(2, entries.length())
            assertEquals(53385, entries.getJSONObject(0).getInt("spellId"))
            assertTrue(entries.getJSONObject(0).getString("id") != "divine-storm")
            assertTrue(entries.getJSONObject(0).has("conditions"))
            assertEquals(2, rotations.getJSONArray("singleTarget").length())
            store.validate(destinationKey, copied.toString())
            assertTrue(runCatching {
                store.copyRotation(SbaRotationKey(1, 1), source, "standard", "singleTarget",
                    destinationKey, destination, "standard", "cleave")
            }.isFailure)
            assertTrue(runCatching {
                store.copyRotation(sourceKey, source, "missing", "singleTarget",
                    destinationKey, destination, "standard", "cleave")
            }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validation rejects unsupported fields and invalid property types`() {
        val root = Files.createTempDirectory("sba-invalid-properties").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val key = SbaRotationKey(2, 2)
            val original = configuration()
            val invalidDocuments = listOf(
                original.replace("\"schemaVersion\": 1", "\"schemaVersion\": 1, \"extra\": true"),
                original.replace("\"fallback\": true", "\"fallback\": \"true\""),
                original.replace("\"spellId\": 53385", "\"spellId\": 53385.5"),
                original.replace("\"spellId\": 53385", "\"spellId\": 53385, \"conditions\": \"invalid\""),
                original.replace("\"spellId\": 53385", "\"spellId\": 53385, \"explicitRank\": 53385")
            )
            invalidDocuments.forEach { assertTrue(runCatching { store.validate(key, it) }.isFailure) }
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `profile import preserves existing profiles and rejects duplicate ids`() {
        val root = Files.createTempDirectory("sba-profile-import").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val key = SbaRotationKey(2, 2)
            val exported = """{"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[
                {"id":"custom","name":"Custom",
                 "activationConditions":{"operator":"AND","rules":[{"type":"level","operator":">=","value":10}]},
                 "rotations":{"singleTarget":[{"id":"custom-entry","spellId":53385}],"cleave":[],"aoe":[]}}]}"""
            val merged = store.importProfile(key, configuration(), exported)
            val profiles = JSONObject(merged).getJSONArray("profiles")
            assertEquals(2, profiles.length())
            assertEquals("custom", profiles.getJSONObject(0).getString("id"))
            assertEquals("standard", profiles.getJSONObject(1).getString("id"))
            assertTrue(runCatching { store.importProfile(key, merged, exported) }.isFailure)
            assertTrue(runCatching { store.importProfile(key, configuration(), exported.replace("\"classId\":2", "\"classId\":1")) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `restoring factory fallback preserves custom profiles and avoids entry id collisions`() {
        val root = Files.createTempDirectory("sba-factory-fallback").toFile()
        try {
            val key = SbaRotationKey(2, 2)
            val defaults = File(root, "defaults/${key.fileName}")
            requireNotNull(defaults.parentFile).mkdirs()
            defaults.writeText(configuration())
            val store = RealmSbaRotationStore(root)
            val draft = JSONObject(configuration())
            val fallback = draft.getJSONArray("profiles").getJSONObject(0)
            fallback.getJSONObject("rotations").put("singleTarget", JSONArray())
            val custom = JSONObject("""{"id":"custom","name":"Custom","enabled":true,
                "activationConditions":{"operator":"AND","rules":[{"type":"level","operator":">=","value":10}]},
                "rotations":{"singleTarget":[{"id":"divine-storm","spellId":53385}],"cleave":[],"aoe":[]}}""")
            draft.put("profiles", JSONArray().put(custom).put(fallback))
            val before = draft.toString()

            val restored = JSONObject(store.restoreFactoryFallback(key, before))
            val profiles = restored.getJSONArray("profiles")
            assertEquals(custom.toString(), profiles.getJSONObject(0).toString())
            val restoredFallback = profiles.getJSONObject(1)
            assertEquals("standard", restoredFallback.getString("id"))
            val entries = restoredFallback.getJSONObject("rotations").getJSONArray("singleTarget")
            assertEquals(2, entries.length())
            assertEquals(53385, entries.getJSONObject(0).getInt("spellId"))
            assertTrue(entries.getJSONObject(0).getString("id") != "divine-storm")
            assertEquals("crusader-strike", entries.getJSONObject(1).getString("id"))
            assertEquals(before, draft.toString())
            assertEquals(configuration(), defaults.readText())
            store.validate(key, restored.toString())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `condition metadata exposes the supported engine condition names`() {
        assertEquals(
            setOf(
                "auraPresent", "auraStacks", "auraCharges", "auraRemaining", "cooldownRemaining", "isCasting", "isChanneling", "isHostile",
                "isMoving", "targetCreatureType", "targetDistance", "targetInMeleeRange", "targetInFront", "targetBehind",
                "targetExists", "targetValid",
                "itemEquipped", "itemSetBonus", "weaponSubclass", "glyphEquipped", "spellLearned", "lastSuccessfulCast",
                "timeSinceSuccessfulCast", "combatDuration", "talentLearned", "talentRank", "healthPercent", "health", "missingHealth",
                "maxHealth", "resource", "missingResource", "maxResource", "resourcePercent", "shapeshiftForm",
                "level", "classId", "specialisationIndex", "enemyCount", "comboPoints", "inCombat", "petAlive", "petPresent"
            ),
            SbaConditionCatalog.ids
        )
        assertTrue(SbaConditionCatalog.types.all { it.label.isNotBlank() && it.description.isNotBlank() && it.operators.isNotEmpty() })
    }

    @Test
    fun `server condition metadata replaces the editor and validator catalog`() {
        val root = Files.createTempDirectory("sba-condition-catalog").toFile()
        try {
            val catalog = File(root, "catalog/conditions.json")
            requireNotNull(catalog.parentFile).mkdirs()
            catalog.writeText(
                """{"schemaVersion":1,"conditions":[{"id":"serverCondition","label":"Server condition","description":"Loaded from the engine","subjects":["self"],"operators":["present","absent"],"parameters":[{"name":"glyphId","type":"reference","required":true,"catalog":"glyphs","minimum":1,"maximum":4294967295}]}]}"""
            )
            val store = RealmSbaRotationStore(root)
            assertEquals(
                SbaConditionMetadata(
                    "serverCondition", "Server condition", "Loaded from the engine",
                    listOf("present", "absent"), true, listOf("self"),
                    listOf(SbaConditionParameterMetadata("glyphId", "reference", true, "glyphs", 1.0, 4294967295.0))
                ),
                store.conditionMetadata().single()
            )
            val unsupported = configuration().replace(
                "\"id\": \"divine-storm\",",
                "\"id\": \"divine-storm\", \"conditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"auraPresent\",\"spellId\":1234}]},"
            )
            val metadataDriven = configuration().replace(
                "\"id\": \"divine-storm\",",
                "\"id\": \"divine-storm\", \"conditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"serverCondition\",\"glyphId\":7,\"operator\":\"present\"}]},"
            )
            val invalidMetadataValue = metadataDriven.replace("\"glyphId\":7", "\"glyphId\":0")
            val unknownMetadataField = metadataDriven.replace("\"glyphId\":7", "\"glyphId\":7,\"value\":1")
            store.validate(SbaRotationKey(2, 2), metadataDriven)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), unsupported) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidMetadataValue) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), unknownMetadataField) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate supports last and elapsed successful spell cast conditions`() {
        val root = Files.createTempDirectory("sba-cast-history-condition").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"history\",\"name\":\"History\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"lastSuccessfulCast\",\"spellId\":1234,\"operator\":\"present\"},{\"type\":\"timeSinceSuccessfulCast\",\"spellId\":1234,\"operator\":\">=\",\"value\":1000},{\"type\":\"combatDuration\",\"operator\":\">=\",\"value\":1000}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val invalidReference = valid.replace("\"spellId\":1234", "\"spellId\":0")
            val invalidDuration = valid.replace("\"value\":1000", "\"value\":-1")
            val fractionalCombatDuration = valid.replace(
                "\"type\":\"combatDuration\",\"operator\":\">=\",\"value\":1000",
                "\"type\":\"combatDuration\",\"operator\":\">=\",\"value\":1.5"
            )

            store.validate(SbaRotationKey(2, 2), valid)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidReference) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidDuration) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), fractionalCombatDuration) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `save atomically writes a validated custom profile with a revision`() {
        val root = Files.createTempDirectory("sba-rotations").toFile()
        try {
            val key = SbaRotationKey(2, 2)
            val defaults = File(root, "defaults/${key.fileName}")
            requireNotNull(defaults.parentFile).mkdirs()
            defaults.writeText(configuration())

            val store = RealmSbaRotationStore(root)
            val revision = store.save(key, configuration())
            val custom = JSONObject(File(root, "custom/${key.fileName}").readText())

            assertTrue(revision.isNotBlank())
            assertEquals(revision, custom.getString("revision"))
            assertEquals("standard", JSONObject(store.load(key))
                .getJSONArray("profiles").getJSONObject(0).getString("id"))
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `restore removes only the custom override`() {
        val root = Files.createTempDirectory("sba-restore").toFile()
        try {
            val key = SbaRotationKey(2, 2)
            val defaults = File(root, "defaults/${key.fileName}")
            requireNotNull(defaults.parentFile).mkdirs()
            defaults.writeText(configuration())
            val store = RealmSbaRotationStore(root)
            store.save(key, configuration())
            store.submit(key, configuration())
            val custom = File(root, "custom/${key.fileName}")
            val pending = File(root, "pending/${key.fileName}")
            val processing = File(root, "pending/${key.fileName}.processing")
            processing.writeText(configuration())

            store.restoreDefault(key)

            assertFalse(custom.exists())
            assertFalse(pending.exists())
            assertFalse(processing.exists())
            assertTrue(defaults.isFile)
            assertEquals(defaults.readText(), store.load(key))
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `online restore stages a revisioned request without deleting active configuration`() {
        val root = Files.createTempDirectory("sba-online-restore").toFile()
        try {
            val key = SbaRotationKey(2, 2)
            val store = RealmSbaRotationStore(root)
            val active = File(root, "custom/${key.fileName}")
            val activeRevision = store.save(key, configuration())

            val restoreRevision = requireNotNull(store.restoreDefault(key, waitForServer = true))
            val request = File(root, "pending/${key.fileName}.restore")

            assertTrue(restoreRevision.isNotBlank())
            assertTrue(active.isFile)
            assertEquals(activeRevision, JSONObject(active.readText()).getString("revision"))
            assertEquals("$restoreRevision\n", request.readText())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `submit stages a candidate without replacing the active custom rotation`() {
        val root = Files.createTempDirectory("sba-submit").toFile()
        try {
            val key = SbaRotationKey(2, 2)
            val store = RealmSbaRotationStore(root)
            val activeRevision = store.save(key, configuration())
            val active = File(root, "custom/${key.fileName}")
            val originalActive = active.readText()
            val submittedRevision = store.submit(key, configuration().replace("\"name\": \"Standard\"", "\"name\": \"Candidate\""))
            val pending = JSONObject(File(root, "pending/${key.fileName}").readText())

            assertTrue(activeRevision.isNotBlank())
            assertTrue(submittedRevision.isNotBlank())
            assertEquals(submittedRevision, pending.getString("revision"))
            assertEquals("Candidate", pending.getJSONArray("profiles").getJSONObject(0).getString("name"))
            assertEquals(originalActive, active.readText())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate rejects unknown conditions and duplicate ability IDs`() {
        val root = Files.createTempDirectory("sba-validation").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val unknownCondition = configuration().replace(
                "\"id\": \"divine-storm\",",
                "\"id\": \"divine-storm\", \"conditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"futureCondition\"}]},"
            )
            val duplicateId = configuration().replace("\"id\": \"crusader-strike\"", "\"id\": \"divine-storm\"")

            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), unknownCondition) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), duplicateId) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `empty root activation groups are unconditional for AND and OR`() {
        val root = Files.createTempDirectory("sba-empty-groups").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            for (operator in listOf("AND", "OR")) {
                val config = configuration().replace(
                    "\"fallback\": true,",
                    "\"fallback\": true, \"activationConditions\":{\"operator\":\"$operator\",\"rules\":[]},"
                )
                store.validate(SbaRotationKey(2, 2), config)
            }
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate accepts actual enemy counts above the scenario cap`() {
        val root = Files.createTempDirectory("sba-enemy-count").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"multi\",\"name\":\"Multi\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"enemyCount\",\"operator\":\">=\",\"value\":2}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val fiveEnemies = valid.replace("\"value\":2", "\"value\":5")
            val invalid = valid.replace("\"value\":2", "\"value\":-1")

            store.validate(SbaRotationKey(2, 2), valid)
            store.validate(SbaRotationKey(2, 2), fiveEnemies)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalid) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate accepts resource subjects and rejects incompatible boolean operators`() {
        val root = Files.createTempDirectory("sba-resource-conditions").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"resource-profile\",\"name\":\"Resource\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"inCombat\",\"subject\":\"self\",\"operator\":\"true\"},{\"type\":\"targetInFront\",\"subject\":\"currentTarget\",\"operator\":\"true\"},{\"type\":\"targetBehind\",\"subject\":\"currentTarget\",\"operator\":\"false\"},{\"type\":\"weaponSubclass\",\"operator\":\"==\",\"value\":7},{\"type\":\"petPresent\",\"operator\":\"false\"},{\"type\":\"resourcePercent\",\"subject\":\"self\",\"operator\":\">=\",\"value\":60},{\"type\":\"resource\",\"subject\":\"currentTarget\",\"operator\":\">\",\"value\":0}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val invalidOperator = valid.replace("\"operator\":\"true\"", "\"operator\":\">=\"")
            val invalidPetSubject = valid.replace(
                "\"type\":\"petPresent\",\"operator\":\"false\"",
                "\"type\":\"petPresent\",\"subject\":\"self\",\"operator\":\"false\""
            )
            val invalidTargetFacingOperator = valid.replace(
                "\"type\":\"targetInFront\",\"subject\":\"currentTarget\",\"operator\":\"true\"",
                "\"type\":\"targetInFront\",\"subject\":\"currentTarget\",\"operator\":\">=\""
            )
            val invalidWeaponSubclass = valid.replace(
                "\"type\":\"weaponSubclass\",\"operator\":\"==\",\"value\":7",
                "\"type\":\"weaponSubclass\",\"operator\":\"==\",\"value\":256"
            )

            store.validate(SbaRotationKey(2, 2), valid)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidOperator) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidPetSubject) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidTargetFacingOperator) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidWeaponSubclass) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate item equipped conditions require a positive item ID and presence operator`() {
        val root = Files.createTempDirectory("sba-item-condition").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"item-profile\",\"name\":\"Item\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"itemEquipped\",\"itemId\":12345,\"operator\":\"present\"}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val invalidItemId = valid.replace("\"itemId\":12345", "\"itemId\":0")
            val invalidOperator = valid.replace("\"operator\":\"present\"", "\"operator\":\">=\"")

            store.validate(SbaRotationKey(2, 2), valid)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidItemId) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidOperator) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate item set bonus conditions require a positive set ID and presence operator`() {
        val root = Files.createTempDirectory("sba-item-set-condition").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"set-profile\",\"name\":\"Set\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"itemSetBonus\",\"itemSetId\":900,\"operator\":\"present\"}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val invalidSetId = valid.replace("\"itemSetId\":900", "\"itemSetId\":0")
            val invalidOperator = valid.replace("\"operator\":\"present\"", "\"operator\":\">=\"")

            store.validate(SbaRotationKey(2, 2), valid)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidSetId) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidOperator) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `validate talent rank conditions require a talent ID and bounded rank`() {
        val root = Files.createTempDirectory("sba-talent-rank-condition").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val valid = configuration().replace(
                "\"profiles\": [",
                "\"profiles\": [{\"id\":\"talent-profile\",\"name\":\"Talent rank\",\"activationConditions\":{\"operator\":\"AND\",\"rules\":[{\"type\":\"talentRank\",\"talentId\":1234,\"operator\":\">=\",\"value\":2}]},\"rotations\":{\"singleTarget\":[],\"cleave\":[],\"aoe\":[]}},"
            )
            val invalidTalentId = valid.replace("\"talentId\":1234", "\"talentId\":0")
            val invalidRank = valid.replace("\"value\":2", "\"value\":6")

            store.validate(SbaRotationKey(2, 2), valid)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidTalentId) }.isFailure)
            assertTrue(runCatching { store.validate(SbaRotationKey(2, 2), invalidRank) }.isFailure)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `debug request is scoped to the class specialization and report`() {
        val root = Files.createTempDirectory("sba-debugger").toFile()
        try {
            val store = RealmSbaRotationStore(root)
            val key = SbaRotationKey(2, 2)
            val requestId = store.requestDebug(key)
            val request = File(root, "debug/requests/class-2/spec-2.request")
            assertEquals("$requestId\n", request.readText())
            assertTrue(store.debugReport(key) == null)

            val report = File(root, "debug/reports/class-2/spec-2.json")
            requireNotNull(report.parentFile).mkdirs()
            report.writeText("""{"classId":2,"specialisationIndex":2,"requestId":"$requestId"}""")
            assertEquals(requestId, requireNotNull(store.debugReport(key)).getString("requestId"))
        } finally {
            root.deleteRecursively()
        }
    }

    private fun configuration(): String = """
        {
          "schemaVersion": 1,
          "classId": 2,
          "specialisationIndex": 2,
          "profiles": [
            {
              "id": "standard",
              "name": "Standard",
              "fallback": true,
              "rotations": {
                "singleTarget": [
                  {"id": "divine-storm", "spellId": 53385},
                  {"id": "crusader-strike", "spellId": 35395}
                ],
                "cleave": [],
                "aoe": []
              }
            }
          ]
        }
    """.trimIndent()
}
