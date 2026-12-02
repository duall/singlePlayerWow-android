package com.denartes.bygdoketernal

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.collectIsDraggedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.imageResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.draw.scale
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.denartes.bygdoketernal.realm.ComponentStatus
import com.denartes.bygdoketernal.realm.ConsoleComponent
import com.denartes.bygdoketernal.realm.ConsoleLogEntry
import com.denartes.bygdoketernal.realm.RealmAccount
import com.denartes.bygdoketernal.realm.RealmForegroundService
import com.denartes.bygdoketernal.realm.RealmNetworkSettings
import com.denartes.bygdoketernal.realm.RealmNetworkSettingsStore
import com.denartes.bygdoketernal.realm.RealmPhase
import com.denartes.bygdoketernal.realm.RealmRuntime
import com.denartes.bygdoketernal.realm.RealmEra
import com.denartes.bygdoketernal.realm.RealmMods
import com.denartes.bygdoketernal.realm.RealmPaths
import com.denartes.bygdoketernal.realm.RealmProgression
import com.denartes.bygdoketernal.realm.realmModConfigStore
import com.denartes.bygdoketernal.realm.RealmSetupStore
import com.denartes.bygdoketernal.realm.isValidRealmAddress
import com.denartes.bygdoketernal.realm.isValidRealmName
import com.denartes.bygdoketernal.realm.visibleConsoleEntries
import java.io.File
import java.io.IOException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private val RealmGold = Color(0xFFE0B44F)
private val RealmBackground = Color(0xFF070C10)
private val RealmSurface = Color(0xFF0D151B)
private val RealmSurfaceRaised = Color(0xFF111D25)
private val RealmOutline = Color(0xFF1C2B34)
private val RealmMuted = Color(0xFF91A5B3)
private val ParchmentInk = Color(0xFF39200F)
private val LeatherText = Color(0xFFEAD5B0)

