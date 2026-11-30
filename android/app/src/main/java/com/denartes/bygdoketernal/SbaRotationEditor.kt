package com.denartes.bygdoketernal

import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.gestures.detectDragGesturesAfterLongPress
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import com.denartes.bygdoketernal.realm.ComponentStatus
import com.denartes.bygdoketernal.realm.RealmPaths
import com.denartes.bygdoketernal.realm.RealmRuntime
import com.denartes.bygdoketernal.realm.RealmSbaRotationStore
import com.denartes.bygdoketernal.realm.RealmSbaReferenceCatalog
import com.denartes.bygdoketernal.realm.RealmSbaIconPack
import com.denartes.bygdoketernal.realm.RealmSbaSpellCatalog
import com.denartes.bygdoketernal.realm.SbaConditionCatalog
import com.denartes.bygdoketernal.realm.SbaConditionMetadata
import com.denartes.bygdoketernal.realm.SbaReferenceCatalogEntry
import com.denartes.bygdoketernal.realm.SbaReferenceKind
import com.denartes.bygdoketernal.realm.SbaRotationKey
import com.denartes.bygdoketernal.realm.SbaSpellCatalogEntry
import com.denartes.bygdoketernal.realm.sbaJudgementEffectHint
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction
import java.util.UUID
import kotlin.math.roundToInt
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject

private val scenarios = listOf("singleTarget", "cleave", "aoe")
private data class IconPackState(val pack: RealmSbaIconPack, val version: Int)
private val LocalIconPack = staticCompositionLocalOf<IconPackState?> { null }
private val classNames = listOf(
    1 to "Warrior", 2 to "Paladin", 3 to "Hunter", 4 to "Rogue", 5 to "Priest",
    6 to "Death Knight", 7 to "Shaman", 8 to "Mage", 9 to "Warlock", 11 to "Druid"
)
private val specializationNames = mapOf(
    1 to listOf("Arms", "Fury", "Protection"),
    2 to listOf("Holy", "Protection", "Retribution"),
    3 to listOf("Beast Mastery", "Marksmanship", "Survival"),
    4 to listOf("Assassination", "Combat", "Subtlety"),
    5 to listOf("Discipline", "Holy", "Shadow"),
    6 to listOf("Blood", "Frost", "Unholy"),
    7 to listOf("Elemental", "Enhancement", "Restoration"),
    8 to listOf("Arcane", "Fire", "Frost"),
    9 to listOf("Affliction", "Demonology", "Destruction"),
    11 to listOf("Balance", "Feral", "Restoration")
)
private val creatureTypeNames = listOf(
    1 to "Beast", 2 to "Dragonkin", 3 to "Demon", 4 to "Elemental", 5 to "Giant",
    6 to "Undead", 7 to "Humanoid", 8 to "Critter", 9 to "Mechanical",
    10 to "Not specified", 11 to "Totem", 12 to "Non-combat pet", 13 to "Gas cloud"
)
private val spellFamilyFilters = listOf(
    "Any class" to null,
    "Generic" to 0,
    "Mage" to 3,
    "Warrior" to 4,
    "Warlock" to 5,
    "Priest" to 6,
    "Druid" to 7,
    "Rogue" to 8,
    "Hunter" to 9,
    "Paladin" to 10,
    "Shaman" to 11,
    "Death Knight" to 15
)
private fun spellFamilyIdForClass(classId: Int): Int? = when (classId) {
    1 -> 4
    2 -> 10
    3 -> 9
    4 -> 8
    5 -> 6
    6 -> 15
    7 -> 11
    8 -> 3
    9 -> 5
    11 -> 7
    else -> null
}

private val spellPowerFilters = listOf(
    "Any power type" to null,
    "Mana" to 0,
    "Rage" to 1,
    "Focus" to 2,
    "Energy" to 3,
    "Happiness" to 4,
    "Runes" to 5,
    "Runic power" to 6
)
private val spellCooldownFilters = listOf(
    "Any cooldown" to null,
    "Has cooldown" to true,
    "No cooldown" to false
)

private fun conditionSummary(
    condition: JSONObject?,
    metadata: List<SbaConditionMetadata>,
    spellNames: Map<Int, String>
): String {
    if (condition == null) return "Always"
    val rules = condition.optJSONArray("rules")
    if (rules != null) {
        if (rules.length() == 0) return "Always"
        val operator = condition.optString("operator", "AND")
        val children = rules.objects().map { conditionSummary(it, metadata, spellNames) }
        return children.joinToString(" $operator ", "(", ")")
    }

    val type = condition.optString("type")
    val conditionMetadata = metadata.firstOrNull { it.id == type }
    val label = conditionMetadata?.label ?: type
    val subject = condition.optString("subject")
        .takeIf { conditionMetadata?.supportsSubject == true }
        ?.let { " ($it)" }.orEmpty()
    val operator = condition.optString("operator")
    val arguments = conditionMetadata?.parameters.orEmpty().mapNotNull { parameter ->
        if (!condition.has(parameter.name)) return@mapNotNull null
        val value = condition.optInt(parameter.name, Int.MIN_VALUE)
        val formatted = if (parameter.dataType == "reference") {
            spellNames[value] ?: "$value"
        } else {
            condition.optString(parameter.name)
        }
        formatted
    }
    val comparison = if (operator.isBlank()) "" else " $operator"
    val values = if (arguments.isEmpty()) "" else " ${arguments.joinToString(", ")}"
    return "$label$subject$comparison$values"
}

private fun scenarioLabel(value: String) = when (value) {
    "singleTarget" -> "Single target"
    "cleave" -> "Cleave"
    else -> "AoE"
}
private fun debugResultLabel(value: String) = when (value) {
    "selected" -> "Selected"
    "disabled" -> "Disabled"
    "notLearned" -> "Not learned"
    "onCooldown" -> "On cooldown"
    "previewOnCooldown" -> "Recommended while on cooldown; casting remains unavailable"
    "previewNoTarget" -> "Preview only; target and cast eligibility not checked"
    "previewNoTargetOnCooldown" -> "Preview only; on cooldown, target and cast eligibility not checked"
    "invalidTarget" -> "Invalid target"
    "conditionNotMet" -> "Condition not met"
    "spellIneligible" -> "Rejected by normal spell eligibility"
    "insufficientResources" -> "Insufficient resources"
    "outOfRange" -> "Out of range"
    "lineOfSight" -> "Line of sight blocked"
    "movementRestricted" -> "Cannot cast while moving"
    "targetNotInFront" -> "Target not in front"
    "targetNotBehind" -> "Target not behind"
    "casting" -> "Another spell is in progress"
    "higherPrioritySelected" -> "Not evaluated: a higher-priority ability was selected"
    "conditionsNotMet" -> "Activation conditions not met"
    "notEvaluatedAfterSelection" -> "Not evaluated: an earlier profile matched"
    else -> value
}
private fun newId() = UUID.randomUUID().toString()
private fun emptyGroup() = JSONObject().put("operator", "AND").put("rules", JSONArray())
private fun defaultRule() = JSONObject().put("type", "level").put("operator", ">=").put("value", 1)
private fun defaultActivation() = emptyGroup().put("rules", JSONArray().put(defaultRule()))
private fun copyObject(value: JSONObject) = JSONObject(value.toString())
private fun JSONArray.objects() = (0 until length()).map { getJSONObject(it) }
private fun arrayOfObjects(values: List<JSONObject>) = JSONArray().also { a -> values.forEach { a.put(it) } }
private fun InputStream.readRotationJson(): String {
    val output = ByteArrayOutputStream()
    val buffer = ByteArray(8192)
    var total = 0
    while (true) {
        val count = read(buffer)
        if (count < 0) break
        total += count
        require(total <= 1024 * 1024) { "Rotation file exceeds 1 MiB" }
        output.write(buffer, 0, count)
    }
    return Charsets.UTF_8.newDecoder()
        .onMalformedInput(CodingErrorAction.REPORT)
        .onUnmappableCharacter(CodingErrorAction.REPORT)
        .decode(ByteBuffer.wrap(output.toByteArray()))
        .toString()
}

