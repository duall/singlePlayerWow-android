package com.denartes.bygdoketernal.realm

import android.content.Context
import java.io.File

/**
 * Copies the canonical authserver/worldserver configs and the SQL update
 * tree from APK assets into app-private storage, patching only the handful
 * of paths that must become on-device absolute paths. Database connection
 * strings are left untouched: the repository's default
 * `127.0.0.1;3306;acore;acore;<db>` already matches the embedded mariadbd.
 */
class RealmConfigInstaller(private val context: Context, private val paths: RealmPaths) {

    fun install() {
        val bundledMysqlClient = installMysqlClientExecutable()
        val maxPlayerLevel = RealmMaxPlayerLevelSettingsStore(context).load()
        installConfig("authserver.conf", paths.authserverConf) { line ->
            patchDirective(line, "LogsDir", paths.logsDir.absolutePath)
                ?: patchDirective(line, "SourceDirectory", paths.sqlDir.absolutePath)
                ?: patchDirective(line, "MySQLExecutable", bundledMysqlClient.absolutePath)
                ?: patchDirective(line, "LoginDatabaseInfo", ".;${paths.socketFile.absolutePath};acore;acore;acore_auth")
                ?: line
        }
        installConfig("worldserver.conf", paths.worldserverConf) { line ->
            patchDirective(line, "LogsDir", paths.logsDir.absolutePath)
                ?: patchDirective(line, "SourceDirectory", paths.sqlDir.absolutePath)
                ?: patchDirective(line, "MySQLExecutable", bundledMysqlClient.absolutePath)
                ?: patchDirective(line, "DataDir", paths.clientDataDir.absolutePath)
                ?: patchDirective(line, "WorldDatabaseInfo", ".;${paths.socketFile.absolutePath};acore;acore;acore_world")
                ?: patchDirective(line, "CharacterDatabaseInfo", ".;${paths.socketFile.absolutePath};acore;acore;acore_characters")
                ?: patchDirective(line, "PlayerbotsDatabaseInfo", ".;${paths.socketFile.absolutePath};acore;acore;acore_playerbots")
                ?: line
        }
        paths.worldserverConf.writeText(
            setRealmConfigInteger(paths.worldserverConf.readText(), RealmMaxPlayerLevelSettingsStore.WORLD_SERVER_KEY, maxPlayerLevel)
        )
        paths.sbaRotationDir.mkdirs()
        copyAssetTreeIfPresent("single-button-assistant/defaults", File(paths.sbaRotationDir, "defaults"))
        installRealmModuleConfigs(
            realmModConfigStore(context), paths.modulesConfigDir, paths.sbaRotationDir, maxPlayerLevel
        )
        replaceBundledRealmSql(paths.sqlDir) { destination ->
            copyAssetTreeIfPresent("sql", destination)
        }
        copyAssetTreeIfPresent("mariadb-share", paths.mariadbBaseDir)
        installRealmDatabaseConfig(
            File(paths.etcDir, "my.cnf"), paths.mariadbTempDir, paths.mariadbCharsetDir
        )
        paths.mariadbLibDir.deleteRecursively()
        paths.mariadbLibDir.mkdirs()
        copyAssetTreeIfPresent("mariadb-libs", paths.mariadbLibDir)
    }

    private fun installMysqlClientExecutable(): File {
        return File(paths.nativeLibraryDir, "libpocket_mariadb_client.so")
    }

    private fun installConfig(assetName: String, destination: File, patchLine: (String) -> String) {
        val text = context.assets.open(assetName).bufferedReader().use { it.readText() }
        val existing = if (destination.isFile) destination.readText() else null
        val patched = mergeRealmServerConfig(text, existing).lineSequence().joinToString("\n") { patchLine(it) }
        destination.writeText(patched)
    }

    /** Matches `Key = "value"` or `Key = value` at the start of a config line. */
    private fun patchDirective(line: String, key: String, newValue: String): String? {
        val trimmed = line.trimStart()
        if (!trimmed.startsWith("$key ") && !trimmed.startsWith("$key=")) return null
        val equalsIndex = line.indexOf('=')
        if (equalsIndex < 0) return null
        val prefix = line.substring(0, equalsIndex + 1)
        return "$prefix \"$newValue\""
    }

    private fun copyAssetTreeIfPresent(assetPath: String, destinationDir: File) {
        val entries = context.assets.list(assetPath) ?: return
        if (entries.isEmpty()) {
            // A leaf file rather than a directory.
            destinationDir.parentFile?.mkdirs()
            context.assets.open(assetPath).use { input ->
                destinationDir.outputStream().use { output -> input.copyTo(output) }
            }
            return
        }
        destinationDir.mkdirs()
        for (entry in entries) {
            copyAssetTreeIfPresent("$assetPath/$entry", File(destinationDir, entry))
        }
    }
}