class MainActivity : ComponentActivity() {
    private val notificationPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { /* no-op: notification is optional */ }
    private val importArchiveLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) startRealmImport(uri)
        }
    private val exportArchiveLauncher =
        registerForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri ->
            if (uri != null) {
                startForegroundService(Intent(this, RealmForegroundService::class.java)
                    .setAction(RealmForegroundService.ACTION_EXPORT_REALM)
                    .setData(uri)
                    .addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION))
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        window.attributes = window.attributes.apply {
            layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        WindowCompat.getInsetsController(window, window.decorView).apply {
            systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            hide(WindowInsetsCompat.Type.systemBars())
        }
        requestNotificationPermissionIfNeeded()
        val networkSettingsStore = RealmNetworkSettingsStore(this)
        val savedNetworkSettings = networkSettingsStore.load()
        RealmRuntime.setNetworkSettings(savedNetworkSettings)
        val setupStore = RealmSetupStore(this)
        RealmRuntime.setSetupComplete(setupStore.isComplete(), setupStore.realmName())
        setContent {
            MaterialTheme(
                colorScheme = darkColorScheme(
                    primary = RealmGold,
                    onPrimary = Color(0xFF211707),
                    secondary = Color(0xFF72B8E9),
                    background = RealmBackground,
                    surface = RealmSurface,
                    surfaceVariant = RealmSurfaceRaised,
                    onSurface = Color(0xFFE6EDF2),
                    onSurfaceVariant = RealmMuted,
                    outline = RealmOutline,
                    error = Color(0xFFCF6559)
                ),
                typography = RealmTypography
            ) {
                Surface(modifier = Modifier.fillMaxSize(), color = RealmBackground) {
                    Box(modifier = Modifier.fillMaxSize().windowInsetsPadding(
                        WindowInsets.safeDrawing.only(WindowInsetsSides.Horizontal + WindowInsetsSides.Bottom)
                    )) {
                        val state by RealmRuntime.state.collectAsState()
                        val setupComplete by RealmRuntime.setupComplete.collectAsState()
                        val restoreRevision by RealmRuntime.restoreRevision.collectAsState()
                        key(restoreRevision) {
                            if (setupComplete) DashboardScreen(
                                onStart = {
                                    RealmRuntime.beginStart()
                                    startForegroundService(
                                        Intent(this@MainActivity, RealmForegroundService::class.java)
                                            .setAction(RealmForegroundService.ACTION_START_REALM)
                                    )
                                },
                                onStop = {
                                    startService(
                                        Intent(this@MainActivity, RealmForegroundService::class.java)
                                            .setAction(RealmForegroundService.ACTION_STOP)
                                    )
                                },
                                onConsoleCommand = { command ->
                                    sendRealmAction(RealmForegroundService.ACTION_CONSOLE_COMMAND) {
                                        putExtra(RealmForegroundService.EXTRA_COMMAND, command)
                                    }
                                },
                                onRefreshAccounts = {
                                    sendRealmAction(RealmForegroundService.ACTION_REFRESH_ACCOUNTS)
                                },
                                onCreateAccount = { username, password, makeGm ->
                                    sendRealmAction(RealmForegroundService.ACTION_CREATE_ACCOUNT) {
                                        putExtra(RealmForegroundService.EXTRA_USERNAME, username)
                                        putExtra(RealmForegroundService.EXTRA_PASSWORD, password)
                                        putExtra(RealmForegroundService.EXTRA_GM, makeGm)
                                    }
                                },
                                onSetAccountGmLevel = { username, gmLevel ->
                                    sendRealmAction(RealmForegroundService.ACTION_SET_ACCOUNT_GM_LEVEL) {
                                        putExtra(RealmForegroundService.EXTRA_USERNAME, username)
                                        putExtra(RealmForegroundService.EXTRA_GM_LEVEL, gmLevel)
                                    }
                                },
                                onLoadNetworkSettings = {
                                    sendRealmAction(RealmForegroundService.ACTION_LOAD_NETWORK_SETTINGS)
                                },
                                onSaveNetworkSettings = { realmAddress, localAddress ->
                                    if (!RealmRuntime.state.value.isBusy) {
                                        networkSettingsStore.save(
                                            RealmNetworkSettings(realmAddress, localAddress)
                                        )
                                        RealmRuntime.setNetworkSettings(RealmNetworkSettings(realmAddress, localAddress))
                                    }
                                },
                                onApplyNetworkSettings = { realmAddress, localAddress ->
                                    sendRealmAction(RealmForegroundService.ACTION_SAVE_NETWORK_SETTINGS) {
                                        putExtra(RealmForegroundService.EXTRA_REALM_ADDRESS, realmAddress)
                                        putExtra(RealmForegroundService.EXTRA_LOCAL_ADDRESS, localAddress)
                                    }
                                },
                                onImportRealm = ::chooseRealmImport,
                                onExportRealm = {
                                    exportArchiveLauncher.launch("bygdok-realm-${java.time.LocalDate.now()}.zip")
                                }
                            ) else Box(modifier = Modifier.safeDrawingPadding()) {
                                InitialSetupScreen(
                                state = state,
                                onStartDatabase = {
                                    RealmRuntime.beginDatabaseOnlyStart()
                                    sendRealmAction(RealmForegroundService.ACTION_START_DATABASE_ONLY)
                                },
                                onComplete = { realmName, realmAddress, localAddress, username, password ->
                                    sendRealmAction(RealmForegroundService.ACTION_COMPLETE_INITIAL_SETUP) {
                                        putExtra(RealmForegroundService.EXTRA_REALM_NAME, realmName)
                                        putExtra(RealmForegroundService.EXTRA_REALM_ADDRESS, realmAddress)
                                        putExtra(RealmForegroundService.EXTRA_LOCAL_ADDRESS, localAddress)
                                        putExtra(RealmForegroundService.EXTRA_USERNAME, username)
                                        putExtra(RealmForegroundService.EXTRA_PASSWORD, password)
                                    }
                                },
                                onImportRealm = ::chooseRealmImport
                                )
                            }
                        }
                    }
                }
            }
        }
    }

    private fun requestNotificationPermissionIfNeeded() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return
        val granted = ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) ==
            PackageManager.PERMISSION_GRANTED
        if (!granted) {
            notificationPermissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }

    private fun sendRealmAction(action: String, configure: Intent.() -> Unit = {}) {
        val intent = Intent(this, RealmForegroundService::class.java)
            .setAction(action)
            .apply(configure)
        startService(intent)
    }

    private fun chooseRealmImport() {
        android.app.AlertDialog.Builder(this)
            .setTitle("Restore realm backup?")
            .setMessage("A full backup replaces the entire stopped realm, saved settings, AI models and imported drivers. " +
                "Export your current realm first. Only restore a backup you trust.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Choose backup") { _, _ -> launchRealmImportPicker() }
            .show()
    }

    private fun launchRealmImportPicker() {
        importArchiveLauncher.launch(
            arrayOf(
                "application/zip",
                "application/x-zip-compressed",
                "application/gzip",
                "application/x-gzip",
                "application/x-tar",
                "application/octet-stream"
            )
        )
    }

    private fun startRealmImport(uri: Uri) {
        val intent = Intent(this, RealmForegroundService::class.java)
            .setAction(RealmForegroundService.ACTION_IMPORT_REALM)
            .setData(uri)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        startForegroundService(intent)
    }
}

