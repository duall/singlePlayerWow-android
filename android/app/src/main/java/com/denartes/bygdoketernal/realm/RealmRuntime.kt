package com.denartes.bygdoketernal.realm

import android.content.Context
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

enum class ComponentStatus {
    NOT_CONFIGURED,
    STARTING,
    RUNNING,
    STOPPED,
    FAILED
}

enum class RealmPhase {
    IDLE,
    STARTING_DATABASE,
    DATABASE_READY,
    CONFIGURING_INITIAL_SETUP,
    IMPORTING_REALM,
    EXPORTING_REALM,
    STARTING_AUTHSERVER,
    PREPARING_CLIENT_DATA,
    STARTING_WORLDSERVER,
    RUNNING,
    STOPPING,
    FAILED
}

data class RealmState(
    val phase: RealmPhase = RealmPhase.IDLE,
    val database: ComponentStatus = ComponentStatus.NOT_CONFIGURED,
    val authserver: ComponentStatus = ComponentStatus.NOT_CONFIGURED,
    val worldserver: ComponentStatus = ComponentStatus.NOT_CONFIGURED,
    val ollama: ComponentStatus = ComponentStatus.NOT_CONFIGURED
) {
    val isRunning: Boolean
        get() = phase == RealmPhase.RUNNING &&
            authserver == ComponentStatus.RUNNING &&
            worldserver == ComponentStatus.RUNNING

    val isBusy: Boolean
        get() = phase == RealmPhase.STOPPING ||
            phase == RealmPhase.STARTING_DATABASE ||
            phase == RealmPhase.CONFIGURING_INITIAL_SETUP ||
            phase == RealmPhase.IMPORTING_REALM ||
            phase == RealmPhase.EXPORTING_REALM ||
            phase == RealmPhase.STARTING_AUTHSERVER ||
            phase == RealmPhase.PREPARING_CLIENT_DATA ||
            phase == RealmPhase.STARTING_WORLDSERVER

    val canEditMods: Boolean
        get() = !isBusy &&
            authserver !in listOf(ComponentStatus.STARTING, ComponentStatus.RUNNING) &&
            worldserver !in listOf(ComponentStatus.STARTING, ComponentStatus.RUNNING)

    val canBackup: Boolean
        get() = !isBusy && listOf(database, authserver, worldserver, ollama)
            .none { it == ComponentStatus.STARTING || it == ComponentStatus.RUNNING }
}

data class RealmAccount(
    val id: Int,
    val username: String,
    val gmLevel: Int
)

data class RealmNetworkSettings(
    val realmAddress: String = "",
    val localAddress: String = ""
)

class RealmNetworkSettingsStore(context: Context) {
    private val preferences = context.getSharedPreferences(PREFERENCES_NAME, Context.MODE_PRIVATE)

    fun load(): RealmNetworkSettings = RealmNetworkSettings(
        realmAddress = preferences.getString(REALM_ADDRESS_KEY, "") ?: "",
        localAddress = preferences.getString(LOCAL_ADDRESS_KEY, "") ?: ""
    )

    fun save(settings: RealmNetworkSettings) {
        preferences.edit()
            .putString(REALM_ADDRESS_KEY, settings.realmAddress)
            .putString(LOCAL_ADDRESS_KEY, settings.localAddress)
            .apply()
    }

    companion object {
        private const val PREFERENCES_NAME = "realm-network-settings"
        private const val REALM_ADDRESS_KEY = "realm-address"
        private const val LOCAL_ADDRESS_KEY = "local-address"
    }
}

class RealmMaxPlayerLevelSettingsStore(private val context: Context) {
    private val paths = RealmPaths(context)
    private val moduleConfigs = realmModConfigStore(context)
    private val worldserverLevel = Regex("""^\s*${WORLD_SERVER_KEY}\s*=\s*"?(\d+)"?\s*(?:#.*)?$""")

    fun load(): Int {
        val text = if (paths.worldserverConf.isFile) {
            paths.worldserverConf.readText()
        } else {
            context.assets.open("worldserver.conf").bufferedReader().use { it.readText() }
        }
        val values = text.lineSequence().mapNotNull { line ->
            worldserverLevel.matchEntire(line)?.groupValues?.get(1)?.toIntOrNull()
        }.toList()
        check(values.size == 1) { "Expected exactly one $WORLD_SERVER_KEY setting, found ${values.size}" }
        val level = values.single()
        require(level in MIN_PLAYER_LEVEL..MAX_PLAYER_LEVEL) {
            "$WORLD_SERVER_KEY must be between $MIN_PLAYER_LEVEL and $MAX_PLAYER_LEVEL"
        }
        return level
    }

    fun save(level: Int) {
        require(level in MIN_PLAYER_LEVEL..MAX_PLAYER_LEVEL) {
            "Maximum player level must be between $MIN_PLAYER_LEVEL and $MAX_PLAYER_LEVEL"
        }
        check(paths.etcDir.isDirectory || paths.etcDir.mkdirs()) {
            "Could not create realm configuration directory"
        }
        val worldserverText = if (paths.worldserverConf.isFile) {
            paths.worldserverConf.readText()
        } else {
            "$WORLD_SERVER_KEY = $DEFAULT_MAX_PLAYER_LEVEL\n"
        }
        paths.worldserverConf.writeText(setRealmConfigInteger(worldserverText, WORLD_SERVER_KEY, level))

        val playerbots = moduleConfigs.load(RealmMods.playerbots)
        moduleConfigs.save(
            RealmMods.playerbots,
            RealmModConfig.replace(playerbots, mapOf(PLAYERBOTS_KEY to level.toString()))
        )
    }