internal fun installRealmDatabaseConfig(destination: File, temporaryDirectory: File, charsetDirectory: File) {
    check(temporaryDirectory.isDirectory || temporaryDirectory.mkdirs()) {
        "Could not create MariaDB temporary directory: $temporaryDirectory"
    }
    check(temporaryDirectory.canWrite()) {
        "MariaDB temporary directory is not writable: $temporaryDirectory"
    }
    for (name in listOf("Index.xml", "ascii.xml")) {
        val file = File(charsetDirectory, name)
        check(file.isFile && file.length() > 0 && file.canRead()) {
            "Missing or unreadable MariaDB charset asset: $file"
        }
    }
    val merged = mergeRealmServerConfig(
        "[mysqld]\nversion=8.0.36\ntmpdir=\"\"\ncharacter_sets_dir=\"\"\n",
        if (destination.isFile) destination.readText() else null
    )
    val patched = setRealmConfigString(merged, "tmpdir", temporaryDirectory.absolutePath)
    destination.writeText(setRealmConfigString(patched, "character_sets_dir", charsetDirectory.absolutePath))
}

internal fun installRealmModuleConfigs(
    store: RealmModConfigStore,
    destination: File,
    rotationDirectory: File,
    maxPlayerLevel: Int,
    portableConfigs: Map<RealmModDefinition, String> = emptyMap()
) {
    store.install(destination, portableConfigs)
    val sbaConfig = File(destination, RealmMods.singleButtonAssistant.configFile)
    sbaConfig.writeText(
        setRealmConfigString(sbaConfig.readText(), "SingleButtonAssistant.RotationDirectory", rotationDirectory.absolutePath)
    )
    val playerbotsConfig = File(destination, RealmMods.playerbots.configFile)
    playerbotsConfig.writeText(
        setRealmConfigInteger(playerbotsConfig.readText(), RealmMaxPlayerLevelSettingsStore.PLAYERBOTS_KEY, maxPlayerLevel)
    )
}

internal fun mergeRealmServerConfig(baseline: String, saved: String?): String {
    if (saved == null) return baseline
    val assignment = Regex("""^\s*([A-Za-z][A-Za-z0-9_.]*)\s*=""")
    val savedLines = saved.lineSequence().mapNotNull { line ->
        assignment.find(line)?.groupValues?.get(1)?.let { it to line }
    }.toMap()
    val known = mutableSetOf<String>()
    val merged = baseline.lineSequence().map { line ->
        val key = assignment.find(line)?.groupValues?.get(1)
        if (key == null) line else {
            known.add(key)
            savedLines[key] ?: line
        }
    }.toMutableList()
    merged.addAll(savedLines.filterKeys { it !in known }.values)
    return merged.joinToString("\n")
}

internal fun setRealmConfigInteger(text: String, key: String, value: Int): String {
    require(key.matches(Regex("""[A-Za-z][A-Za-z0-9_.]*"""))) { "Invalid realm config key: $key" }
    require(value in RealmMaxPlayerLevelSettingsStore.MIN_PLAYER_LEVEL..RealmMaxPlayerLevelSettingsStore.MAX_PLAYER_LEVEL) {
        "Maximum player level must be between ${RealmMaxPlayerLevelSettingsStore.MIN_PLAYER_LEVEL} and ${RealmMaxPlayerLevelSettingsStore.MAX_PLAYER_LEVEL}"
    }
    var matches = 0
    val assignment = Regex("""^(\s*${Regex.escape(key)}\s*=\s*).*$""")
    val updated = text.lineSequence().map { line ->
        val match = assignment.matchEntire(line)
        if (match == null) line else {
            matches++
            match.groupValues[1] + value
        }
    }.toList()
    check(matches == 1) { "Expected exactly one $key setting, found $matches" }
    return updated.joinToString("\n")
}

internal fun setRealmConfigString(text: String, key: String, value: String): String {
    require(key.matches(Regex("""[A-Za-z][A-Za-z0-9_.]*"""))) { "Invalid realm config key: $key" }
    val escaped = value.replace("\\", "\\\\").replace("\"", "\\\"")
    var matches = 0
    val assignment = Regex("""^(\s*${Regex.escape(key)}\s*=\s*).*$""")
    val updated = text.lineSequence().map { line ->
        val match = assignment.matchEntire(line)
        if (match == null) line else {
            matches++
            match.groupValues[1] + "\"$escaped\""
        }
    }.toList()
    check(matches == 1) { "Expected exactly one $key setting, found $matches" }
    return updated.joinToString("\n") + "\n"
}

internal fun replaceBundledRealmSql(destination: File, copyAssets: (File) -> Unit) {
    // SQL assets are disposable; merging retains migrations moved into archive by core updates.
    check(!destination.exists() || destination.deleteRecursively()) {
        "Could not remove outdated bundled SQL at ${destination.absolutePath}"
    }
    check(destination.mkdirs()) {
        "Could not create bundled SQL directory at ${destination.absolutePath}"
    }
    copyAssets(destination)
}