@Composable
private fun InitialSetupScreen(
    state: com.denartes.bygdoketernal.realm.RealmState,
    onStartDatabase: () -> Unit,
    onComplete: (String, String, String, String, String) -> Unit,
    onImportRealm: () -> Unit
) {
    val networkSettings by RealmRuntime.networkSettings.collectAsState()
    val logLines by RealmRuntime.logLines.collectAsState()
    var realmName by rememberSaveable { mutableStateOf("") }
    var realmAddress by rememberSaveable { mutableStateOf(networkSettings.realmAddress) }
    var localAddress by rememberSaveable { mutableStateOf(networkSettings.localAddress) }
    var username by rememberSaveable { mutableStateOf("") }
    var password by rememberSaveable { mutableStateOf("") }
    val lastSetupMessage = logLines.lastOrNull { it.startsWith("[setup]") || it.startsWith("[import]") }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 24.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Text("BYGDOK ETERNAL", style = MaterialTheme.typography.headlineMedium)
        Text("First-run setup", style = MaterialTheme.typography.titleLarge)
        if (state.database != ComponentStatus.RUNNING) {
            Text(statusLabel(state.database), style = MaterialTheme.typography.bodyMedium)
            Button(
                onClick = onStartDatabase,
                enabled = !state.isBusy,
                modifier = Modifier.fillMaxWidth().height(54.dp)
            ) {
                if (state.isBusy) {
                    CircularProgressIndicator(
                        modifier = Modifier.height(20.dp),
                        color = MaterialTheme.colorScheme.onPrimary.copy(alpha = 0.65f),
                        strokeWidth = 2.dp
                    )
                    Spacer(modifier = Modifier.width(10.dp))
                    Text(phaseLabel(state.phase))
                } else {
                    Text("START MARIADB")
                }
            }
            OutlinedButton(
                onClick = onImportRealm,
                enabled = !state.isBusy,
                modifier = Modifier.fillMaxWidth()
            ) { Text("IMPORT EXISTING REALM") }
            Text("For a fresh-install restore, import your full backup before starting MariaDB.")
        } else {
            OutlinedTextField(
                value = realmName,
                onValueChange = { realmName = it },
                label = { Text("Realm name") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
            OutlinedTextField(
                value = realmAddress,
                onValueChange = { realmAddress = it },
                label = { Text("Realm address") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
            OutlinedTextField(
                value = localAddress,
                onValueChange = { localAddress = it },
                label = { Text("Local address") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
            OutlinedTextField(
                value = username,
                onValueChange = { username = it },
                label = { Text("Initial GM username") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
            OutlinedTextField(
                value = password,
                onValueChange = { password = it },
                label = { Text("Initial GM password") },
                supportingText = { Text("3-16 printable ASCII characters") },
                singleLine = true,
                visualTransformation = PasswordVisualTransformation(),
                modifier = Modifier.fillMaxWidth()
            )
            Button(
                onClick = {
                    onComplete(realmName.trim(), realmAddress.trim(), localAddress.trim(), username.trim(), password)
                },
                enabled = !state.isBusy &&
                    isValidRealmName(realmName.trim()) &&
                    isValidRealmAddress(realmAddress.trim()) &&
                    isValidRealmAddress(localAddress.trim()) &&
                    username.trim().matches(Regex("[A-Za-z0-9_]{3,16}")) &&
                    password.length in 3..16 && password.all { it.code in 33..126 },
                modifier = Modifier.fillMaxWidth().height(54.dp)
            ) {
                if (state.isBusy) {
                    CircularProgressIndicator(
                        modifier = Modifier.height(20.dp),
                        color = MaterialTheme.colorScheme.onPrimary.copy(alpha = 0.65f),
                        strokeWidth = 2.dp
                    )
                    Spacer(modifier = Modifier.width(10.dp))
                    Text("Saving setup...")
                } else {
                    Text("SAVE SETUP AND CREATE GM")
                }
            }
        }
        if (lastSetupMessage != null) {
            Text(lastSetupMessage, style = MaterialTheme.typography.bodySmall)
        }
    }
}

@Composable
private fun DashboardScreen(
    onStart: () -> Unit,
    onStop: () -> Unit,
    onConsoleCommand: (String) -> Unit,
    onRefreshAccounts: () -> Unit,
    onCreateAccount: (String, String, Boolean) -> Unit,
    onSetAccountGmLevel: (String, Int) -> Unit,
    onLoadNetworkSettings: () -> Unit,
    onSaveNetworkSettings: (String, String) -> Unit,
    onApplyNetworkSettings: (String, String) -> Unit,
    onImportRealm: () -> Unit,
    onExportRealm: () -> Unit
) {
    val state by RealmRuntime.state.collectAsState()
    val logLines by RealmRuntime.logLines.collectAsState()
    val consoleLogEntries by RealmRuntime.consoleLogEntries.collectAsState()
    val accounts by RealmRuntime.accounts.collectAsState()
    val networkSettings by RealmRuntime.networkSettings.collectAsState()
    val botAccountState by RealmRuntime.botAccounts.collectAsState()
    var selectedTab by rememberSaveable { mutableStateOf(0) }
    var unsavedMods by rememberSaveable { mutableStateOf(false) }
    var rotationEditorVisible by rememberSaveable { mutableStateOf(false) }
    val tabState = rememberSaveableStateHolder()

    LaunchedEffect(state.database) {
        if (state.database == ComponentStatus.RUNNING) onLoadNetworkSettings()
    }
    LaunchedEffect(state.worldserver) {
        if (state.worldserver == ComponentStatus.RUNNING) onRefreshAccounts()
    }

    var configPage by rememberSaveable { mutableStateOf("") }
    var pendingTab by remember { mutableStateOf<Int?>(null) }

    fun selectTab(index: Int) {
        if (selectedTab == 2 && index != 2 && unsavedMods) {
            pendingTab = index
            return
        }
        selectedTab = index
        if (index == 3) configPage = ""
    }

    pendingTab?.let { destination ->
        AlertDialog(
            onDismissRequest = { pendingTab = null },
            title = { Text("Unsaved changes") },
            text = { Text("Save your changes in Mods before leaving, or discard the current draft.") },
            confirmButton = {
                TextButton(onClick = {
                    tabState.removeState("mods")
                    unsavedMods = false
                    pendingTab = null
                    selectedTab = destination
                    rotationEditorVisible = false
                    if (destination == 3) configPage = ""
                }) { Text("Discard and leave") }
            },
            dismissButton = { TextButton(onClick = { pendingTab = null }) { Text("Stay and save") } }
        )
    }

    fun openConfigPage(page: String) {
        configPage = page
        if (page == "accounts" && state.worldserver == ComponentStatus.RUNNING) onRefreshAccounts()
        if (page == "network" && state.database == ComponentStatus.RUNNING) onLoadNetworkSettings()
    }

    androidx.activity.compose.BackHandler(enabled = selectedTab == 3 && configPage.isNotEmpty()) {
        configPage = ""
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(RealmBackground)
    ) {
        Box(modifier = Modifier.fillMaxWidth()) {
            Image(
                painter = painterResource(R.drawable.bg_topbar),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.matchParentSize()
            )
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .windowInsetsPadding(WindowInsets.safeDrawing.only(WindowInsetsSides.Top))
                    .padding(start = 18.dp, end = 8.dp, top = 12.dp, bottom = 20.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Image(
                    painter = painterResource(R.drawable.icon),
                    contentDescription = null,
                    contentScale = ContentScale.Fit,
                    modifier = Modifier.size(48.dp)
                )
                Column(modifier = Modifier.weight(1f).padding(start = 12.dp)) {
                    RealmGoldText("BYGDOK", fontSize = 44.sp)
                }
            }
        }
        Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
            Image(
                painter = painterResource(R.drawable.bg_content),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.matchParentSize()
            )
            val panelModifier = Modifier
                .fillMaxSize()
                .padding(horizontal = 12.dp, vertical = 10.dp)
                .padding(horizontal = 12.dp, vertical = 10.dp)
            when (selectedTab) {
                1 -> Column(panelModifier, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    ConsolePanel(
                        logEntries = consoleLogEntries,
                        enabled = state.worldserver == ComponentStatus.RUNNING,
                        databaseStatus = state.database,
                        authStatus = state.authserver,
                        worldStatus = state.worldserver,
                        ollamaStatus = state.ollama,
                        onSend = onConsoleCommand,
                        modifier = Modifier.weight(1f)
                    )
                }
                2 -> Column(panelModifier, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    tabState.SaveableStateProvider("mods") {
                        ModsScreen(
                            editable = state.canEditMods,
                            onEditingChanged = { unsavedMods = it },
                            onRotationEditorChanged = { rotationEditorVisible = it },
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
                3 -> Column(panelModifier, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (configPage.isNotEmpty()) {
                        ScreenBanner(
                            when (configPage) {
                                "accounts" -> "ACCOUNTS"
                                "network" -> "NETWORK"
                                "backups" -> "BACKUPS"
                                else -> ""
                            }
                        )
                    }
                    when (configPage) {
                        "accounts" -> AccountsPanel(
                            accounts = accounts,
                            enabled = state.worldserver == ComponentStatus.RUNNING,
                            onRefresh = onRefreshAccounts,
                            onCreate = onCreateAccount,
                            onSetGmLevel = onSetAccountGmLevel,
                            modifier = Modifier.weight(1f)
                        )
                        "network" -> NetworkPanel(
                            settings = networkSettings,
                            databaseRunning = state.database == ComponentStatus.RUNNING,
                            onReload = onLoadNetworkSettings,
                            onSave = { realmAddress, localAddress ->
                                onSaveNetworkSettings(realmAddress, localAddress)
                                if (state.database == ComponentStatus.RUNNING) {
                                    onApplyNetworkSettings(realmAddress, localAddress)
                                }
                            },
                            modifier = Modifier.weight(1f)
                        )
                        "backups" -> ImportRealmPanel(
                            logLines = logLines,
                            enabled = state.canBackup && !botAccountState.busy && !unsavedMods,
                            onImport = onImportRealm,
                            onExport = onExportRealm,
                            modifier = Modifier.weight(1f)
                        )
                        else -> ConfigMenu(
                            onOpen = { page ->
                                if (page == "server" || page == "ai") selectTab(2) else openConfigPage(page)
                            },
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
                else -> OverviewPanel(
                    state = state,
                    managementBusy = botAccountState.busy,
                    onStart = { if (!botAccountState.busy) { if (unsavedMods) selectTab(2) else onStart() } },
                    onStop = { if (!botAccountState.busy) onStop() },
                    modifier = Modifier.fillMaxSize()
                )
            }
        }
        Box(modifier = Modifier.fillMaxWidth()) {
            Image(
                painter = painterResource(R.drawable.bg_navbar),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.matchParentSize()
            )
            Row(
                modifier = Modifier.fillMaxWidth().selectableGroup().padding(horizontal = 2.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                listOf("⌂" to "Home", ">_" to "Console", "✦" to "Mods", "⚙" to "Config")
                    .forEachIndexed { index, (icon, label) ->
                        val selected = selectedTab == index
                        Column(
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 48.dp)
                                .selectable(selected = selected, role = Role.Tab, onClick = { selectTab(index) })
                                .padding(horizontal = 1.dp, vertical = 4.dp),
                            horizontalAlignment = Alignment.CenterHorizontally,
                            verticalArrangement = Arrangement.Center
                        ) {
                            Text(
                                icon,
                                modifier = Modifier.clearAndSetSemantics {},
                                color = if (selected) RealmGold else LeatherText,
                                style = MaterialTheme.typography.titleLarge
                            )
                            Text(label, color = if (selected) RealmGold else LeatherText,
                                style = MaterialTheme.typography.labelSmall, textAlign = TextAlign.Center)
                        }
                    }
            }
        }
    }
}

@Composable
private fun NetworkPanel(
    settings: RealmNetworkSettings,
    databaseRunning: Boolean,
    onReload: () -> Unit,
    onSave: (String, String) -> Unit,
    modifier: Modifier = Modifier
) {
    var realmAddress by rememberSaveable { mutableStateOf(settings.realmAddress) }
    var localAddress by rememberSaveable { mutableStateOf(settings.localAddress) }

    LaunchedEffect(settings) {
        realmAddress = settings.realmAddress
        localAddress = settings.localAddress
    }

    Column(modifier = modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        OutlinedTextField(
            value = realmAddress,
            onValueChange = { realmAddress = it },
            label = { Text("Realm address") },
            supportingText = { Text("Address returned to clients outside the local subnet") },
            singleLine = true,
            modifier = Modifier.fillMaxWidth()
        )
        OutlinedTextField(
            value = localAddress,
            onValueChange = { localAddress = it },
            label = { Text("Local address") },
            supportingText = { Text("Address returned to clients on the local subnet") },
            singleLine = true,
            modifier = Modifier.fillMaxWidth()
        )
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(
                onClick = { onSave(realmAddress.trim(), localAddress.trim()) },
                enabled = isValidRealmAddress(realmAddress.trim()) && isValidRealmAddress(localAddress.trim()),
                modifier = Modifier.weight(1f)
            ) { Text("Save addresses") }
            OutlinedButton(onClick = onReload, enabled = databaseRunning) { Text("Reload") }
        }
        Text(
            if (databaseRunning) {
                "Saved addresses apply to new login sessions."
            } else {
                "Saved for next start; clients receive the addresses after the realm starts."
            },
            style = MaterialTheme.typography.bodySmall
        )
    }
}

@Composable
private fun OverviewPanel(
    state: com.denartes.bygdoketernal.realm.RealmState,
    managementBusy: Boolean,
    onStart: () -> Unit,
    onStop: () -> Unit,
    modifier: Modifier = Modifier
) {
    val context = LocalContext.current.applicationContext
    var era by remember { mutableStateOf<RealmEra?>(null) }
    var eraMessage by remember { mutableStateOf("Loading realm progression...") }
    LaunchedEffect(state.worldserver, state.phase) {
        try {
            val current = withContext(Dispatchers.IO) {
                val config = if (state.worldserver == ComponentStatus.RUNNING) {
                    File(RealmPaths(context).modulesConfigDir, RealmMods.individualProgression.configFile).readText()
                } else {
                    realmModConfigStore(context).load(RealmMods.individualProgression)
                }
                RealmProgression.fromConfig(config)
            }
            era = current
            eraMessage = if (current == null) "Realm-wide progression is disabled" else ""
        } catch (error: IOException) {
            era = null
            eraMessage = "Realm progression unavailable: ${error.message}"
            Log.e("RealmProgression", eraMessage, error)
        } catch (error: IllegalArgumentException) {
            era = null
            eraMessage = "Invalid realm progression configuration: ${error.message}"
            Log.e("RealmProgression", eraMessage, error)
        } catch (error: IllegalStateException) {
            era = null
            eraMessage = "Realm progression unavailable: ${error.message}"
            Log.e("RealmProgression", eraMessage, error)
        }
    }
    Column(
        modifier = modifier
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        val tierBorder = ImageBitmap.imageResource(R.drawable.border_tierart)
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(with(LocalDensity.current) { 480.toDp() })
                .artworkShadow(tierBorder)
        ) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(6.dp)
                    .clip(RoundedCornerShape(24.dp))
            ) {
                era?.artwork?.let { artwork ->
                    Image(
                        painter = painterResource(artwork),
                        contentDescription = null,
                        contentScale = ContentScale.Crop,
                        modifier = Modifier.fillMaxSize()
                    )
                }
                Box(
                    modifier = Modifier.fillMaxSize().background(
                        Brush.verticalGradient(listOf(Color.Transparent, Color(0xCC000000)))
                    )
                )
                val currentEra = era
                if (currentEra != null) {
                    RealmGoldText(
                        text = currentEra.label,
                        modifier = Modifier.align(Alignment.BottomStart).padding(16.dp),
                        fontSize = 24.sp
                    )
                } else {
                    Text(
                        eraMessage,
                        modifier = Modifier.align(Alignment.BottomStart).padding(16.dp),
                        color = Color.White,
                        style = MaterialTheme.typography.headlineSmall,
                        fontWeight = FontWeight.Bold
                    )
                }
            }
            Image(
                bitmap = tierBorder,
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.matchParentSize()
            )
        }
        val statusBackground = ImageBitmap.imageResource(R.drawable.bg_status)
        BoxWithConstraints(modifier = Modifier.fillMaxWidth()) {
            val indicatorSize = (maxWidth * (15f / 448f)).coerceIn(8.dp, 20.dp)
            val minimumPanelHeight = maxWidth * (128f / 448f)
            Image(
                bitmap = statusBackground,
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.matchParentSize().artworkShadow(statusBackground)
            )
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(min = minimumPanelHeight)
                    .padding(horizontal = 12.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                ComponentIndicator("Database", state.database, indicatorSize, Modifier.weight(1f))
                ComponentIndicator("Auth", state.authserver, indicatorSize, Modifier.weight(1f))
                ComponentIndicator("World", state.worldserver, indicatorSize, Modifier.weight(1f))
                ComponentIndicator("Ollama", state.ollama, indicatorSize, Modifier.weight(1f))
            }
        }
        ServerControlButton(
            running = state.isRunning,
            busy = state.isBusy,
            managementBusy = managementBusy,
            busyLabel = phaseLabel(state.phase),
            onStart = onStart,
            onStop = onStop
        )
        if (!state.isRunning && state.database == ComponentStatus.RUNNING) {
            TextButton(
                onClick = onStop,
                enabled = !state.isBusy && !managementBusy,
                colors = ButtonDefaults.textButtonColors(contentColor = ParchmentInk)
            ) {
                Text("Stop database")
            }
        }
        val performanceBackground = ImageBitmap.imageResource(R.drawable.bg_perfmon)
        Image(
            bitmap = performanceBackground,
            contentDescription = null,
            modifier = Modifier.fillMaxWidth()
                .aspectRatio(performanceBackground.width.toFloat() / performanceBackground.height)
                .artworkShadow(performanceBackground)
        )
    }
}

@Composable
private fun ServerControlButton(
    running: Boolean,
    busy: Boolean,
    managementBusy: Boolean,
    busyLabel: String,
    onStart: () -> Unit,
    onStop: () -> Unit
) {
    val enabled = !busy && !managementBusy
    val background = ImageBitmap.imageResource(serverControlBackground(running, enabled))
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .heightIn(min = 58.dp)
            .clickable(enabled = enabled, role = Role.Button, onClick = if (running) onStop else onStart),
        contentAlignment = Alignment.Center
    ) {
        Image(
            bitmap = background,
            contentDescription = null,
            modifier = Modifier.fillMaxWidth().aspectRatio(background.width.toFloat() / background.height)
                .artworkShadow(background)
        )
        Row(
            modifier = Modifier.padding(horizontal = 40.dp, vertical = 16.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically
        ) {
            if (busy) {
                CircularProgressIndicator(
                    modifier = Modifier.width(20.dp).height(20.dp),
                    color = Color.White,
                    strokeWidth = 2.dp
                )
                Spacer(modifier = Modifier.width(10.dp))
            }
            RealmGoldText(
                if (busy) busyLabel else if (running) "STOP SERVER" else "START SERVER",
                fontSize = 18.sp,
                textAlign = TextAlign.Center
            )
        }
    }
}

internal fun serverControlBackground(running: Boolean, enabled: Boolean): Int = when {
    !enabled -> R.drawable.btn_disabled
    running -> R.drawable.btn_red
    else -> R.drawable.btn_green
}

@Composable
private fun ComponentIndicator(
    label: String,
    status: ComponentStatus,
    indicatorSize: androidx.compose.ui.unit.Dp,
    modifier: Modifier = Modifier
) {
    val startingPulse = rememberInfiniteTransition(label = "${label}StartingPulse")
    val pulseScale = if (status == ComponentStatus.STARTING) {
        startingPulse.animateFloat(
            initialValue = 0.82f,
            targetValue = 1.12f,
            animationSpec = infiniteRepeatable(tween(700), RepeatMode.Reverse)
        ).value
    } else 1f

    val gemstoneColor = when (status) {
        ComponentStatus.RUNNING -> Color(0xFF58D68D)
        ComponentStatus.STARTING -> Color(0xFFF6D765)
        ComponentStatus.FAILED -> Color(0xFFC95A4B)
        else -> Color(0xFF7E8C92)
    }
    val gemstoneBorder = when (status) {
        ComponentStatus.RUNNING -> Color(0xFFB6F2CE)
        ComponentStatus.STARTING -> Color(0xFFFFF0A6)
        ComponentStatus.FAILED -> Color(0xFFFFA89B)
        else -> Color(0xFFC2C8CA)
    }

    Column(
        modifier = modifier.clearAndSetSemantics { contentDescription = "$label: ${statusLabel(status)}" },
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Box(
            modifier = Modifier
                .size(indicatorSize)
                .scale(pulseScale)
                .rotate(45f)
                .clip(RoundedCornerShape(3.dp))
                .background(gemstoneColor)
                .border(1.dp, gemstoneBorder, RoundedCornerShape(3.dp)),
            contentAlignment = Alignment.Center
        ) {
            Box(
                modifier = Modifier
                    .size(indicatorSize / 3)
                    .background(Color.White.copy(alpha = if (status == ComponentStatus.RUNNING) 0.72f else 0.38f))
                    .border(0.5.dp, gemstoneBorder)
            )
        }
        Text(label, color = ParchmentInk, style = MaterialTheme.typography.labelMedium, textAlign = TextAlign.Center)
    }
}

@Composable
private fun AccountsPanel(
    accounts: List<RealmAccount>,
    enabled: Boolean,
    onRefresh: () -> Unit,
    onCreate: (String, String, Boolean) -> Unit,
    onSetGmLevel: (String, Int) -> Unit,
    modifier: Modifier = Modifier
) {
    var username by rememberSaveable { mutableStateOf("") }
    var password by rememberSaveable { mutableStateOf("") }
    var makeGm by rememberSaveable { mutableStateOf(false) }
    var botManagement by rememberSaveable { mutableStateOf(false) }

    Column(modifier = modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        TextButton(onClick = { botManagement = !botManagement }) {
            Text(if (botManagement) "Back to account creation / GM controls" else "Bot links / Guild Mate exclusions")
        }
        if (botManagement) {
            BotAccountsScreen(Modifier.weight(1f))
            return@Column
        }
        OutlinedTextField(
            value = username,
            onValueChange = { username = it },
            label = { Text("Username") },
            singleLine = true,
            enabled = enabled,
            modifier = Modifier.fillMaxWidth()
        )
        OutlinedTextField(
            value = password,
            onValueChange = { password = it },
            label = { Text("Password") },
            singleLine = true,
            enabled = enabled,
            visualTransformation = PasswordVisualTransformation(),
            modifier = Modifier.fillMaxWidth()
        )
        Row(verticalAlignment = androidx.compose.ui.Alignment.CenterVertically) {
            Checkbox(checked = makeGm, onCheckedChange = { makeGm = it }, enabled = enabled)
            Text("Grant GM level 3")
        }
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(
                onClick = {
                    onCreate(username.trim(), password, makeGm)
                    password = ""
                },
                enabled = enabled && username.length >= 3 && password.length >= 3,
                modifier = Modifier.weight(1f)
            ) { Text("Create account") }
            OutlinedButton(onClick = onRefresh, enabled = enabled) { Text("Refresh") }
        }
        Text("${accounts.size} accounts", style = MaterialTheme.typography.titleMedium)
        LazyColumn(modifier = Modifier.fillMaxSize()) {
            items(accounts, key = { it.id }) { account ->
                Row(
                    modifier = Modifier.fillMaxWidth().padding(vertical = 6.dp),
                    verticalAlignment = androidx.compose.ui.Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(account.username, style = MaterialTheme.typography.bodyLarge)
                        Text("ID ${account.id} · GM ${account.gmLevel}", style = MaterialTheme.typography.bodySmall)
                    }
                    TextButton(
                        onClick = { onSetGmLevel(account.username, if (account.gmLevel >= 3) 0 else 3) },
                        enabled = enabled
                    ) { Text(if (account.gmLevel >= 3) "Remove GM" else "Make GM") }
                }
            }
        }
    }
}

@Composable
private fun ConsolePanel(
    logEntries: List<ConsoleLogEntry>,
    enabled: Boolean,
    databaseStatus: ComponentStatus,
    authStatus: ComponentStatus,
    worldStatus: ComponentStatus,
    ollamaStatus: ComponentStatus,
    onSend: (String) -> Unit,
    modifier: Modifier = Modifier
) {
    var command by rememberSaveable { mutableStateOf("") }
    var frozenEntries by remember { mutableStateOf<List<ConsoleLogEntry>?>(null) }
    val clearedThrough = remember { mutableStateMapOf<ConsoleComponent, Long>() }
    var selectedComponent by rememberSaveable { mutableStateOf(ConsoleComponent.WORLD) }
    var followOutput by remember { mutableStateOf(true) }
    val listState = rememberLazyListState()
    val isDragged by listState.interactionSource.collectIsDraggedAsState()
    val scope = rememberCoroutineScope()
    val clipboardManager = LocalClipboardManager.current
    val visibleLines = visibleConsoleEntries(
        frozenEntries ?: logEntries,
        selectedComponent,
        clearedThrough[selectedComponent] ?: 0L
    )

    LaunchedEffect(isDragged, listState.canScrollForward) {
        if (isDragged) followOutput = !listState.canScrollForward
        else if (!listState.canScrollForward) followOutput = true
    }

    LaunchedEffect(selectedComponent, visibleLines.lastOrNull()?.id, followOutput) {
        if (followOutput && visibleLines.isNotEmpty()) listState.scrollToItem(visibleLines.lastIndex)
    }

    Column(modifier = modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            listOf(
                ConsoleComponent.DATABASE to databaseStatus,
                ConsoleComponent.AUTH to authStatus,
                ConsoleComponent.WORLD to worldStatus,
                ConsoleComponent.OLLAMA to ollamaStatus
            ).forEach { (component, status) ->
                val selected = selectedComponent == component
                val ok = status == ComponentStatus.RUNNING
                val statusColor = when {
                    ok -> Color(0xFF4CAF50)
                    status == ComponentStatus.FAILED -> Color(0xFFC94A40)
                    status == ComponentStatus.STARTING -> Color(0xFFE6C34A)
                    else -> RealmOutline
                }
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .heightIn(min = 54.dp)
                        .clip(RoundedCornerShape(7.dp))
                        .background(if (selected) Color(0xFF2B3F58) else RealmSurface)
                        .border(1.dp, if (selected) RealmGold else statusColor, RoundedCornerShape(7.dp))
                        .clickable(role = Role.Tab) {
                            if (selectedComponent != component) {
                                selectedComponent = component
                                followOutput = true
                            }
                        }
                        .padding(horizontal = 4.dp, vertical = 6.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center
                ) {
                    Text(component.label, color = LeatherText, style = MaterialTheme.typography.labelMedium,
                        fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal)
                    Text(statusLabel(status), color = statusColor, style = MaterialTheme.typography.labelSmall)
                }
            }
        }
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(8.dp))
                .background(RealmSurface)
                .border(1.dp, RealmGold.copy(alpha = 0.65f), RoundedCornerShape(8.dp))
                .padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            val selectedStatus = when (selectedComponent) {
                ConsoleComponent.DATABASE -> databaseStatus
                ConsoleComponent.AUTH -> authStatus
                ConsoleComponent.OLLAMA -> ollamaStatus
                ConsoleComponent.WORLD -> worldStatus
            }
            Text("${selectedComponent.label} Server — ${statusLabel(selectedStatus)}", color = LeatherText,
                style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
        }
        Box(modifier = Modifier.fillMaxWidth().weight(1f)) {
            LazyColumn(
                state = listState,
                modifier = Modifier
                    .fillMaxSize()
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFF05090C))
                    .border(2.dp, RealmGold.copy(alpha = 0.6f), RoundedCornerShape(8.dp))
                    .padding(8.dp)
            ) {
                items(visibleLines, key = { it.id }) { entry ->
                    val color = when {
                        entry.text.contains("[Warn", ignoreCase = true) -> Color(0xFFE6C34A)
                        entry.text.contains("[Error", ignoreCase = true) -> Color(0xFFE5675C)
                        entry.text.contains("[Info", ignoreCase = true) -> Color(0xFF7FD17F)
                        else -> LeatherText
                    }
                    Text(text = entry.text, color = color, style = MaterialTheme.typography.bodySmall)
                }
            }
            if (listState.canScrollForward && visibleLines.isNotEmpty()) {
                Button(
                    onClick = {
                        followOutput = true
                        scope.launch { listState.scrollToItem(visibleLines.lastIndex) }
                    },
                    modifier = Modifier.align(Alignment.BottomEnd).padding(12.dp)
                ) { Text("Jump to bottom") }
            }
        }
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(
                onClick = { frozenEntries = if (frozenEntries == null) logEntries.toList() else null },
                modifier = Modifier.weight(1f)
            ) { Text(if (frozenEntries != null) "Resume" else "Pause") }
            OutlinedButton(
                onClick = { clearedThrough[selectedComponent] = visibleLines.last().id },
                enabled = visibleLines.isNotEmpty(),
                modifier = Modifier.weight(1f)
            ) { Text("Clear") }
            OutlinedButton(
                onClick = {
                    val exportedLog = visibleLines.joinToString("\n") { it.text }
                    clipboardManager.setText(AnnotatedString(exportedLog))
                },
                enabled = visibleLines.isNotEmpty(),
                modifier = Modifier.weight(1f)
            ) { Text("Copy") }
        }
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            OutlinedTextField(
                value = command,
                onValueChange = { command = it.replace("\n", "").replace("\r", "") },
                placeholder = { Text("Enter command (e.g. .gm, .additem, .tele)…") },
                singleLine = true,
                enabled = enabled,
                modifier = Modifier.weight(1f)
            )
            Button(
                onClick = { onSend(command); command = "" },
                enabled = enabled && command.isNotBlank(),
                colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFA3261E), contentColor = Color.White)
            ) { Text("Send") }
        }
    }
}

