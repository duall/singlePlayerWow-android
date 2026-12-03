package com.denartes.bygdoketernal.realm

import android.content.Context
import java.io.File

/** Centralizes the on-device directory layout for the embedded realm runtime. */
class RealmPaths(context: Context) {
    val root: File = File(context.filesDir, "realm")
    val dataDir: File = File(root, "data")
    val sbaRotationDir: File = File(dataDir, "single-button-assistant")
    val clientDataDir: File = File(root, "client-data")
    val etcDir: File = File(root, "etc")
    val binDir: File = File(root, "bin")
    val modulesConfigDir: File = File(etcDir, "modules")
    val logsDir: File = File(root, "logs")
    val sqlDir: File = File(root, "sql")
    val mariadbBaseDir: File = File(root, "mariadb-provider")
    val mariadbLibDir: File = File(mariadbBaseDir, "lib")
    val mariadbCharsetDir: File = File(mariadbBaseDir, "share/mysql/charsets")
    val mariadbTempDir: File = File(context.cacheDir, "mariadb")
    val socketFile: File = File(root, "mysqld.sock")
    val pidFile: File = File(root, "mysqld.pid")

    val authserverConf: File = File(etcDir, "authserver.conf")
    val worldserverConf: File = File(etcDir, "worldserver.conf")

    val nativeLibraryDir: String = context.applicationInfo.nativeLibraryDir

    fun ensureDirectories() {
        for (dir in listOf(root, dataDir, sbaRotationDir, clientDataDir, etcDir, binDir, modulesConfigDir, logsDir, sqlDir, mariadbBaseDir, mariadbLibDir)) {
            dir.mkdirs()
        }
    }
}