@Composable
fun SbaRotationEditor(onEditingChanged: (Boolean) -> Unit, onBack: () -> Unit, modifier: Modifier = Modifier) {
    val context = LocalContext.current.applicationContext
    val paths = remember(context) { RealmPaths(context) }
    val store = remember(paths) { RealmSbaRotationStore(paths.sbaRotationDir) }
    val iconPack = remember(paths) { RealmSbaIconPack(File(paths.sbaRotationDir, "spell-icons.zip")) }
    var iconPackVersion by remember { mutableIntStateOf(0) }
    val catalog = remember(paths) {
        RealmSbaSpellCatalog(
            File(paths.clientDataDir, "dbc/Spell.dbc"),
            File(paths.sbaRotationDir, "catalog/spells.json"),
            File(paths.sqlDir, "data/sql/base/db_world/spell_ranks.sql"),
            File(paths.sqlDir, "data/sql/base/db_world/playercreateinfo_skills.sql")
        )
    }
    val referenceCatalog = remember(paths) {
        RealmSbaReferenceCatalog(File(paths.sbaRotationDir, "catalog/references.json"))
    }
    val server by RealmRuntime.state.collectAsState()
    val scope = rememberCoroutineScope()
    var keys by remember { mutableStateOf<List<SbaRotationKey>>(emptyList()) }
    var conditionMetadata by remember { mutableStateOf(SbaConditionCatalog.types) }
    var keyText by rememberSaveable { mutableStateOf("") }
    var draft by rememberSaveable { mutableStateOf("") }
    var baseline by rememberSaveable { mutableStateOf("") }
    var profileIndex by rememberSaveable { mutableStateOf(0) }
    var scenario by rememberSaveable { mutableStateOf("singleTarget") }
    var undoHistory by remember { mutableStateOf<List<String>>(emptyList()) }
    var redoHistory by remember { mutableStateOf<List<String>>(emptyList()) }
    var working by remember { mutableStateOf(false) }
    var notice by remember { mutableStateOf<String?>(null) }
    var draftValidationError by remember { mutableStateOf<String?>(null) }
    var error by remember { mutableStateOf(false) }
    var confirm by remember { mutableStateOf<String?>(null) }
    var nextKey by remember { mutableStateOf<SbaRotationKey?>(null) }
    var searchOpen by remember { mutableStateOf(false) }
    var editorPage by rememberSaveable { mutableStateOf("rotation") }
    var editingEntryId by rememberSaveable { mutableStateOf<String?>(null) }
    var menuOpen by remember { mutableStateOf(false) }
    var copySourceProfile by rememberSaveable { mutableStateOf("") }
    var copySourceKeyText by rememberSaveable { mutableStateOf("") }
    var copySourceDocument by remember { mutableStateOf<String?>(null) }
    var copyDestinationProfile by rememberSaveable { mutableStateOf("") }
    var copySourceScenario by rememberSaveable { mutableStateOf("") }
    var copyDestinationScenario by rememberSaveable { mutableStateOf("") }
    var confirmCopy by remember { mutableStateOf(false) }
    var pendingImport by remember { mutableStateOf<String?>(null) }
    var pendingImportDescription by remember { mutableStateOf("") }
    var importSingleProfile by remember { mutableStateOf(false) }
    var exportSingleProfile by remember { mutableStateOf(false) }
    var spellNames by remember { mutableStateOf<Map<Int, String>>(emptyMap()) }
    var spellCatalogError by remember { mutableStateOf<String?>(null) }
    var debugReport by remember { mutableStateOf<JSONObject?>(null) }
    val dirty = draft != baseline
    val selectedKey = keys.firstOrNull { "${it.classId}:${it.specialisationIndex}" == keyText }

    val iconImportLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            working = true
            scope.launch {
                try {
                    val count = withContext(Dispatchers.IO) {
                        context.contentResolver.openInputStream(uri)?.use { iconPack.import(it) }
                            ?: throw IllegalArgumentException("Could not open the icon pack")
                    }
                    iconPackVersion++
                    error = false
                    notice = "Imported $count spell icons."
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    error = true
                    notice = "Could not import icon pack: ${e.message}"
                } finally {
                    working = false
                }
            }
        }
    }

    val importLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        val key = selectedKey
        if (uri != null && key != null) {
            working = true
            scope.launch {
                try {
                    val imported = withContext(Dispatchers.IO) {
                        val text = context.contentResolver.openInputStream(uri)?.use {
                            it.readRotationJson()
                        } ?: throw IllegalArgumentException("Could not open the selected rotation file")
                        if (importSingleProfile) store.importProfile(key, draft, text)
                        else {
                            store.validate(key, text)
                            JSONObject(text).toString()
                        }
                    }
                    pendingImportDescription = if (importSingleProfile)
                        "Import this profile into the draft? An imported Default replaces the current Default. Custom profile and ability IDs must be unique."
                    else "Importing replaces all profiles in the current draft. The active server configuration is unchanged until Save & Apply succeeds."
                    pendingImport = imported
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    error = true
                    notice = "Could not import rotation: ${e.message}"
                } finally {
                    working = false
                }
            }
        }
    }
    val exportLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument("application/json")
    ) { uri ->
        val text = if (exportSingleProfile && draft.isNotEmpty()) {
            val root = JSONObject(draft)
            val profiles = root.getJSONArray("profiles")
            root.put("profiles", JSONArray().put(profiles.getJSONObject(profileIndex.coerceIn(0, profiles.length() - 1))))
            root.toString()
        } else draft
        if (uri != null && text.isNotEmpty()) {
            working = true
            scope.launch {
                try {
                    withContext(Dispatchers.IO) {
                        context.contentResolver.openOutputStream(uri)?.use {
                            it.write((JSONObject(text).toString(2) + "\n").toByteArray(Charsets.UTF_8))
                        } ?: throw IllegalArgumentException("Could not create the selected export file")
                    }
                    error = false
                    notice = "Exported rotation JSON."
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    error = true
                    notice = "Could not export rotation: ${e.message}"
                } finally {
                    working = false
                }
            }
        }
    }

    LaunchedEffect(dirty) { onEditingChanged(dirty) }
    LaunchedEffect(store) {
        try {
            conditionMetadata = withContext(Dispatchers.IO) { store.conditionMetadata() }
        } catch (e: Exception) {
            conditionMetadata = SbaConditionCatalog.types
            error = true
            notice = "Could not load the server condition catalog: ${e.message}"
        }
        try {
            keys = withContext(Dispatchers.IO) { store.availableRotations() }
            if (keys.isEmpty()) notice = "No rotation defaults are available. Start the realm setup first."
        } catch (e: Exception) {
            error = true
            notice = "Could not list rotations: ${e.message}"
        }
    }
    LaunchedEffect(draft, selectedKey) {
        val key = selectedKey
        if (draft.isBlank() || key == null) {
            draftValidationError = null
        } else {
            delay(300)
            draftValidationError = try {
                withContext(Dispatchers.IO) { store.validate(key, draft) }
                null
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                e.message ?: "Rotation draft is invalid"
            }
        }
    }
    LaunchedEffect(draft, conditionMetadata) {
        if (draft.isNotEmpty()) {
            delay(300)
            val ids = runCatching {
                JSONObject(draft).getJSONArray("profiles").objects().flatMap { profile ->
                    val rotations = profile.getJSONObject("rotations")
                    val abilityIds = scenarios.flatMap { name ->
                        rotations.getJSONArray(name).objects().map { it.optInt("spellId") } +
                            rotations.getJSONArray(name).objects().map { it.optInt("explicitRank") }
                    }
                    val conditionIds = buildList {
                        fun collect(condition: JSONObject?) {
                            if (condition == null) return
                            val rules = condition.optJSONArray("rules")
                            if (rules != null) {
                                rules.objects().forEach(::collect)
                            } else {
                                conditionMetadata.firstOrNull { it.id == condition.optString("type") }
                                    ?.parameters
                                    ?.filter { it.dataType == "reference" && it.referenceCatalog == "spells" }
                                    ?.forEach { parameter ->
                                        add(condition.optInt(parameter.name))
                                    }
                            }
                        }
                        collect(profile.optJSONObject("activationConditions"))
                        scenarios.flatMap { name -> rotations.getJSONArray(name).objects() }
                            .forEach { collect(it.optJSONObject("conditions")) }
                    }
                    abilityIds + conditionIds
                }.filter { it > 0 && it !in spellNames }.distinct()
            }.getOrDefault(emptyList())
            if (ids.isNotEmpty()) {
                try {
                    val found = withContext(Dispatchers.IO) {
                        ids.mapNotNull { id -> catalog.findById(id)?.let { id to it.displayName } }.toMap()
                    }
                    spellNames = spellNames + found
                    spellCatalogError = null
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    spellCatalogError = "Ability names unavailable: ${e.message ?: "could not read spell catalog"}"
                }
            }
        }
    }

    fun load(key: SbaRotationKey) {
        working = true
        scope.launch {
            try {
                val text = withContext(Dispatchers.IO) { store.loadWorking(key) }
                val normalized = JSONObject(text).toString()
                keyText = "${key.classId}:${key.specialisationIndex}"
                draft = normalized
                baseline = normalized
                profileIndex = 0
                undoHistory = emptyList()
                redoHistory = emptyList()
                editingEntryId = null
                editorPage = "rotation"
                copySourceKeyText = ""
                copySourceDocument = null
                copySourceProfile = ""
                copyDestinationProfile = ""
                error = false
                notice = null
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                error = true
                notice = "Could not load rotation: ${e.message}"
            } finally { working = false }
        }
    }
    fun edit(block: (JSONObject) -> Unit) {
        val root = JSONObject(draft)
        block(root)
        undoHistory = (undoHistory + draft).takeLast(50)
        redoHistory = emptyList()
        draft = root.toString()
    }
    fun undo() {
        val previous = undoHistory.lastOrNull() ?: return
        redoHistory = redoHistory + draft
        undoHistory = undoHistory.dropLast(1)
        draft = previous
        editingEntryId = null
    }
    fun redo() {
        val next = redoHistory.lastOrNull() ?: return
        undoHistory = (undoHistory + draft).takeLast(50)
        redoHistory = redoHistory.dropLast(1)
        draft = next
        editingEntryId = null
    }
    fun exit() {
        if (dirty) confirm = "back" else { onEditingChanged(false); onBack() }
    }
    BackHandler {
        if (!working) {
            if (editingEntryId != null) editingEntryId = null
            else if (editorPage != "rotation") editorPage = "rotation"
            else exit()
        }
    }

    pendingImport?.let { imported ->
        AlertDialog(
            onDismissRequest = { pendingImport = null },
            title = { Text("Import rotation?") },
            text = { Text(pendingImportDescription) },
            confirmButton = {
                TextButton(onClick = {
                    undoHistory = (undoHistory + draft).takeLast(50)
                    redoHistory = emptyList()
                    draft = imported
                    profileIndex = 0
                    editingEntryId = null
                    pendingImport = null
                    error = false
                    notice = "Imported and validated. Save & Apply to submit this draft."
                }) { Text("Import into draft") }
            },
            dismissButton = { TextButton(onClick = { pendingImport = null }) { Text("Cancel") } }
        )
    }

    if (confirm != null) {
        val action = confirm
        AlertDialog(
            onDismissRequest = { confirm = null },
            title = { Text(if (action == "restore") "Restore defaults?" else "Discard unsaved changes?") },
            text = { Text(if (action == "restore") "Replace only the Default profile with the bundled factory rotation. Custom profiles and their conditions will be kept. Save & Apply to submit the restored draft." else "Your rotation draft will be lost.") },
            confirmButton = {
                TextButton(onClick = {
                    confirm = null
                    when (action) {
                        "back" -> { onEditingChanged(false); onBack() }
                        "select" -> nextKey?.let { load(it) }
                        "restore" -> selectedKey?.let { key ->
                            try {
                                val restored = store.restoreFactoryFallback(key, draft)
                                undoHistory = (undoHistory + draft).takeLast(50)
                                redoHistory = emptyList()
                                draft = restored
                                error = false
                                notice = "Factory Default restored in the draft; Save & Apply to submit it."
                            } catch (e: Exception) {
                                error = true
                                notice = "Could not restore Default: ${e.message}"
                            }
                        }
                    }
                }) { Text("Confirm") }
            },
            dismissButton = { TextButton(onClick = { confirm = null }) { Text("Cancel") } }
        )
    }

    CompositionLocalProvider(LocalIconPack provides IconPackState(iconPack, iconPackVersion)) {
    Column(modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(if (editingEntryId == null) "SBA rotation editor" else "Ability configuration",
            style = MaterialTheme.typography.titleLarge)
        if (editingEntryId == null) Text("Profiles are evaluated in order; the enabled, unconditional fallback is always last.", style = MaterialTheme.typography.bodySmall)
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(enabled = !working, onClick = {
                if (editingEntryId != null) editingEntryId = null else exit()
            }) { Text("Back") }
            TextButton(enabled = !working && undoHistory.isNotEmpty(), onClick = ::undo) { Text("Undo") }
            TextButton(enabled = !working && redoHistory.isNotEmpty(), onClick = ::redo) { Text("Redo") }
            if (dirty) Text("Unsaved draft", color = MaterialTheme.colorScheme.primary)
        }
        if (editingEntryId == null) Row(Modifier.fillMaxWidth()) {
            val availableClasses = classNames.filter { (id, _) -> keys.any { it.classId == id } }
            Choice("Class", selectedKey?.let { key -> classNames.firstOrNull { it.first == key.classId }?.second }
                ?: "Select", availableClasses.map { it.second }, !working, Modifier.weight(1f)) { index ->
                val classId = availableClasses[index].first
                val target = keys.firstOrNull { it.classId == classId && it.specialisationIndex == 0 }
                    ?: keys.first { it.classId == classId }
                if (target.classId != selectedKey?.classId) {
                    if (dirty) { nextKey = target; confirm = "select" } else load(target)
                }
            }
            val specs = keys.filter { it.classId == selectedKey?.classId }
            Choice("Specialisation", selectedKey?.let { specializationNames[it.classId]?.getOrNull(it.specialisationIndex) }
                ?: "Select class", specs.map { specializationNames[it.classId]?.getOrNull(it.specialisationIndex) ?: "Spec ${it.specialisationIndex}" },
                !working, Modifier.weight(1f)) { index ->
                val target = specs[index]
                if (target != selectedKey) {
                    if (dirty) { nextKey = target; confirm = "select" } else load(target)
                }
            }
        }
        notice?.let { Text(it, color = if (error) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.primary) }
        spellCatalogError?.let { Text(it, color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall) }
        if (dirty) {
            draftValidationError?.let {
                Text("Draft validation: $it", color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
            } ?: Text("Draft passes local validation; the server will also validate authoritative game data.", style = MaterialTheme.typography.bodySmall)
        }
        if (working) Text("Working…")
        val key = selectedKey
        if (key != null && draft.isNotEmpty()) {
            val root = remember(draft) { JSONObject(draft) }
            val profiles = root.getJSONArray("profiles").objects()
            val index = profileIndex.coerceIn(0, profiles.lastIndex)
            val profile = profiles[index]
            val fallback = profile.optBoolean("fallback", false)
            val configuredRotations = profile.getJSONObject("rotations")
            val hasAbilities = scenarios.any { configuredRotations.getJSONArray(it).length() > 0 }
            fun editProfile(block: (JSONObject) -> Unit) = edit { block(it.getJSONArray("profiles").getJSONObject(index)) }
            val stableServer = server.canEditMods || server.isRunning
            fun saveDraft() {
                    val candidate = draft
                    val running = server.isRunning
                    working = true
                    error = false
                    notice = null
                    scope.launch {
                        try {
                            val revision = withContext(Dispatchers.IO) {
                                store.validate(key, candidate)
                                store.submit(key, candidate)
                            }
                            if (running) {
                                var status = withContext(Dispatchers.IO) { store.applyStatus(key) }
                                var attempts = 0
                                while (status?.revision != revision && attempts++ < 30) {
                                    delay(500)
                                    status = withContext(Dispatchers.IO) { store.applyStatus(key) }
                                }
                                when {
                                    status?.revision != revision -> {
                                        error = true
                                        notice = "Saved revision $revision, but the server did not acknowledge it in time. Draft retained."
                                    }
                                    status.status == "applied" -> {
                                        baseline = candidate
                                        notice = "Applied revision $revision."
                                    }
                                    else -> {
                                        error = true
                                        notice = "Server ${status.status}: ${status.detail}. Draft retained."
                                    }
                                }
                            } else {
                                baseline = candidate
                                    notice = "Saved revision $revision for server validation. The running server will check it during its background scan after startup."
                            }
                        } catch (e: CancellationException) {
                            throw e
                        } catch (e: Exception) {
                            error = true
                            notice = "Could not save rotation: ${e.message}"
                        } finally { working = false }
                    }
            }
            fun createProfile() {
                edit { json ->
                    val list = json.getJSONArray("profiles").objects().toMutableList()
                    val created = JSONObject().put("id", newId()).put("name", "New profile").put("enabled", true)
                        .put("fallback", false).put("activationConditions", defaultActivation())
                        .put("rotations", JSONObject().also { r -> scenarios.forEach { r.put(it, JSONArray()) } })
                    list.add(list.lastIndex, created)
                    json.put("profiles", arrayOfObjects(list))
                    profileIndex = list.lastIndex - 1
                }
                editorPage = "profiles"
            }
            fun duplicateProfile() {
                edit { json ->
                    val list = json.getJSONArray("profiles").objects().toMutableList()
                    val duplicate = copyObject(list[index]).put("id", newId())
                        .put("name", "${if (fallback) "Default" else profile.optString("name")} copy")
                        .put("fallback", false)
                    if (fallback) duplicate.put("activationConditions", defaultActivation())
                    val rotations = duplicate.getJSONObject("rotations")
                    scenarios.forEach { name -> rotations.getJSONArray(name).objects().forEach { it.put("id", newId()) } }
                    list.add(list.lastIndex, duplicate)
                    json.put("profiles", arrayOfObjects(list))
                    profileIndex = list.lastIndex - 1
                }
                editorPage = "profiles"
            }
            if (!stableServer) Text("Wait for the server to finish starting or stopping before saving.")
            if (editingEntryId == null) Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Choice("Profile", if (fallback) "Default" else profile.optString("name"),
                    profiles.map { if (it.optBoolean("fallback", false)) "Default" else it.optString("name") },
                    !working, Modifier.weight(1f)) { profileIndex = it; editingEntryId = null }
                Box {
                    TextButton(enabled = !working, onClick = { menuOpen = true }) { Text("⋮") }
                    DropdownMenu(expanded = menuOpen, onDismissRequest = { menuOpen = false }) {
                        DropdownMenuItem(text = { Text("Create profile") }, onClick = { menuOpen = false; createProfile() })
                        DropdownMenuItem(text = { Text("Duplicate profile") }, onClick = { menuOpen = false; duplicateProfile() })
                        DropdownMenuItem(text = { Text("Manage profile order") }, onClick = { menuOpen = false; editorPage = "profiles" })
                        DropdownMenuItem(text = { Text("Copy rotation") }, onClick = { menuOpen = false; editorPage = "copy" })
                        DropdownMenuItem(text = { Text("Import spell icons") }, onClick = {
                            menuOpen = false
                            iconImportLauncher.launch(arrayOf("application/zip", "application/octet-stream"))
                        })
                        DropdownMenuItem(text = { Text("Import profile") }, onClick = { menuOpen = false; importSingleProfile = true; importLauncher.launch(arrayOf("application/json", "text/*", "*/*")) })
                        DropdownMenuItem(text = { Text("Import specialisation") }, onClick = { menuOpen = false; importSingleProfile = false; importLauncher.launch(arrayOf("application/json", "text/*", "*/*")) })
                        DropdownMenuItem(text = { Text("Export profile") }, onClick = { menuOpen = false; exportSingleProfile = true; exportLauncher.launch("sba-class-${key.classId}-spec-${key.specialisationIndex}-profile.json") })
                        DropdownMenuItem(text = { Text("Export specialisation") }, onClick = { menuOpen = false; exportSingleProfile = false; exportLauncher.launch("sba-class-${key.classId}-spec-${key.specialisationIndex}.json") })
                        DropdownMenuItem(text = { Text("Restore Default rotation") }, onClick = { menuOpen = false; confirm = "restore" })
                        DropdownMenuItem(text = { Text("Rotation debugger") }, onClick = { menuOpen = false; editorPage = "debug" })
                    }
                }
            }
            if (editorPage != "rotation") {
                TextButton(onClick = { editorPage = "rotation" }) { Text("Back to rotation") }
            }
            if (editorPage == "debug") {
            Text("Rotation debugger", style = MaterialTheme.typography.titleMedium)
            Text(
                "Requests one observational trace for the next SBA evaluation of this class and specialisation. It does not cast spells or change targets.",
                style = MaterialTheme.typography.bodySmall
            )
            Button(enabled = !working && server.isRunning, onClick = {
                working = true
                debugReport = null
                error = false
                notice = "Waiting for an online character to evaluate SBA…"
                scope.launch {
                    try {
                        val requestId = withContext(Dispatchers.IO) { store.requestDebug(key) }
                        var result: JSONObject? = null
                        for (attempt in 0 until 40) {
                            delay(500)
                            result = withContext(Dispatchers.IO) { store.debugReport(key) }
                            if (result?.optString("requestId") == requestId) break
                            result = null
                        }
                        if (result == null) {
                            error = true
                            notice = "No matching evaluation arrived. Trigger SBA on an online character of this class and spec, then retry."
                        } else {
                            debugReport = result
                            notice = "Latest evaluation trace received."
                        }
                    } catch (e: CancellationException) {
                        throw e
                    } catch (e: Exception) {
                        error = true
                        notice = "Could not request evaluation trace: ${e.message}"
                    } finally {
                        working = false
                    }
                }
            }) { Text("Run next-evaluation trace") }
            debugReport?.let { report ->
                Text("Character: ${report.optString("characterName").ifBlank { "not reported" }}")
                Text("Applied revision: ${report.optString("revision").ifBlank { "bundled default / not reported" }}")
                Text(
                    "${rotationLabel(SbaRotationKey(report.optInt("classId"), report.optInt("specialisationIndex")))} • " +
                        "${report.optInt("enemyCount")} enemies • ${scenarioLabel(report.optString("scenario"))}"
                )
                if (report.has("health") && report.has("power")) {
                    Text("Health ${report.optInt("health")}/${report.optInt("maxHealth")} · " +
                        "Resource ${report.optInt("power")}/${report.optInt("maxPower")}")
                }
                Text("Selected profile: ${report.optString("selectedProfile").ifBlank { "none" }}")
                val selectedAbilityId = report.optString("selectedAbility")
                val selectedAbility = report.optJSONArray("abilities")?.objects()
                    ?.firstOrNull { it.optString("id") == selectedAbilityId }
                val selectedSpellId = selectedAbility?.optInt("resolvedSpellId") ?: 0
                Text("Recommended: ${if (selectedSpellId > 0) spellNames[selectedSpellId] ?: "Spell $selectedSpellId" else "none"}")
                report.optJSONArray("profiles")?.let { profileReports ->
                    Text("Profile checks", style = MaterialTheme.typography.titleSmall)
                    for (i in 0 until profileReports.length()) {
                        val item = profileReports.getJSONObject(i)
                        Text("${item.optString("name")}: ${debugResultLabel(item.optString("result"))}")
                        item.optJSONArray("conditions")?.let { conditions ->
                            for (j in 0 until conditions.length()) {
                                val condition = conditions.getJSONObject(j)
                                val observed = condition.optString("observed")
                                val observation = if (observed.isBlank()) "" else " [actual: $observed]"
                                val matched = if (condition.optBoolean("matched")) "matched" else "not matched"
                                Text(
                                    "  ${condition.optString("path")} (${conditionMetadata.firstOrNull { it.id == condition.optString("type") }?.label ?: condition.optString("type")}) " +
                                        "${condition.optString("expression")}$observation: $matched",
                                    style = MaterialTheme.typography.bodySmall
                                )
                            }
                        }
                    }
                }
                report.optJSONArray("abilities")?.let { abilityReports ->
                    Text("Ability checks", style = MaterialTheme.typography.titleSmall)
                    for (i in 0 until abilityReports.length()) {
                        val item = abilityReports.getJSONObject(i)
                        val resolved = item.optInt("resolvedSpellId")
                        val configured = item.optInt("spellId")
                        val name = spellNames[resolved] ?: spellNames[configured] ?: "Spell $configured"
                        Text(
                            "$name (${item.optString("id")}) • configured $configured, resolved ${if (resolved > 0) resolved else "none"} • " +
                                (if (item.optString("id") == selectedAbilityId && item.optString("result") !in
                                    setOf("selected", "previewNoTarget", "previewOnCooldown", "previewNoTargetOnCooldown")) "Recommended · " else "") +
                                debugResultLabel(item.optString("result")) +
                                (if (item.has("cooldownRemainingMs")) " · cooldown ${item.optLong("cooldownRemainingMs")} ms" else "") +
                                if (item.optInt("castResult") > 0 && !item.optString("result").startsWith("previewNoTarget")) " (core result ${item.optInt("castResult")})" else ""
                        )
                        if (item.optString("result") == "notLearned") {
                            sbaJudgementEffectHint(configured)?.let {
                                Text(it, color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
                            }
                        }
                        item.optJSONArray("conditions")?.let { conditions ->
                            for (j in 0 until conditions.length()) {
                                val condition = conditions.getJSONObject(j)
                                val observed = condition.optString("observed")
                                val observation = if (observed.isBlank()) "" else " [actual: $observed]"
                                val matched = if (condition.optBoolean("matched")) "matched" else "not matched"
                                Text(
                                    "  ${condition.optString("path")} (${conditionMetadata.firstOrNull { it.id == condition.optString("type") }?.label ?: condition.optString("type")}) " +
                                        "${condition.optString("expression")}$observation: $matched",
                                    style = MaterialTheme.typography.bodySmall
                                )
                            }
                        }
                    }
                }
            }
            }
            if (editorPage == "profiles") {
            Text("The first enabled profile whose conditions match is selected. Default is always last.",
                style = MaterialTheme.typography.bodySmall)
            Text("Profile order • long-press and drag", style = MaterialTheme.typography.titleSmall)
            profiles.forEachIndexed { profileOrder, orderedProfile ->
                key(orderedProfile.optString("id")) {
                    var dragOffset by remember { mutableFloatStateOf(0f) }
                    var itemHeight by remember { mutableIntStateOf(0) }
                    val orderedProfileId = orderedProfile.optString("id")
                    Card(
                        Modifier.fillMaxWidth()
                            .onSizeChanged { itemHeight = it.height }
                            .graphicsLayer { translationY = dragOffset }
                            .pointerInput(orderedProfileId, profiles.size) {
                                detectDragGesturesAfterLongPress(
                                    onDragEnd = {
                                        val moveBy = if (itemHeight > 0) (dragOffset / itemHeight).roundToInt() else 0
                                        if (moveBy != 0 && !orderedProfile.optBoolean("fallback", false)) {
                                            val selectedProfileId = profile.optString("id")
                                            val destination = (profileOrder + moveBy).coerceIn(0, profiles.lastIndex - 1)
                                            if (destination != profileOrder) {
                                                edit { moveProfile(it, profileOrder, destination) }
                                                profileIndex = JSONObject(draft).getJSONArray("profiles").objects()
                                                    .indexOfFirst { it.optString("id") == selectedProfileId }
                                                    .coerceAtLeast(0)
                                            }
                                        }
                                        dragOffset = 0f
                                    },
                                    onDragCancel = { dragOffset = 0f },
                                    onDrag = { change, amount ->
                                        change.consume()
                                        dragOffset += amount.y
                                    }
                                )
                            }
                    ) {
                        TextButton(enabled = !working, onClick = {
                            profileIndex = profileOrder
                        }) {
                            Text(
                                "${profileOrder + 1}. ${if (orderedProfile.optBoolean("fallback", false)) "Default" else orderedProfile.optString("name")}" +
                                    if (orderedProfile.optBoolean("fallback", false)) " • Fallback" else ""
                            )
                        }
                    }
                }
            }
            OutlinedTextField(
                value = if (fallback) "Default" else profile.optString("name"), onValueChange = { name -> editProfile { it.put("name", name) } },
                label = { Text("Profile name") }, enabled = !working && !fallback, singleLine = true, modifier = Modifier.fillMaxWidth()
            )
            OutlinedTextField(
                value = profile.optString("description"), onValueChange = { description ->
                    editProfile { it.put("description", description) }
                },
                label = { Text("Profile description") }, enabled = !working, modifier = Modifier.fillMaxWidth()
            )
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(if (fallback) "Fallback (always enabled)" else "Profile enabled", modifier = Modifier.weight(1f))
                Switch(profile.optBoolean("enabled", true), { enabled -> editProfile { it.put("enabled", enabled) } }, enabled = !working && !fallback)
            }
            Row {
                TextButton(enabled = !working, onClick = ::createProfile) { Text("New") }
                TextButton(enabled = !working, onClick = ::duplicateProfile) { Text("Duplicate") }
                TextButton(enabled = !working && !fallback, onClick = {
                    edit { json ->
                        val list = json.getJSONArray("profiles").objects().toMutableList()
                        list.removeAt(index)
                        json.put("profiles", arrayOfObjects(list))
                        profileIndex = index.coerceAtMost(list.lastIndex)
                    }
                }) { Text("Delete") }
                TextButton(enabled = !working && !fallback && index > 0, onClick = {
                    edit { json -> moveProfile(json, index, index - 1); profileIndex = index - 1 }
                }) { Text("↑") }
                TextButton(enabled = !working && !fallback && index < profiles.lastIndex - 1, onClick = {
                    edit { json -> moveProfile(json, index, index + 1); profileIndex = index + 1 }
                }) { Text("↓") }
            }
            if (!fallback) {
                Text("Profile activation conditions", style = MaterialTheme.typography.titleMedium)
                ConditionEditor(
                    profile.optJSONObject("activationConditions") ?: emptyGroup(), !working, 0,
                    catalog, referenceCatalog, conditionMetadata, key
                ) { condition ->
                    editProfile { it.put("activationConditions", condition) }
                }
            }
            }
            if (editorPage == "copy") {
                val labels = profiles.map { if (it.optBoolean("fallback", false)) "Default" else it.optString("name") }
                val ids = profiles.map { it.getString("id") }
                val sourceKey = keys.firstOrNull {
                    "${it.classId}:${it.specialisationIndex}" == copySourceKeyText && it.classId == key.classId
                }
                val sourceText = if (sourceKey == key) draft else copySourceDocument
                val sourceProfiles = sourceText?.let { JSONObject(it).getJSONArray("profiles").objects() }.orEmpty()
                val sourceIds = sourceProfiles.map { it.getString("id") }
                val sourceLabels = sourceProfiles.map { if (it.optBoolean("fallback", false)) "Default" else it.optString("name") }
                fun profileLabel(id: String, allIds: List<String>, allLabels: List<String>): String =
                    allIds.indexOf(id).takeIf { it >= 0 }?.let { allLabels[it] } ?: "Choose"
                Text("Copy a rotation", style = MaterialTheme.typography.titleMedium)
                Text("Only the chosen ability list is replaced; profile activation conditions are not changed.",
                    style = MaterialTheme.typography.bodySmall)
                val classKeys = keys.filter { it.classId == key.classId }
                Choice("Source specialisation", sourceKey?.let(::rotationLabel) ?: "Choose",
                    classKeys.map(::rotationLabel), !working) { selected ->
                    val target = classKeys[selected]
                    copySourceKeyText = "${target.classId}:${target.specialisationIndex}"
                    copySourceProfile = ""
                    copySourceDocument = null
                    if (target != key) {
                        working = true
                        scope.launch {
                            try {
                                val text = withContext(Dispatchers.IO) { store.loadWorking(target).also { store.validate(target, it) } }
                                copySourceDocument = text
                            } catch (e: CancellationException) {
                                throw e
                            } catch (e: Exception) {
                                error = true
                                notice = "Could not load source rotation: ${e.message}"
                            } finally { working = false }
                        }
                    }
                }
                Choice("Source profile", profileLabel(copySourceProfile, sourceIds, sourceLabels), sourceLabels, !working) {
                    copySourceProfile = sourceIds[it]
                }
                Choice("Source scenario", copySourceScenario.takeIf { it in scenarios }?.let(::scenarioLabel) ?: "Choose",
                    scenarios.map(::scenarioLabel), !working) { copySourceScenario = scenarios[it] }
                Text("Destination: ${rotationLabel(key)} (current draft)", style = MaterialTheme.typography.bodySmall)
                Choice("Destination profile", profileLabel(copyDestinationProfile, ids, labels), labels, !working) { copyDestinationProfile = ids[it] }
                Choice("Destination scenario", copyDestinationScenario.takeIf { it in scenarios }?.let(::scenarioLabel) ?: "Choose",
                    scenarios.map(::scenarioLabel), !working) { copyDestinationScenario = scenarios[it] }
                val canCopy = sourceKey != null && sourceText != null && copySourceProfile in sourceIds && copyDestinationProfile in ids &&
                    copySourceScenario in scenarios && copyDestinationScenario in scenarios &&
                    (sourceKey != key || copySourceProfile != copyDestinationProfile || copySourceScenario != copyDestinationScenario)
                Button(enabled = !working && canCopy, onClick = { confirmCopy = true }) { Text("Copy rotation") }
                if (confirmCopy && canCopy) {
                    AlertDialog(
                        onDismissRequest = { confirmCopy = false },
                        title = { Text("Replace destination rotation?") },
                        text = { Text("Replace ${profileLabel(copyDestinationProfile, ids, labels)} · ${scenarioLabel(copyDestinationScenario)} with ${profileLabel(copySourceProfile, sourceIds, sourceLabels)} · ${scenarioLabel(copySourceScenario)}?") },
                        confirmButton = {
                            TextButton(onClick = {
                                try {
                                    val copied = store.copyRotation(
                                        requireNotNull(sourceKey), requireNotNull(sourceText), copySourceProfile, copySourceScenario,
                                        key, draft, copyDestinationProfile, copyDestinationScenario
                                    )
                                    undoHistory = (undoHistory + draft).takeLast(50)
                                    redoHistory = emptyList()
                                    draft = copied
                                    error = false
                                    notice = "Rotation copied to the draft."
                                } catch (e: Exception) {
                                    error = true
                                    notice = "Could not copy rotation: ${e.message}"
                                }
                                confirmCopy = false
                            }) { Text("Replace") }
                        },
                        dismissButton = { TextButton(onClick = { confirmCopy = false }) { Text("Cancel") } }
                    )
                }
            }
            if (editorPage == "rotation") {
            if (!hasAbilities) {
                Text(
                    "This profile has no abilities yet. Add priorities below before expecting an SBA recommendation.",
                    color = MaterialTheme.colorScheme.error,
                    style = MaterialTheme.typography.bodySmall
                )
            }
            if (editingEntryId == null) Text("Ability priority", style = MaterialTheme.typography.titleMedium)
            if (editingEntryId == null) Row(Modifier.fillMaxWidth()) { scenarios.forEach { name ->
                TextButton(onClick = { scenario = name; editingEntryId = null }, enabled = !working,
                    modifier = Modifier.weight(1f)) {
                    Text((if (scenario == name) "✓ " else "") +
                        when (name) { "cleave" -> "Cleave (2)"; "aoe" -> "AoE (3+)"; else -> "Single (1)" })
                }
            } }
            val entries = profile.getJSONObject("rotations").getJSONArray(scenario).objects()
            entries.forEachIndexed { entryIndex, entry ->
                if (editingEntryId == null || editingEntryId == entry.optString("id")) {
                key(entry.optString("id")) {
                    var dragOffset by remember { mutableFloatStateOf(0f) }
                    var itemHeight by remember { mutableIntStateOf(0) }
                    val entryId = entry.optString("id")
                    fun changeEntry(block: (JSONObject) -> Unit) = editProfile {
                        block(it.getJSONObject("rotations").getJSONArray(scenario).getJSONObject(entryIndex))
                    }
                    Card(
                        Modifier.fillMaxWidth()
                            .onSizeChanged { itemHeight = it.height }
                            .graphicsLayer { translationY = dragOffset }
                            .pointerInput(entryId, scenario, entries.size) {
                                detectDragGesturesAfterLongPress(
                                    onDragEnd = {
                                        val moveBy = if (itemHeight > 0) (dragOffset / itemHeight).roundToInt() else 0
                                        val destination = (entryIndex + moveBy).coerceIn(0, entries.lastIndex)
                                        if (moveBy != 0 && destination != entryIndex) {
                                            editProfile { moveEntry(it, scenario, entryIndex, destination) }
                                        }
                                        dragOffset = 0f
                                    },
                                    onDragCancel = { dragOffset = 0f },
                                    onDrag = { change, amount ->
                                        change.consume()
                                        dragOffset += amount.y
                                    }
                                )
                            }
                    ) {
                        Column(Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        var spellPickerOpen by remember { mutableStateOf(false) }
                        var explicitRankPickerOpen by remember { mutableStateOf(false) }
                        val spellId = entry.optInt("spellId")
                        TextButton(enabled = !working, onClick = {
                            editingEntryId = if (editingEntryId == entryId) null else entryId
                        }) {
                            SpellIcon(catalog, spellId)
                            Text("⠿  ${entryIndex + 1}. ${spellNames[spellId] ?: "Spell $spellId"}" +
                                (if (!entry.optBoolean("enabled", true)) " · Disabled" else "") +
                                (if (entry.has("conditions")) " · Conditions" else "") + "  ›",
                                style = MaterialTheme.typography.titleSmall)
                        }
                        if (editingEntryId == entryId) {
                        sbaJudgementEffectHint(spellId)?.let {
                            Text(it, color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
                        }
                        TextButton(enabled = !working, onClick = { spellPickerOpen = true }) {
                            Text("Choose ability: ${spellNames[spellId] ?: "Select from catalog"}")
                        }
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text("Enabled", Modifier.weight(1f))
                            Switch(entry.optBoolean("enabled", true), { enabled -> changeEntry { it.put("enabled", enabled) } }, enabled = !working)
                        }
                        Choice("Rank", entry.optString("rankSelection", "highestLearned"), listOf("highestLearned", "explicit"), !working) {
                            changeEntry { obj ->
                                obj.put("rankSelection", listOf("highestLearned", "explicit")[it])
                                if (it == 1 && obj.optInt("explicitRank") <= 0) obj.put("explicitRank", obj.optInt("spellId"))
                                if (it == 0) obj.remove("explicitRank")
                            }
                        }
                        if (entry.optString("rankSelection", "highestLearned") == "explicit") {
                            val rankId = entry.optInt("explicitRank", 0)
                            TextButton(enabled = !working, onClick = { explicitRankPickerOpen = true }) {
                                Text("Choose explicit rank: ${spellNames[rankId] ?: "Select from catalog"}")
                            }
                        }
                        val targets = listOf("currentTarget", "self", "pet")
                        Choice("Target", entry.optString("target", "currentTarget"), targets, !working) { selection ->
                            changeEntry { it.put("target", targets[selection]) }
                        }
                        Text(
                            "Condition summary: ${conditionSummary(entry.optJSONObject("conditions"), conditionMetadata, spellNames)}",
                            style = MaterialTheme.typography.bodySmall
                        )
                        Text("Conditions")
                        ConditionEditor(
                            entry.optJSONObject("conditions") ?: emptyGroup(), !working, 0,
                            catalog, referenceCatalog, conditionMetadata, key
                        ) { condition ->
                            changeEntry { it.put("conditions", condition) }
                        }
                        Row {
                            TextButton(enabled = !working && entryIndex > 0, onClick = {
                                editProfile { moveEntry(it, scenario, entryIndex, entryIndex - 1) }
                            }) { Text("↑") }
                            TextButton(enabled = !working && entryIndex < entries.lastIndex, onClick = {
                                editProfile { moveEntry(it, scenario, entryIndex, entryIndex + 1) }
                            }) { Text("↓") }
                            TextButton(enabled = !working, onClick = {
                                editProfile {
                                    val rotations = it.getJSONObject("rotations")
                                    rotations.put(scenario, arrayOfObjects(rotations.getJSONArray(scenario).objects().filterIndexed { i, _ -> i != entryIndex }))
                                }
                                editingEntryId = null
                            }) { Text("Remove") }
                            TextButton(enabled = !working, onClick = {
                                editProfile {
                                    val rotations = it.getJSONObject("rotations")
                                    val stack = rotations.getJSONArray(scenario).objects().toMutableList()
                                    val duplicate = copyObject(stack[entryIndex]).put("id", newId())
                                    stack.add(entryIndex + 1, duplicate)
                                    rotations.put(scenario, arrayOfObjects(stack))
                                }
                            }) { Text("Duplicate") }
                            Choice("Copy to stack", "Select", scenarios.filter { it != scenario }.map(::scenarioLabel), !working) {
                                val destination = scenarios.filter { it != scenario }[it]
                                editProfile {
                                    val rotations = it.getJSONObject("rotations")
                                    val stack = rotations.getJSONArray(destination)
                                    stack.put(copyObject(entry).put("id", newId()))
                                    }
                                }
                            }
                            if (spellPickerOpen) {
                                SpellPicker(
                                    catalog,
                                    onDismiss = { spellPickerOpen = false },
                                    selectableOnly = true,
                                    initialSpellFamilyId = spellFamilyIdForClass(key.classId),
                                    initialClassId = key.classId
                                ) { selectedSpell ->
                                    changeEntry { it.put("spellId", selectedSpell.spellId) }
                                    spellNames = spellNames + (selectedSpell.spellId to selectedSpell.displayName)
                                    spellPickerOpen = false
                                }
                            }
                            if (explicitRankPickerOpen) {
                                SpellPicker(
                                    catalog,
                                    onDismiss = { explicitRankPickerOpen = false },
                                    selectableOnly = true,
                                    initialSpellId = spellId,
                                    initialSpellFamilyId = spellFamilyIdForClass(key.classId),
                                    initialClassId = key.classId
                                ) { selectedSpell ->
                                    changeEntry { it.put("explicitRank", selectedSpell.spellId) }
                                    spellNames = spellNames + (selectedSpell.spellId to selectedSpell.displayName)
                                    explicitRankPickerOpen = false
                                }
                            }
                                }
                            }
                    }
                }
                }
            }
            if (editingEntryId == null) TextButton(enabled = !working, onClick = { searchOpen = true }) { Text("+ Add ability") }
            if (searchOpen) SpellPicker(
                catalog,
                onDismiss = { searchOpen = false },
                initialSpellFamilyId = spellFamilyIdForClass(key.classId),
                initialClassId = key.classId
            ) { spell ->
                editProfile {
                    it.getJSONObject("rotations").getJSONArray(scenario).put(
                        JSONObject().put("id", newId()).put("spellId", spell.spellId).put("enabled", true)
                            .put("rankSelection", "highestLearned").put("target", "currentTarget")
                    )
                }
                searchOpen = false
            }
            Button(enabled = !working && stableServer && dirty, onClick = ::saveDraft,
                modifier = Modifier.fillMaxWidth()) { Text("Save & Apply") }
            }
        }
    }
    }
}