@Composable
private fun ScreenBanner(title: String, subtitle: String? = null) {
    Column(modifier = Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(6.dp))
                .background(Brush.verticalGradient(listOf(Color(0xFF2F5C8F), Color(0xFF1B3A60))))
                .border(2.dp, RealmGold, RoundedCornerShape(6.dp))
                .padding(vertical = 10.dp),
            contentAlignment = Alignment.Center
        ) {
            RealmGoldText(title, fontSize = MaterialTheme.typography.titleLarge.fontSize)
        }
        if (subtitle != null) {
            Text(subtitle, color = LeatherText, fontStyle = androidx.compose.ui.text.font.FontStyle.Italic,
                style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 4.dp))
        }
    }
}

@Composable
private fun ConfigMenu(onOpen: (String) -> Unit, modifier: Modifier = Modifier) {
    val rows = listOf(
        Triple("accounts", "ACCOUNTS", null),
        Triple("network", "NETWORK", null),
        Triple("backups", "BACKUPS", null),
        Triple("server", "SERVER", null),
        Triple("ai", "AI", null)
    )
    Column(modifier = modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        rows.forEach { (page, title, subtitle) ->
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(min = 64.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFFE8D3A6))
                    .border(1.5.dp, RealmGold, RoundedCornerShape(8.dp))
                    .clickable(role = Role.Button) { onOpen(page) }
                    .padding(horizontal = 14.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(title, color = ParchmentInk, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                }
                Text("›", color = Color(0xFFB8862B), style = MaterialTheme.typography.headlineMedium)
            }
        }
    }
}