    companion object {
        const val DEFAULT_MAX_PLAYER_LEVEL = 60
        const val MIN_PLAYER_LEVEL = 1
        const val MAX_PLAYER_LEVEL = 80
        const val WORLD_SERVER_KEY = "MaxPlayerLevel"
        const val PLAYERBOTS_KEY = "Playerbots.RandomBotMaxLevel"

    }
}

class RealmSetupStore(context: Context) {
    private val preferences = context.getSharedPreferences(PREFERENCES_NAME, Context.MODE_PRIVATE)

    fun isComplete(): Boolean = preferences.getBoolean(SETUP_COMPLETE_KEY, false)

    fun realmName(): String = preferences.getString(REALM_NAME_KEY, "AzerothCore") ?: "AzerothCore"

    fun markComplete(realmName: String) {
        preferences.edit()
            .putString(REALM_NAME_KEY, realmName)
            .putBoolean(SETUP_COMPLETE_KEY, true)
            .apply()
    }

    companion object {
        private const val PREFERENCES_NAME = "realm-setup"
        private const val SETUP_COMPLETE_KEY = "setup-complete"
        private const val REALM_NAME_KEY = "realm-name"
    }
}

/** In-process shared state between [RealmForegroundService] and the dashboard UI. */
object RealmRuntime {
    private const val MAX_LOG_LINES = 500
    private val modSettingsLock = Any()

    private val _state = MutableStateFlow(RealmState())
    val state = _state.asStateFlow()

    private val logBuffer = ConsoleLogBuffer(MAX_LOG_LINES)
    val logLines = logBuffer.lines
    val consoleLogEntries = logBuffer.entries

    private val _accounts = MutableStateFlow<List<RealmAccount>>(emptyList())
    val accounts = _accounts.asStateFlow()

    private val _networkSettings = MutableStateFlow(RealmNetworkSettings())
    val networkSettings = _networkSettings.asStateFlow()

    private val _setupComplete = MutableStateFlow(false)
    val setupComplete = _setupComplete.asStateFlow()

    private val _realmName = MutableStateFlow("AzerothCore")
    val realmName = _realmName.asStateFlow()

    private val _restoreRevision = MutableStateFlow(0)
    val restoreRevision = _restoreRevision.asStateFlow()

    fun onBackupRestored() {
        _accounts.value = emptyList()
        _botAccounts.value = BotAccountState()
        _restoreRevision.update { it + 1 }
    }

    private val _botAccounts = MutableStateFlow(BotAccountState())
    val botAccounts = _botAccounts.asStateFlow()

    fun setBotAccounts(state: BotAccountState) {
        _botAccounts.value = state
    }

    fun updateState(transform: (RealmState) -> RealmState) {
        synchronized(modSettingsLock) { _state.update(transform) }
    }

    fun editModSettings(action: () -> Unit) {
        synchronized(modSettingsLock) {
            check(_state.value.canEditMods) { "Stop the server before changing mods" }
            action()
        }
    }

    fun setAccounts(accounts: List<RealmAccount>) {
        _accounts.value = accounts
    }

    fun setNetworkSettings(settings: RealmNetworkSettings) {
        _networkSettings.value = settings
    }

    fun setSetupComplete(complete: Boolean, realmName: String = _realmName.value) {
        _realmName.value = realmName
        _setupComplete.value = complete
    }

    fun beginDatabaseOnlyStart() {
        updateState {
            RealmState(
                phase = RealmPhase.STARTING_DATABASE,
                database = ComponentStatus.STARTING
            )
        }
    }

    fun beginStart() {
        updateState {
            RealmState(
                phase = RealmPhase.STARTING_DATABASE,
                database = ComponentStatus.STARTING
            )
        }
    }

    fun resetToDefault() {
        updateState { RealmState() }
    }

    fun failStart(component: ConsoleComponent) {
        updateState {
            it.copy(
                phase = RealmPhase.FAILED,
                database = if (component == ConsoleComponent.DATABASE) ComponentStatus.FAILED else ComponentStatus.STOPPED,
                authserver = if (component == ConsoleComponent.AUTH) ComponentStatus.FAILED else ComponentStatus.STOPPED,
                worldserver = if (component == ConsoleComponent.WORLD) ComponentStatus.FAILED else ComponentStatus.STOPPED,
                ollama = if (it.ollama == ComponentStatus.RUNNING || it.ollama == ComponentStatus.STARTING) {
                    ComponentStatus.STOPPED
                } else it.ollama
            )
        }
    }

    fun appendLog(line: String) {
        logBuffer.append(line)
    }

    fun clearLog(component: ConsoleComponent? = null) {
        logBuffer.clear(component)
    }
}