@Composable
private fun SpellIcon(catalog: RealmSbaSpellCatalog, spellId: Int) {
    val icons = LocalIconPack.current
    var image by remember(spellId, icons?.version) { mutableStateOf<ImageBitmap?>(null) }
    var failure by remember(spellId, icons?.version) { mutableStateOf<String?>(null) }
    LaunchedEffect(catalog, spellId, icons?.version) {
        try {
            image = withContext(Dispatchers.IO) {
                val iconId = catalog.findById(spellId)?.iconId ?: 0
                icons?.pack?.find(iconId)?.asImageBitmap()
            }
            failure = null
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            failure = e.message ?: "Icon could not be loaded"
        }
    }
    image?.let { Image(it, contentDescription = "Spell icon", modifier = Modifier.size(36.dp)) }
        ?: Text(if (failure == null) "◇ " else "Icon error: $failure ", style = MaterialTheme.typography.labelSmall)
}

private fun rotationLabel(key: SbaRotationKey): String {
    val className = classNames.firstOrNull { it.first == key.classId }?.second ?: "Class ${key.classId}"
    val specializationName = specializationNames[key.classId]?.getOrNull(key.specialisationIndex)
        ?: "Spec ${key.specialisationIndex}"
    return "$className — $specializationName"
}

private fun moveProfile(root: JSONObject, from: Int, to: Int) {
    val list = root.getJSONArray("profiles").objects().toMutableList()
    list.add(to, list.removeAt(from))
    root.put("profiles", arrayOfObjects(list))
}