@Composable
private fun StatusCard(label: String, status: ComponentStatus) {
    Card(
        modifier = Modifier.fillMaxWidth().realmContentContainer(),
        colors = CardDefaults.cardColors(
            containerColor = MaterialTheme.colorScheme.surfaceVariant
        )
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 18.dp, vertical = 16.dp),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(label, style = MaterialTheme.typography.titleMedium)
            Text(statusLabel(status), style = MaterialTheme.typography.bodyLarge)
        }
    }
}

private fun statusLabel(status: ComponentStatus): String = when (status) {
    ComponentStatus.NOT_CONFIGURED -> "Not configured"
    ComponentStatus.STARTING -> "Starting"
    ComponentStatus.RUNNING -> "Running"
    ComponentStatus.STOPPED -> "Stopped"
    ComponentStatus.FAILED -> "Failed"
}

private fun phaseLabel(phase: RealmPhase): String = when (phase) {
    RealmPhase.STARTING_DATABASE -> "Starting database..."
    RealmPhase.DATABASE_READY -> "MariaDB ready"
    RealmPhase.CONFIGURING_INITIAL_SETUP -> "Saving setup..."
    RealmPhase.IMPORTING_REALM -> "Importing realm..."
    RealmPhase.EXPORTING_REALM -> "Exporting realm..."
    RealmPhase.STARTING_AUTHSERVER -> "Starting authserver..."
    RealmPhase.PREPARING_CLIENT_DATA -> "Preparing client data..."
    RealmPhase.STARTING_WORLDSERVER -> "Starting worldserver..."
    RealmPhase.STOPPING -> "Stopping realm..."
    else -> "Starting realm..."
}

