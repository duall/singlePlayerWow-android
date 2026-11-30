package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import java.nio.file.NoSuchFileException
import java.nio.file.StandardCopyOption
import java.util.UUID
import org.json.JSONArray
import org.json.JSONObject

data class SbaRotationKey(val classId: Int, val specialisationIndex: Int) {
    init {
        require(classId in 1..255) { "Class ID must be between 1 and 255" }
        require(specialisationIndex in 0..2) { "Specialisation index must be between 0 and 2" }
    }

    val fileName: String
        get() = "class-$classId/spec-$specialisationIndex.json"
}

data class SbaApplyStatus(
    val revision: String,
    val status: String,
    val detail: String
)

data class SbaConditionParameterMetadata(
    val name: String,
    val dataType: String,
    val required: Boolean,
    val referenceCatalog: String? = null,
    val minimum: Double? = null,
    val maximum: Double? = null
)

data class SbaConditionMetadata(
    val id: String,
    val label: String,
    val description: String,
    val operators: List<String>,
    val supportsSubject: Boolean = false,
    val subjectOptions: List<String> = if (supportsSubject) listOf("self", "currentTarget", "pet") else emptyList(),
    val parameters: List<SbaConditionParameterMetadata> = emptyList()
)

object SbaConditionCatalog {
    val types = listOf(
        SbaConditionMetadata("auraPresent", "Aura present", "Check whether a subject has an aura.", listOf("present", "absent"), true),
        SbaConditionMetadata("auraStacks", "Aura stacks", "Compare the stack count of an aura on a subject.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("auraCharges", "Aura charges", "Compare the charge count of an aura on a subject.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("auraRemaining", "Aura remaining duration", "Compare an aura's remaining duration in milliseconds.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("cooldownRemaining", "Cooldown remaining", "Compare an ability's remaining cooldown in milliseconds.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("isCasting", "Casting", "Check whether a subject is casting a non-melee spell.", listOf("true", "false"), true),
        SbaConditionMetadata("isChanneling", "Channeling", "Check whether a subject is channeling a spell.", listOf("true", "false"), true),
        SbaConditionMetadata("isHostile", "Hostile target", "Check whether the current target is hostile.", listOf("true", "false"), true),
        SbaConditionMetadata("targetInFront", "Target in front", "Check whether the character is facing the current target.", listOf("true", "false"), true),
        SbaConditionMetadata("targetBehind", "Target behind", "Check whether the current target is behind the character.", listOf("true", "false"), true),
        SbaConditionMetadata("isMoving", "Moving", "Check whether a subject is currently moving.", listOf("true", "false"), true),
        SbaConditionMetadata("targetCreatureType", "Target creature type", "Compare the current target's creature type identifier.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("targetDistance", "Target distance", "Compare the current target's distance in yards.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("targetInMeleeRange", "Target in melee range", "Check whether the current target is in melee range.", listOf("true", "false"), true),
        SbaConditionMetadata("itemEquipped", "Item equipped", "Check whether the character has an item equipped by item ID.", listOf("present", "absent")),
        SbaConditionMetadata("itemSetBonus", "Equipment set bonus", "Check whether an equipment set has an active set bonus.", listOf("present", "absent")),
        SbaConditionMetadata("weaponSubclass", "Weapon type", "Compare the equipped main-hand weapon subclass identifier.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("glyphEquipped", "Glyph equipped", "Check whether the character has a glyph equipped.", listOf("present", "absent")),
        SbaConditionMetadata("spellLearned", "Ability learned", "Check whether the character has learned an ability.", listOf("present", "absent")),
        SbaConditionMetadata("lastSuccessfulCast", "Last successful cast", "Check whether the most recently cast ability matches.", listOf("present", "absent")),
        SbaConditionMetadata("timeSinceSuccessfulCast", "Time since successful cast", "Compare time since an ability was last successfully cast in milliseconds.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("combatDuration", "Combat duration", "Compare the time spent in the current combat in milliseconds.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("talentLearned", "Talent learned", "Check whether the character has learned the referenced talent spell.", listOf("present", "absent")),
        SbaConditionMetadata("talentRank", "Talent rank", "Compare the learned rank of a talent in the active specialization.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("healthPercent", "Health percentage", "Compare a subject's health percentage.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("health", "Current health", "Compare a subject's current health points.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("missingHealth", "Missing health", "Compare a subject's missing health points.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("maxHealth", "Maximum health", "Compare a subject's maximum health points.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("resource", "Current resource", "Compare a subject's current power.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("missingResource", "Missing resource", "Compare a subject's missing power points.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("maxResource", "Maximum resource", "Compare a subject's maximum power.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("resourcePercent", "Resource percentage", "Compare a subject's current power percentage.", listOf("==", "!=", ">", ">=", "<", "<="), true),
        SbaConditionMetadata("shapeshiftForm", "Stance or form", "Compare the character's active stance or shapeshift form ID.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("level", "Character level", "Compare the character's level.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("classId", "Character class", "Compare the character's class identifier.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("specialisationIndex", "Specialisation", "Compare the detected dominant talent tree.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("enemyCount", "Enemy count", "Compare the actual number of relevant enemies.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("comboPoints", "Combo points", "Compare the character's current combo points.", listOf("==", "!=", ">", ">=", "<", "<=")),
        SbaConditionMetadata("inCombat", "In combat", "Check whether a subject is in combat.", listOf("true", "false"), true),
        SbaConditionMetadata("targetExists", "Target exists", "Check whether a current target exists in the world.", listOf("true", "false"), true, listOf("currentTarget")),
        SbaConditionMetadata("targetValid", "Target valid", "Check whether a current target is alive and attackable.", listOf("true", "false"), true, listOf("currentTarget")),
        SbaConditionMetadata("petAlive", "Pet alive", "Check whether the character's pet is alive.", listOf("true", "false")),
        SbaConditionMetadata("petPresent", "Pet present", "Check whether the character has an active pet.", listOf("true", "false"))
    ).map { it.copy(parameters = fallbackParameters(it.id)) }
    private val byId = types.associateBy(SbaConditionMetadata::id)
    val ids: Set<String> = byId.keys
    fun get(id: String): SbaConditionMetadata? = byId[id]

    fun load(file: File): List<SbaConditionMetadata>? {
        if (!file.isFile) return null
        require(file.length() in 1..MAX_CATALOG_SIZE.toLong()) { "Server condition catalog has an invalid size" }
        val document = JSONObject(file.readText(Charsets.UTF_8))
        require(document.getInt("schemaVersion") == SERVER_CATALOG_SCHEMA_VERSION) {
            "Server condition catalog uses an unsupported schema version"
        }
        val conditions = document.getJSONArray("conditions")
        require(conditions.length() in 1..MAX_CONDITIONS) { "Server condition catalog has an invalid entry count" }
        val ids = HashSet<String>(conditions.length())
        return List(conditions.length()) { index ->
            val condition = conditions.getJSONObject(index)
            val id = condition.getString("id")
            val label = condition.getString("label")
            val description = condition.getString("description")
            val subjects = condition.getJSONArray("subjects").toStringList()
            val operators = condition.getJSONArray("operators").toStringList()
            val parameters = condition.optJSONArray("parameters")?.let { values ->
                List(values.length()) { parameterIndex ->
                    val parameter = values.getJSONObject(parameterIndex)
                    val dataType = parameter.getString("type")
                    val catalog = parameter.optString("catalog").takeIf(String::isNotBlank)
                    val minimum = parameter.takeIf { it.has("minimum") }?.getDouble("minimum")
                    val maximum = parameter.takeIf { it.has("maximum") }?.getDouble("maximum")
                    require(parameter.getString("name").isNotBlank()) {
                        "Server condition catalog contains an unnamed parameter for $id"
                    }
                    require(dataType in PARAMETER_TYPES) {
                        "Server condition catalog contains an unsupported parameter type for $id"
                    }
                    require(catalog == null || catalog in REFERENCE_CATALOGS) {
                        "Server condition catalog contains an unsupported reference catalog for $id"
                    }
                    require(dataType == "reference" == (catalog != null)) {
                        "Server condition catalog contains inconsistent reference metadata for $id"
                    }
                    require((minimum == null) == (maximum == null) &&
                        (minimum == null || minimum <= maximum!!)) {
                        "Server condition catalog contains an invalid parameter range for $id"
                    }
                    SbaConditionParameterMetadata(
                        parameter.getString("name"),
                        dataType,
                        parameter.getBoolean("required"),
                        catalog,
                        minimum,
                        maximum
                    )
                }.also { parsed ->
                    require(parsed.map(SbaConditionParameterMetadata::name).distinct().size == parsed.size) {
                        "Server condition catalog contains duplicate parameters for $id"
                    }
                }
            } ?: fallbackParameters(id)
            require(id.matches(Regex("""[A-Za-z][A-Za-z0-9]+""")) && ids.add(id)) {
                "Server condition catalog contains an invalid or duplicate condition ID"
            }
            require(label.isNotBlank() && description.isNotBlank() && operators.isNotEmpty()) {
                "Server condition catalog contains incomplete metadata for $id"
            }
            require(subjects.all { it in SUBJECTS } && subjects.distinct().size == subjects.size) {
                "Server condition catalog contains invalid subjects for $id"
            }
            require(operators.distinct().size == operators.size) {
                "Server condition catalog contains duplicate operators for $id"
            }
            SbaConditionMetadata(id, label, description, operators, subjects.isNotEmpty(), subjects, parameters)
        }
    }

    private const val MAX_CATALOG_SIZE = 4 * 1024 * 1024
    private const val MAX_CONDITIONS = 256
    private const val SERVER_CATALOG_SCHEMA_VERSION = 1
    private val SUBJECTS = setOf("self", "currentTarget", "pet")
    private val PARAMETER_TYPES = setOf("integer", "number", "reference")
    private val REFERENCE_CATALOGS = setOf("spells", "talents", "glyphs", "items", "itemSets")

    private fun fallbackParameters(id: String): List<SbaConditionParameterMetadata> {
        val reference = when (id) {
            "auraPresent", "auraStacks", "auraCharges", "auraRemaining", "cooldownRemaining",
            "spellLearned", "lastSuccessfulCast", "timeSinceSuccessfulCast", "talentLearned" ->
                "spellId" to "spells"
            "glyphEquipped" -> "glyphId" to "glyphs"
            "itemEquipped" -> "itemId" to "items"
            "itemSetBonus" -> "itemSetId" to "itemSets"
            "talentRank" -> "talentId" to "talents"
            else -> null
        }
        val parameters = mutableListOf<SbaConditionParameterMetadata>()
        reference?.let { (name, catalog) ->
            parameters += SbaConditionParameterMetadata(name, "reference", true, catalog, 1.0, 4294967295.0)
        }
        val range = when (id) {
            "healthPercent", "resourcePercent" -> 0.0..100.0
            "auraStacks", "auraCharges", "targetCreatureType", "weaponSubclass", "shapeshiftForm" -> 0.0..255.0
            "targetDistance" -> 0.0..100.0
            "talentRank", "comboPoints" -> 0.0..5.0
            "level", "classId" -> 1.0..255.0
            "specialisationIndex" -> 0.0..2.0
            "enemyCount" -> 0.0..4294967295.0
            "health", "missingHealth", "maxHealth", "resource", "missingResource", "maxResource", "auraRemaining", "cooldownRemaining",
            "timeSinceSuccessfulCast", "combatDuration" ->
                0.0..4294967295.0
            else -> null
        }
        if (range != null) {
            val decimal = id in setOf("healthPercent", "resourcePercent", "targetDistance")
            parameters += SbaConditionParameterMetadata(
                "value", if (decimal) "number" else "integer", true,
                minimum = range.start, maximum = range.endInclusive
            )
        }
        return parameters
    }

    private fun JSONArray.toStringList(): List<String> =
        List(length()) { index -> getString(index) }
}

class RealmSbaRotationStore(private val directory: File) {
    private val conditionMetadata by lazy {
        SbaConditionCatalog.load(File(directory, "catalog/conditions.json")) ?: SbaConditionCatalog.types
    }

    fun conditionMetadata(): List<SbaConditionMetadata> = conditionMetadata

    fun availableRotations(): List<SbaRotationKey> {
        val defaults = File(directory, "defaults")
        if (!defaults.isDirectory) return emptyList()
        return defaults.listFiles().orEmpty()
            .filter { it.isDirectory && it.name.matches(Regex("""class-\d+""")) }
            .flatMap { classDir ->
                classDir.listFiles().orEmpty()
                    .mapNotNull { file ->
                        val match = Regex("""spec-(\d+)\.json""").matchEntire(file.name)
                        val classId = classDir.name.removePrefix("class-").toIntOrNull()
                        val specIndex = match?.groupValues?.get(1)?.toIntOrNull()
                        if (file.isFile && classId != null && specIndex != null) {
                            runCatching { SbaRotationKey(classId, specIndex) }.getOrNull()
                        } else null
                    }
            }
            .distinct()
            .sortedWith(compareBy(SbaRotationKey::classId, SbaRotationKey::specialisationIndex))
    }

    fun load(key: SbaRotationKey): String {
        val custom = File(directory, "custom/${key.fileName}")
        val source = if (custom.isFile) custom else File(directory, "defaults/${key.fileName}")
        check(source.isFile) { "No default or custom rotation exists for class ${key.classId}, specialisation ${key.specialisationIndex}" }
        return source.readText(Charsets.UTF_8)
    }

    fun loadWorking(key: SbaRotationKey): String {
        val candidates = listOf(
            File(directory, "pending/${key.fileName}"),
            File(directory, "pending/${key.fileName}.processing"),
            File(directory, "custom/${key.fileName}"),
            File(directory, "defaults/${key.fileName}")
        )
        for (candidate in candidates) {
            try {
                return String(Files.readAllBytes(candidate.toPath()), Charsets.UTF_8)
            } catch (_: NoSuchFileException) {
                // The server can atomically move a pending file while it is being loaded.
            }
        }
        throw IllegalStateException("No pending, default or custom rotation exists for class ${key.classId}, specialisation ${key.specialisationIndex}")
    }

    fun copyRotation(
        sourceKey: SbaRotationKey, sourceText: String, sourceProfileId: String, sourceScenario: String,
        destinationKey: SbaRotationKey, destinationText: String, destinationProfileId: String, destinationScenario: String
    ): String {
        require(sourceKey.classId == destinationKey.classId) { "Rotations can only be copied within the same class" }
        require(sourceScenario in STACK_NAMES && destinationScenario in STACK_NAMES) { "Invalid combat scenario" }
        validate(sourceKey, sourceText)
        validate(destinationKey, destinationText)
        val source = JSONObject(sourceText).getJSONArray("profiles")
        val destination = JSONObject(destinationText)
        fun findProfile(profiles: JSONArray, id: String): JSONObject =
            (0 until profiles.length()).map { profiles.getJSONObject(it) }
                .firstOrNull { it.getString("id") == id }
                ?: throw IllegalArgumentException("Profile $id no longer exists")
        val original = findProfile(source, sourceProfileId).getJSONObject("rotations").getJSONArray(sourceScenario)
        val copied = JSONArray()
        for (i in 0 until original.length()) {
            copied.put(JSONObject(original.getJSONObject(i).toString()).put("id", UUID.randomUUID().toString()))
        }
        findProfile(destination.getJSONArray("profiles"), destinationProfileId)
            .getJSONObject("rotations").put(destinationScenario, copied)
        return destination.toString().also { validate(destinationKey, it) }
    }

    fun restoreFactoryFallback(key: SbaRotationKey, candidate: String): String {
        validate(key, candidate)
        val factoryFile = File(directory, "defaults/${key.fileName}")
        check(factoryFile.isFile) { "Bundled factory rotation is missing for class ${key.classId}, specialisation ${key.specialisationIndex}" }
        val factory = JSONObject(factoryFile.readText(Charsets.UTF_8))
        validate(key, factory.toString())
        val root = JSONObject(candidate)
        val profiles = root.getJSONArray("profiles")
        val current = profiles.getJSONObject(profiles.length() - 1)
        val factoryProfiles = factory.getJSONArray("profiles")
        val fallback = JSONObject(factoryProfiles.getJSONObject(factoryProfiles.length() - 1).toString())
        fallback.put("id", current.getString("id"))
        val usedIds = mutableSetOf<String>()
        for (i in 0 until profiles.length() - 1) {
            val rotations = profiles.getJSONObject(i).getJSONObject("rotations")
            for (name in STACK_NAMES) {
                val entries = rotations.getJSONArray(name)
                for (j in 0 until entries.length()) usedIds.add(entries.getJSONObject(j).getString("id"))
            }
        }
        val rotations = fallback.getJSONObject("rotations")
        for (name in STACK_NAMES) {
            val entries = rotations.getJSONArray(name)
            for (i in 0 until entries.length()) {
                val entry = entries.getJSONObject(i)
                var id = entry.getString("id")
                if (id in usedIds) {
                    do { id = UUID.randomUUID().toString() } while (id in usedIds)
                    entry.put("id", id)
                }
                usedIds.add(id)
            }
        }
        profiles.put(profiles.length() - 1, fallback)
        return root.toString().also { validate(key, it) }
    }

    fun importProfile(key: SbaRotationKey, candidate: String, imported: String): String {
        validate(key, candidate)
        require(imported.length <= MAX_CONFIG_CHARACTERS) { "Rotation configuration exceeds 1 MiB" }
        val source = JSONObject(imported)
        requireProperties(source, setOf("schemaVersion", "revision", "classId", "specialisationIndex", "profiles"), "root")
        for (field in listOf("schemaVersion", "classId", "specialisationIndex")) requireInteger(source, field, "root")
        if (source.has("revision")) require(source.opt("revision") is String && source.getString("revision").length <= 128) {
            "revision must be a string of at most 128 characters"
        }
        require(source.optInt("schemaVersion", -1) == 1) { "Unsupported rotation schemaVersion" }
        require(source.optInt("classId", -1) == key.classId &&
            source.optInt("specialisationIndex", -1) == key.specialisationIndex) {
            "Imported profile does not match the selected class and specialisation"
        }
        val importedProfiles = source.optJSONArray("profiles")
            ?: throw IllegalArgumentException("Imported profile must contain a profiles array")
        require(importedProfiles.length() == 1) { "Select a file containing exactly one profile" }
        val incoming = importedProfiles.getJSONObject(0)
        val root = JSONObject(candidate)
        val profiles = root.getJSONArray("profiles")
        val fallback = incoming.optBoolean("fallback", false)
        val merged = JSONArray()
        for (i in 0 until profiles.length()) {
            val existing = profiles.getJSONObject(i)
            if (i == profiles.length() - 1) {
                if (!fallback) merged.put(incoming)
                merged.put(if (fallback) incoming else existing)
            } else {
                merged.put(existing)
            }
        }
        root.put("profiles", merged)
        return root.toString().also { validate(key, it) }
    }

    fun save(key: SbaRotationKey, candidate: String): String {
        validate(key, candidate)
        val revision = UUID.randomUUID().toString()
        val serialized = JSONObject(candidate).put("revision", revision).toString(2) + "\n"
        val target = File(directory, "custom/${key.fileName}")
        writeAtomically(target, serialized, "persistent SBA profile")
        return revision
    }

    fun submit(key: SbaRotationKey, candidate: String): String {
        validate(key, candidate)
        val revision = UUID.randomUUID().toString()
        val serialized = JSONObject(candidate).put("revision", revision).toString(2) + "\n"
        val target = File(directory, "pending/${key.fileName}")
        writeAtomically(target, serialized, "pending SBA profile")
        return revision
    }

    private fun writeAtomically(target: File, serialized: String, description: String) {
        check(target.parentFile?.isDirectory == true || target.parentFile?.mkdirs() == true) {
            "Could not create $description directory"
        }
        val temporary = File.createTempFile("rotation-", ".tmp", target.parentFile)
        try {
            temporary.outputStream().use { output ->
                output.write(serialized.toByteArray(Charsets.UTF_8))
                output.fd.sync()
            }
            Files.move(
                temporary.toPath(),
                target.toPath(),
                StandardCopyOption.ATOMIC_MOVE,
                StandardCopyOption.REPLACE_EXISTING
            )
        } finally {
            temporary.delete()
        }
    }

    fun restoreDefault(key: SbaRotationKey, waitForServer: Boolean = false): String? {
        if (waitForServer) {
            val revision = UUID.randomUUID().toString()
            val request = File(directory, "pending/${key.fileName}.restore")
            writeAtomically(request, "$revision\n", "default restore request")
            return revision
        }
        val custom = File(directory, "custom/${key.fileName}")
        if (custom.exists()) {
            check(custom.delete()) { "Could not remove custom rotation: $custom" }
        }
        val pending = File(directory, "pending/${key.fileName}")
        if (pending.exists()) {
            check(pending.delete()) { "Could not remove pending rotation: $pending" }
        }
        val processing = File(directory, "pending/${key.fileName}.processing")
        if (processing.exists()) {
            check(processing.delete()) { "Could not remove processing rotation: $processing" }
        }
        return null
    }

    fun applyStatus(key: SbaRotationKey): SbaApplyStatus? {
        val file = File(directory, "status/class-${key.classId}/spec-${key.specialisationIndex}.json")
        if (!file.isFile) return null
        val json = JSONObject(file.readText(Charsets.UTF_8))
        return SbaApplyStatus(
            revision = json.optString("revision"),
            status = json.optString("status"),
            detail = json.optString("detail")
        )
    }

    fun requestDebug(key: SbaRotationKey): String {
        val requestId = UUID.randomUUID().toString()
        val target = File(directory, "debug/requests/class-${key.classId}/spec-${key.specialisationIndex}.request")
        check(target.parentFile?.isDirectory == true || target.parentFile?.mkdirs() == true) {
            "Could not create SBA debugger request directory"
        }
        val temporary = File.createTempFile("debug-request-", ".tmp", target.parentFile)
        try {
            temporary.writeText("$requestId\n", Charsets.UTF_8)
            Files.move(
                temporary.toPath(),
                target.toPath(),
                StandardCopyOption.ATOMIC_MOVE,
                StandardCopyOption.REPLACE_EXISTING
            )
        } finally {
            temporary.delete()
        }
        return requestId
    }

    fun debugReport(key: SbaRotationKey): JSONObject? {
        val report = File(directory, "debug/reports/class-${key.classId}/spec-${key.specialisationIndex}.json")
        if (!report.isFile) return null
        val json = JSONObject(report.readText(Charsets.UTF_8))
        require(json.optInt("classId", -1) == key.classId &&
            json.optInt("specialisationIndex", -1) == key.specialisationIndex) {
            "SBA debugger report does not match the selected class and specialisation"
        }
        return json
    }

    fun validate(key: SbaRotationKey, json: String) {
        require(json.length <= MAX_CONFIG_CHARACTERS) { "Rotation configuration exceeds 1 MiB" }
        val root = JSONObject(json)
        requireProperties(root, setOf("schemaVersion", "revision", "classId", "specialisationIndex", "profiles"), "root")
        for (field in listOf("schemaVersion", "classId", "specialisationIndex")) {
            requireInteger(root, field, "root")
        }
        if (root.has("revision")) require(root.opt("revision") is String && root.getString("revision").length <= 128) {
            "revision must be a string of at most 128 characters"
        }
        require(root.optInt("schemaVersion", -1) == 1) { "Unsupported rotation schemaVersion" }
        require(root.optInt("classId", -1) == key.classId) { "Rotation classId does not match the selected class" }
        require(root.optInt("specialisationIndex", -1) == key.specialisationIndex) {
            "Rotation specialisationIndex does not match the selected specialisation"
        }

        val profiles = root.optJSONArray("profiles")
            ?: throw IllegalArgumentException("profiles must be an array")
        require(profiles.length() > 0) { "At least one profile is required" }
        val profileIds = mutableSetOf<String>()
        val entryIds = mutableSetOf<String>()
        var fallbackCount = 0
        for (profileIndex in 0 until profiles.length()) {
            val profile = profiles.getJSONObject(profileIndex)
            val profilePath = "profiles[$profileIndex]"
            requireProperties(profile, setOf("id", "name", "description", "enabled", "fallback", "activationConditions", "rotations"), profilePath)
            for (field in listOf("id", "name")) require(profile.opt(field) is String) { "$profilePath.$field must be a string" }
            if (profile.has("description")) require(profile.opt("description") is String) { "$profilePath.description must be a string" }
            for (field in listOf("enabled", "fallback")) {
                if (profile.has(field)) require(profile.opt(field) is Boolean) { "$profilePath.$field must be a boolean" }
            }
            if (profile.has("activationConditions")) require(profile.opt("activationConditions") is JSONObject) {
                "$profilePath.activationConditions must be an object"
            }
            val id = identifier(profile.optString("id"), "$profilePath.id")
            require(profileIds.add(id)) { "Duplicate profile ID: $id" }
            require(profile.optString("name").isNotBlank()) { "$profilePath.name must not be empty" }
            require(profile.optBoolean("enabled", true) || profileIndex != profiles.length() - 1 ||
                !profile.optBoolean("fallback", false)) { "The fallback profile must be enabled" }
            val fallback = profile.optBoolean("fallback", false)
            if (fallback) {
                fallbackCount++
                require(profileIndex == profiles.length() - 1) { "The fallback profile must be last" }
                require(unconditional(profile.optJSONObject("activationConditions"))) {
                    "The fallback profile must have unconditional activation"
                }
                require(profile.optBoolean("enabled", true)) { "The fallback profile must be enabled" }
            } else {
                require(!unconditional(profile.optJSONObject("activationConditions"))) {
                    "$profilePath must have activation conditions"
                }
            }

            val rotations = profile.optJSONObject("rotations")
                ?: throw IllegalArgumentException("$profilePath.rotations must be an object")
            requireProperties(rotations, STACK_NAMES.toSet(), "$profilePath.rotations")
            for (stackName in STACK_NAMES) {
                val stack = rotations.optJSONArray(stackName)
                    ?: throw IllegalArgumentException("$profilePath.rotations.$stackName must be an array")
                for (entryIndex in 0 until stack.length()) {
                    val entry = stack.getJSONObject(entryIndex)
                    val entryPath = "$profilePath.rotations.$stackName[$entryIndex]"
                    requireProperties(entry, setOf("id", "spellId", "enabled", "rankSelection", "explicitRank", "target", "conditions"), entryPath)
                    require(entry.opt("id") is String) { "$entryPath.id must be a string" }
                    requireInteger(entry, "spellId", entryPath)
                    if (entry.has("enabled")) require(entry.opt("enabled") is Boolean) { "$entryPath.enabled must be a boolean" }
                    for (field in listOf("rankSelection", "target")) {
                        if (entry.has(field)) require(entry.opt(field) is String) { "$entryPath.$field must be a string" }
                    }
                    if (entry.has("conditions")) require(entry.opt("conditions") is JSONObject) { "$entryPath.conditions must be an object" }
                    if (entry.has("explicitRank")) {
                        requireInteger(entry, "explicitRank", entryPath)
                        require(entry.optString("rankSelection") == "explicit") {
                            "$entryPath.explicitRank requires rankSelection=explicit"
                        }
                    }
                    val entryId = identifier(entry.optString("id"), "$entryPath.id")
                    require(entryIds.add(entryId)) { "Duplicate ability entry ID: $entryId" }
                    require(entry.optInt("spellId", 0) > 0) { "$entryPath.spellId must be greater than zero" }
                    when (entry.optString("rankSelection", "highestLearned")) {
                        "highestLearned" -> Unit
                        "explicit" -> require(entry.optInt("explicitRank", 0) > 0) {
                            "$entryPath.explicitRank must be greater than zero"
                        }
                        else -> throw IllegalArgumentException(
                            "$entryPath.rankSelection must be highestLearned or explicit"
                        )
                    }
                    require(entry.optString("target", "currentTarget") in TARGETS) {
                        "$entryPath.target must be currentTarget, self or pet"
                    }
                    entry.optJSONObject("conditions")?.let { validateCondition(it, "$entryPath.conditions", 0) }
                }
            }
            profile.optJSONObject("activationConditions")
                ?.let { validateCondition(it, "$profilePath.activationConditions", 0) }
        }
        require(fallbackCount == 1) { "Exactly one fallback profile is required" }
    }

    private fun requireProperties(value: JSONObject, allowed: Set<String>, path: String) {
        val unknown = value.keys().asSequence().firstOrNull { it !in allowed }
        require(unknown == null) { "$path.$unknown is not supported" }
    }

    private fun requireInteger(value: JSONObject, field: String, path: String) {
        val number = value.opt(field) as? Number
        val numeric = number?.toDouble()
        require(numeric != null && numeric.isFinite() && numeric >= 0 &&
            numeric <= Int.MAX_VALUE && numeric % 1.0 == 0.0) {
            "$path.$field must be a non-negative integer"
        }
    }

    private fun validateCondition(condition: JSONObject, path: String, depth: Int) {
        require(depth <= MAX_CONDITION_DEPTH) { "$path exceeds maximum condition nesting depth" }
        if (condition.has("rules")) {
            requireProperties(condition, setOf("operator", "rules"), path)
            val operator = condition.optString("operator")
            require(operator == "AND" || operator == "OR") { "$path.operator must be AND or OR" }
            val rules = condition.optJSONArray("rules")
                ?: throw IllegalArgumentException("$path.rules must be an array")
            require(rules.length() > 0 || depth == 0) { "$path.rules cannot be empty in a nested group" }
            for (index in 0 until rules.length()) {
                validateCondition(rules.getJSONObject(index), "$path.rules[$index]", depth + 1)
            }
            return
        }

        val type = condition.optString("type")
        val metadata = conditionMetadata.firstOrNull { it.id == type }
            ?: throw IllegalArgumentException("$path has unsupported condition type: $type")
        val subject = condition.optString("subject", "self")
        if (metadata.subjectOptions.isEmpty()) {
            require(!condition.has("subject")) { "$path.subject is not supported for $type" }
        } else {
            if (condition.has("subject")) {
                require(subject in metadata.subjectOptions) { "$path.subject is not supported for $type" }
            }
        }
        if (condition.has("operator")) {
            require(condition.getString("operator") in metadata.operators) {
                "$path.operator is not supported for $type"
            }
        }
        if (type == "isHostile" || type == "targetCreatureType" || type == "targetInFront" ||
            type == "targetBehind" || type == "targetExists" || type == "targetValid") require(subject == "currentTarget") {
            "$path.subject must be currentTarget"
        }
        if (type == "targetDistance" || type == "targetInMeleeRange") require(subject == "currentTarget") {
            "$path.subject must be currentTarget"
        }
        if (type == "itemEquipped") {
            require(condition.optInt("itemId", 0) > 0) { "$path.itemId must be greater than zero" }
            require(condition.optString("operator", "present") in PRESENCE_OPERATORS) {
                "$path.operator must be present or absent"
            }
        }
        if (type == "itemSetBonus") {
            require(condition.optInt("itemSetId", 0) > 0) { "$path.itemSetId must be greater than zero" }
            require(condition.optString("operator", "present") in PRESENCE_OPERATORS) {
                "$path.operator must be present or absent"
            }
        }
        if (type == "glyphEquipped") {
            require(condition.optInt("glyphId", 0) > 0) { "$path.glyphId must be greater than zero" }
            require(condition.optString("operator", "present") in PRESENCE_OPERATORS) {
                "$path.operator must be present or absent"
            }
        }
        if (type == "inCombat" || type == "isCasting" || type == "isChanneling" || type == "isHostile" || type == "isMoving" ||
            type == "targetInMeleeRange" || type == "targetInFront" || type == "targetBehind" ||
            type == "targetExists" || type == "targetValid" || type == "petAlive" || type == "petPresent") {
            require(condition.optString("operator") in setOf("true", "false")) {
                "$path.operator must be true or false"
            }
        }
        if (type == "auraPresent" || type == "spellLearned" || type == "lastSuccessfulCast" || type == "talentLearned") {
            require(condition.optInt("spellId", 0) > 0) { "$path.spellId must be greater than zero" }
            require(condition.optString("operator", "present") in PRESENCE_OPERATORS) {
                "$path.operator must be present or absent"
            }
        }
        if (type == "talentRank") {
            require(condition.optInt("talentId", 0) > 0) { "$path.talentId must be greater than zero" }
        }
        if (type in setOf("auraStacks", "auraCharges", "auraRemaining", "cooldownRemaining", "timeSinceSuccessfulCast")) {
            require(condition.optInt("spellId", 0) > 0) { "$path.spellId must be greater than zero" }
        }
        if (type in setOf(
                "healthPercent", "health", "missingHealth", "maxHealth", "resource", "missingResource", "maxResource", "resourcePercent",
                "auraStacks", "auraCharges", "auraRemaining",
                "targetCreatureType", "targetDistance",
                "cooldownRemaining", "timeSinceSuccessfulCast", "combatDuration", "talentRank", "weaponSubclass", "shapeshiftForm", "level",
                "classId", "specialisationIndex", "enemyCount"
            )) {
            require(condition.optString("operator") in NUMERIC_OPERATORS) {
                "$path.operator is not a numeric comparison"
            }
            val number = condition.optDouble("value", Double.NaN)
            require(number.isFinite()) { "$path.value must be finite" }
            if (type == "healthPercent") require(number in 0.0..100.0) {
                "$path.value must be between 0 and 100"
            }
            if (type == "resourcePercent") require(number in 0.0..100.0) {
                "$path.value must be between 0 and 100"
            }
            if (type == "auraStacks" || type == "auraCharges") require(number in 0.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be a stack or charge count between 0 and 255"
            }
            if (type == "talentRank") require(number in 0.0..5.0 && number % 1.0 == 0.0) {
                "$path.value must be an integer talent rank between 0 and 5"
            }
            if (type == "targetCreatureType") require(number in 0.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be a creature type ID between 0 and 255"
            }
            if (type == "weaponSubclass") require(number in 0.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be a weapon subclass ID between 0 and 255"
            }
            if (type == "targetDistance") require(number in 0.0..100.0) {
                "$path.value must be between 0 and 100 yards"
            }
            if (type == "auraRemaining" || type == "cooldownRemaining" || type == "timeSinceSuccessfulCast" ||
                type == "combatDuration") require(number in 0.0..4294967295.0) {
                "$path.value must be a non-negative duration in milliseconds"
            }
            if (type == "health" || type == "missingHealth" || type == "maxHealth" ||
                type == "resource" || type == "missingResource" || type == "maxResource" ||
                type == "auraRemaining" || type == "cooldownRemaining" || type == "timeSinceSuccessfulCast" ||
                type == "combatDuration") require(
                number in 0.0..4294967295.0 && number % 1.0 == 0.0
            ) {
                "$path.value must be a non-negative integer value"
            }
            if (type == "level") require(number in 1.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be an integer between 1 and 255"
            }
            if (type == "classId") require(number in 1.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be a class ID between 1 and 255"
            }
            if (type == "shapeshiftForm") require(number in 0.0..255.0 && number % 1.0 == 0.0) {
                "$path.value must be a stance or form ID between 0 and 255"
            }
            if (type == "specialisationIndex") require(number in 0.0..2.0 && number % 1.0 == 0.0) {
                "$path.value must be a specialisation index between 0 and 2"
            }
            if (type == "enemyCount") require(number in 0.0..4294967295.0 && number % 1.0 == 0.0) {
                "$path.value must be a non-negative integer enemy count"
            }
        }

        val allowedProperties = setOf("type", "subject", "operator") +
            metadata.parameters.map(SbaConditionParameterMetadata::name)
        val unknownProperty = condition.keys().asSequence().firstOrNull { it !in allowedProperties }
        require(unknownProperty == null) { "$path.$unknownProperty is not supported for $type" }
        for (parameter in metadata.parameters) {
            if (!condition.has(parameter.name)) {
                require(!parameter.required) { "$path.${parameter.name} is required for $type" }
                continue
            }
            val rawValue = condition.get(parameter.name)
            require(rawValue is Number) { "$path.${parameter.name} must be a ${parameter.dataType}" }
            val number = rawValue.toDouble()
            require(number.isFinite()) { "$path.${parameter.name} must be finite" }
            if (parameter.dataType == "integer" || parameter.dataType == "reference") {
                require(number % 1.0 == 0.0) { "$path.${parameter.name} must be an integer" }
            }
            parameter.minimum?.let { minimum ->
                require(number >= minimum) { "$path.${parameter.name} must be at least $minimum" }
            }
            parameter.maximum?.let { maximum ->
                require(number <= maximum) { "$path.${parameter.name} must be at most $maximum" }
            }
        }
    }

    private fun unconditional(condition: JSONObject?): Boolean {
        if (condition == null) return true
        return condition.optJSONArray("rules")?.length() == 0
    }

    private fun identifier(value: String, path: String): String {
        require(value.matches(Regex("""[A-Za-z0-9_.-]{1,64}"""))) {
            "$path must be an identifier of at most 64 ASCII characters"
        }
        return value
    }

    companion object {
        private const val MAX_CONFIG_CHARACTERS = 1024 * 1024
        private const val MAX_CONDITION_DEPTH = 32
        private val STACK_NAMES = listOf("singleTarget", "cleave", "aoe")
        private val TARGETS = setOf("currentTarget", "self", "pet")
        private val SUBJECTS = setOf("self", "currentTarget", "pet")
        private val PRESENCE_OPERATORS = setOf("present", "absent")
        private val NUMERIC_OPERATORS = setOf("==", "!=", ">", ">=", "<", "<=")
    }
}