private fun moveEntry(profile: JSONObject, scenario: String, from: Int, to: Int) {
    val rotations = profile.getJSONObject("rotations")
    val list = rotations.getJSONArray(scenario).objects().toMutableList()
    list.add(to, list.removeAt(from))
    rotations.put(scenario, arrayOfObjects(list))
}

@Composable
private fun Choice(label: String, value: String, options: List<String>, enabled: Boolean, modifier: Modifier = Modifier, onSelect: (Int) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Column(modifier) {
        TextButton(enabled = enabled && options.isNotEmpty(), onClick = { expanded = true }) { Text("$label: $value ▾") }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            options.forEachIndexed { index, option ->
                DropdownMenuItem(text = { Text(option) }, onClick = { expanded = false; onSelect(index) })
            }
        }
    }
}

@Composable
private fun NumberField(label: String, value: String, enabled: Boolean, decimal: Boolean = false, onChange: (String) -> Unit) {
    var input by remember { mutableStateOf(value) }
    var focused by remember { mutableStateOf(false) }
    LaunchedEffect(value, focused) { if (!focused) input = value }
    OutlinedTextField(value = input, onValueChange = { input = it; onChange(it) }, label = { Text(label) },
        enabled = enabled, singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = if (decimal) KeyboardType.Decimal else KeyboardType.Number),
        modifier = Modifier.fillMaxWidth().onFocusChanged { focused = it.isFocused })
}