@Composable
private fun ImportRealmPanel(
    logLines: List<String>,
    enabled: Boolean,
    onImport: () -> Unit,
    onExport: () -> Unit,
    modifier: Modifier = Modifier
) {
    val importMessage = logLines.lastOrNull { it.startsWith("[import]") || it.startsWith("[backup]") }
    Column(modifier = modifier.fillMaxSize().verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text("Stop all components and save mod edits first. Export includes every realm database, client data, " +
            "AI models and memories, imported GPU drivers, configurations and saved app settings.")
        Text("Keep the ZIP outside app storage and keep a copy of this APK. Backups contain credentials and " +
            "provider keys and are not encrypted. Large realms need several GB of space.")
        Button(onClick = onExport, enabled = enabled, modifier = Modifier.fillMaxWidth().height(54.dp)) {
            Text("EXPORT FULL REALM")
        }
        Text("Restore replaces the stopped realm after checksum validation. The same MariaDB runtime is required. " +
            "Legacy logical backups remain supported.")
        Button(onClick = onImport, enabled = enabled, modifier = Modifier.fillMaxWidth().height(54.dp)) {
            Text("SELECT BACKUP ARCHIVE")
        }
        if (importMessage != null) Text(importMessage, style = MaterialTheme.typography.bodySmall)
    }
}