@Composable
private fun ConditionEditor(
    condition: JSONObject,
    enabled: Boolean,
    depth: Int,
    catalog: RealmSbaSpellCatalog,
    referenceCatalog: RealmSbaReferenceCatalog,
    conditionMetadata: List<SbaConditionMetadata>,
    rotationKey: SbaRotationKey,
    onChange: (JSONObject) -> Unit
) {
    val group = condition.has("rules")
    var referencePickerOpen by remember { mutableStateOf(false) }
    var referenceKind by remember { mutableStateOf<SbaReferenceKind?>(null) }
    Card(Modifier.fillMaxWidth().padding(start = if (depth > 0) 8.dp else 0.dp)) {
        Column(Modifier.padding(8.dp)) {
            if (group) {
                val rules = condition.getJSONArray("rules").objects()
                Choice("Group", condition.optString("operator", "AND"), listOf("AND", "OR"), enabled) { selected ->
                    onChange(copyObject(condition).put("operator", listOf("AND", "OR")[selected]))
                }
                rules.forEachIndexed { index, rule ->
                    ConditionEditor(rule, enabled, depth + 1, catalog, referenceCatalog, conditionMetadata, rotationKey) { changed ->
                        val copy = copyObject(condition)
                        copy.getJSONArray("rules").put(index, changed)
                        onChange(copy)
                    }
                    TextButton(enabled = enabled, onClick = {
                        val copy = copyObject(condition)
                        copy.put("rules", arrayOfObjects(copy.getJSONArray("rules").objects().filterIndexed { i, _ -> i != index }))
                        onChange(copy)
                    }) { Text("Remove condition ${index + 1}") }
                }
                Row {
                    TextButton(enabled = enabled && depth < 32, onClick = {
                        val copy = copyObject(condition); copy.getJSONArray("rules").put(defaultRule()); onChange(copy)
                    }) { Text("Add rule") }
                    TextButton(enabled = enabled && depth < 31, onClick = {
                        val copy = copyObject(condition)
                        copy.getJSONArray("rules").put(emptyGroup().put("rules", JSONArray().put(defaultRule())))
                        onChange(copy)
                    }) { Text("Add group") }
                }
                if (rules.isEmpty()) Text(if (depth == 0) "No conditions (unconditional)" else "Add at least one rule.", style = MaterialTheme.typography.bodySmall)
            } else {
                val type = condition.optString("type")
                val metadata = conditionMetadata.firstOrNull { it.id == type }
                Choice(
                    "Condition",
                    metadata?.label ?: type,
                    conditionMetadata.map { it.label },
                    enabled
                ) { index ->
                    val selected = conditionMetadata[index].id
                    val replacement = JSONObject().put("type", selected)
                    when (selected) {
                        "healthPercent" -> replacement.put("subject", "self").put("operator", "<=").put("value", 100)
                        "health" -> replacement.put("subject", "self").put("operator", "<=").put("value", 100)
                        "resource" -> replacement.put("subject", "self").put("operator", "<=").put("value", 0)
                        "resourcePercent" -> replacement.put("subject", "self").put("operator", "<=").put("value", 50)
                        "shapeshiftForm" -> replacement.put("operator", "==").put("value", 0)
                        "auraStacks", "auraCharges" -> replacement.put("spellId", 1).put("subject", "currentTarget").put("operator", ">=").put("value", 1)
                        "auraRemaining" -> replacement.put("spellId", 1).put("subject", "currentTarget").put("operator", ">").put("value", 0)
                        "cooldownRemaining" -> replacement.put("spellId", 1).put("operator", ">").put("value", 0)
                        "timeSinceSuccessfulCast" -> replacement.put("spellId", 1).put("operator", ">=").put("value", 0)
                        "targetCreatureType" -> replacement.put("subject", "currentTarget").put("operator", "==").put("value", 1)
                        "targetDistance" -> replacement.put("subject", "currentTarget").put("operator", "<=").put("value", 5)
                        "level", "classId" -> replacement.put("operator", ">=").put("value", 1)
                        "specialisationIndex" -> replacement.put("operator", "==").put("value", 0)
                        "enemyCount" -> replacement.put("operator", ">=").put("value", 2)
                        "inCombat" -> replacement.put("subject", "self").put("operator", "true")
                        "isCasting" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "isChanneling" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "isHostile" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "targetInFront" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "targetBehind" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "weaponSubclass" -> replacement.put("operator", "==").put("value", 0)
                        "isMoving" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "targetInMeleeRange" -> replacement.put("subject", "currentTarget").put("operator", "true")
                        "petPresent" -> replacement.put("operator", "true")
                        "itemEquipped" -> replacement.put("itemId", 1).put("operator", "present")
                        "itemSetBonus" -> replacement.put("itemSetId", 1).put("operator", "present")
                        "talentRank" -> replacement.put("talentId", 1).put("operator", ">=").put("value", 1)
                        "glyphEquipped" -> replacement.put("glyphId", 1).put("operator", "present")
                        "auraPresent", "spellLearned", "lastSuccessfulCast", "talentLearned" ->
                            replacement.put("spellId", 1).put("operator", "present")
                    }
                    metadata?.let { conditionMetadata ->
                        if (!replacement.has("operator") && conditionMetadata.operators.isNotEmpty()) {
                            val initialOperator = when {
                                conditionMetadata.operators.contains(">=") -> ">="
                                conditionMetadata.operators.contains("present") -> "present"
                                else -> conditionMetadata.operators.first()
                            }
                            replacement.put("operator", initialOperator)
                        }
                        if (conditionMetadata.supportsSubject && !replacement.has("subject")) {
                            conditionMetadata.subjectOptions.firstOrNull()?.let { replacement.put("subject", it) }
                        }
                    }
                    metadata?.parameters.orEmpty().forEach { parameter ->
                        if (!replacement.has(parameter.name) && parameter.required) {
                            val initial = when (parameter.dataType) {
                                "reference" -> parameter.minimum ?: 1.0
                                else -> parameter.minimum ?: 0.0
                            }
                            replacement.put(parameter.name, initial)
                        }
                    }
                    onChange(replacement)
                }
                metadata?.let { Text(it.description, style = MaterialTheme.typography.bodySmall) }
                val referenceParameter = metadata?.parameters?.firstOrNull { it.referenceCatalog != null }
                val referenceSelection = referenceParameter?.referenceCatalog?.let { catalogKey ->
                    SbaReferenceKind.entries.firstOrNull { it.catalogKey == catalogKey }?.let { it to referenceParameter.name }
                }
                val valueParameter = metadata?.parameters?.firstOrNull { it.name == "value" }
                val spellReference = referenceParameter?.referenceCatalog == "spells"
                if (metadata?.supportsSubject == true) {
                    val subjects = metadata.subjectOptions
                    Choice("Subject", condition.optString("subject", "self"), subjects, enabled) { onChange(copyObject(condition).put("subject", subjects[it])) }
                }
                val operators = metadata?.operators.orEmpty()
                val numeric = operators.any { it == ">" }
                val defaultOperator = if (numeric) ">=" else if (operators.contains("present")) "present" else "true"
                Choice("Operator", condition.optString("operator", defaultOperator), operators, enabled) {
                    onChange(copyObject(condition).put("operator", operators[it]))
                }
                if (valueParameter != null) {
                    val namedValues = when (type) {
                        "targetCreatureType" -> creatureTypeNames
                        "classId" -> classNames
                        "specialisationIndex" -> specializationNames[rotationKey.classId]
                            ?.mapIndexed { index, name -> index to name }
                            .orEmpty()
                        else -> emptyList()
                    }
                    if (namedValues.isEmpty()) {
                        NumberField(
                            valueParameter.name,
                            condition.optString(valueParameter.name, "0"),
                            enabled,
                            decimal = valueParameter.dataType == "number"
                        ) { input ->
                            val number: Number = when (valueParameter.dataType) {
                                "number" ->
                                    input.toDoubleOrNull()?.takeIf { it.isFinite() } ?: 0
                                else -> input.toLongOrNull() ?: 0L
                            }
                            onChange(copyObject(condition).put(valueParameter.name, number))
                        }
                    } else {
                        val selectedValue = condition.optInt(valueParameter.name, Int.MIN_VALUE)
                        val selectedLabel = namedValues.firstOrNull { it.first == selectedValue }
                            ?.let { "${it.second} (${it.first})" } ?: "Unknown ($selectedValue)"
                        Choice(
                            valueParameter.name,
                            selectedLabel,
                            namedValues.map { "${it.second} (${it.first})" },
                            enabled
                        ) { selected ->
                            onChange(copyObject(condition).put(valueParameter.name, namedValues[selected].first))
                        }
                    }
                }
                if (spellReference) {
                    TextButton(enabled = enabled, onClick = { referencePickerOpen = true }) {
                        Text("Choose ${if (type.startsWith("aura")) "aura" else "ability"} from catalog")
                    }
                    Text("Current spell reference: ${condition.optInt("spellId", 0)}", style = MaterialTheme.typography.bodySmall)
                }
                referenceSelection?.let { (kind, fieldName) ->
                    TextButton(enabled = enabled, onClick = { referenceKind = kind }) {
                        Text("Choose ${kind.label.lowercase()} from server catalog")
                    }
                    Text("Current ${kind.label.lowercase()} reference: ${condition.optInt(fieldName, 0)}", style = MaterialTheme.typography.bodySmall)
                    if (referenceKind == kind) {
                        ReferencePicker(referenceCatalog, kind, onDismiss = { referenceKind = null }) { entry ->
                            onChange(copyObject(condition).put(fieldName, entry.id))
                            referenceKind = null
                        }
                    }
                }
                TextButton(enabled = enabled && depth < 32, onClick = {
                    onChange(emptyGroup().put("rules", JSONArray().put(copyObject(condition))))
                }) { Text("Wrap in group") }
                if (referencePickerOpen) {
                    SpellPicker(catalog, onDismiss = { referencePickerOpen = false }, selectableOnly = false) { spell ->
                        onChange(copyObject(condition).put("spellId", spell.spellId))
                        referencePickerOpen = false
                    }
                }
            }
        }
    }
}

@Composable
private fun SpellPicker(
    catalog: RealmSbaSpellCatalog,
    onDismiss: () -> Unit,
    selectableOnly: Boolean = true,
    rankChainId: Int? = null,
    initialSpellId: Int? = null,
    initialSpellFamilyId: Int? = null,
    initialClassId: Int? = null,
    onSelect: (SbaSpellCatalogEntry) -> Unit
) {
    var query by remember { mutableStateOf("") }
    val initialFamilyIndex = spellFamilyFilters.indexOfFirst { it.second == initialSpellFamilyId }
        .takeIf { it > 0 } ?: 0
    var familyFilterIndex by remember(initialSpellFamilyId) { mutableIntStateOf(initialFamilyIndex) }
    var powerFilterIndex by remember { mutableIntStateOf(0) }
    var cooldownFilterIndex by remember { mutableIntStateOf(0) }
    var classOnly by remember(initialClassId) { mutableStateOf(initialClassId != null && catalog.hasClassSkillData) }
    var refreshVersion by remember { mutableStateOf(0) }
    var results by remember { mutableStateOf<List<SbaSpellCatalogEntry>>(emptyList()) }
    var error by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(
        query, refreshVersion, selectableOnly, rankChainId, initialSpellId,
        initialSpellFamilyId, familyFilterIndex, powerFilterIndex, cooldownFilterIndex, classOnly
    ) {
        delay(200)
        try {
            results = withContext(Dispatchers.IO) {
                val chainId = rankChainId ?: initialSpellId?.let { catalog.findById(it)?.rankChainId }
                catalog.search(
                    query,
                    50,
                    selectableOnly,
                    chainId,
                    if (classOnly) null else spellFamilyFilters[familyFilterIndex].second,
                    spellPowerFilters[powerFilterIndex].second,
                    spellCooldownFilters[cooldownFilterIndex].second,
                    groupRanks = selectableOnly && chainId == null,
                    classId = if (classOnly) initialClassId else null
                )
            }
            error = null
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            error = e.message ?: "Could not load spell catalog"
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Add spell") },
        text = {
            Column {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        query, { query = it }, label = { Text("Search name or ID") }, singleLine = true,
                        modifier = Modifier.weight(1f)
                    )
                    TextButton(onClick = {
                        catalog.refresh()
                        refreshVersion++
                    }) { Text("Refresh") }
                }
                Row {
                    if (!classOnly && catalog.hasSpellFamilyData) {
                        Choice(
                            "Class",
                            spellFamilyFilters[familyFilterIndex].first,
                            spellFamilyFilters.map { it.first },
                            enabled = true
                        ) { familyFilterIndex = it }
                    }
                    Choice(
                        "Power",
                        spellPowerFilters[powerFilterIndex].first,
                        spellPowerFilters.map { it.first },
                        enabled = true
                    ) { powerFilterIndex = it }
                }
                if (catalog.hasAuthoritativeServerData) {
                    Choice(
                        "Cooldown",
                        spellCooldownFilters[cooldownFilterIndex].first,
                        spellCooldownFilters.map { it.first },
                        enabled = true
                    ) { cooldownFilterIndex = it }
                }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                if (initialClassId != null) {
                    if (catalog.hasClassSkillData) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text("Only ${classNames.firstOrNull { it.first == initialClassId }?.second ?: "selected class"} abilities",
                                modifier = Modifier.weight(1f), style = MaterialTheme.typography.bodySmall)
                            Switch(classOnly, { classOnly = it })
                        }
                    } else {
                        Text("Class skill data is unavailable; showing spell-family matches instead.",
                            color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
                    }
                }
                if (!catalog.hasAuthoritativeServerData) {
                    Text(if (catalog.hasRankChainData)
                        "Offline catalogue uses bundled base rank chains; the server catalogue may contain updates."
                    else "Offline catalogue: rank grouping is unavailable until the server exports its catalog.",
                        style = MaterialTheme.typography.bodySmall)
                }
                if (LocalIconPack.current?.pack?.installed != true) {
                    Text("Spell icons are unavailable. Import a compatible icon pack from the profile menu.",
                        style = MaterialTheme.typography.bodySmall)
                }
                Column(Modifier.weight(1f, fill = false).verticalScroll(rememberScrollState())) {
                    results.forEach { spell ->
                        TextButton(onClick = { onSelect(spell) }) {
                            SpellIcon(catalog, spell.spellId)
                            Column {
                                Text("${if (selectableOnly && rankChainId == null && initialSpellId == null && catalog.hasRankChainData) spell.name else spell.displayName} — ${spell.spellId}")
                                if (selectableOnly) {
                                    sbaJudgementEffectHint(spell.spellId)?.let {
                                        Text(it, color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
                                    }
                                }
                                if (spell.description.isNotBlank()) {
                                    Text(spell.description, style = MaterialTheme.typography.bodySmall)
                                }
                                if (spell.requiredLevel > 0) {
                                    Text(
                                        "Level ${spell.requiredLevel} · Power ${spell.powerType}: ${spell.manaCost} · Cooldown ${spell.cooldownMs} ms${if (spell.passive) " · Passive" else ""}",
                                        style = MaterialTheme.typography.bodySmall
                                    )
                                }
                            }
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@Composable
private fun ReferencePicker(
    catalog: RealmSbaReferenceCatalog,
    kind: SbaReferenceKind,
    onDismiss: () -> Unit,
    onSelect: (SbaReferenceCatalogEntry) -> Unit
) {
    var query by remember { mutableStateOf("") }
    var refreshVersion by remember { mutableIntStateOf(0) }
    var results by remember { mutableStateOf<List<SbaReferenceCatalogEntry>>(emptyList()) }
    var error by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(kind, query, refreshVersion) {
        delay(200)
        try {
            results = withContext(Dispatchers.IO) { catalog.search(kind, query, 50) }
            error = null
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            results = emptyList()
            error = e.message ?: "Could not load server reference catalog"
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Choose ${kind.label.lowercase()}") },
        text = {
            Column {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        query, { query = it }, label = { Text("Search name or ID") }, singleLine = true,
                        modifier = Modifier.weight(1f)
                    )
                    TextButton(onClick = {
                        catalog.refresh()
                        refreshVersion++
                    }) { Text("Refresh") }
                }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                Column(Modifier.weight(1f, fill = false).verticalScroll(rememberScrollState())) {
                    results.forEach { entry ->
                        TextButton(onClick = { onSelect(entry) }) {
                            Text("${entry.name} — ${entry.id}")
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}
