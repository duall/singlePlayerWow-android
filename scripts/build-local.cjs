const { spawnSync } = require("node:child_process");
const { existsSync, statSync } = require("node:fs");
const path = require("node:path");

const root = path.resolve(__dirname, "..");

function run(command, args, options = {}) {
  const result = spawnSync(command, args, { cwd: root, stdio: "inherit", ...options });
  if (result.error) throw new Error(`Could not run ${command}: ${result.error.message}`);
  if (result.status !== 0) {
    throw new Error(`${command} failed (${result.signal || `exit ${result.status}`})`);
  }
}

function build({ checkOnly = false, apkOnly = false, serverOnly = false, platform = process.platform, execute = run } = {}) {
  if (platform !== "win32") {
    throw new Error("This local build command currently supports Windows.");
  }
  if (checkOnly && apkOnly) throw new Error("--check and --apk-only cannot be combined.");
  if (serverOnly && apkOnly) throw new Error("--server-only and --apk-only cannot be combined.");

  execute("python", ["--version"]);
  if (!serverOnly) {
    execute("py", ["-3.10", "--version"]);
    execute("java", ["-version"]);
  }

  if (!apkOnly) {
    // --cd accepts the Windows workspace path, including spaces, without shell interpolation.
    const nativeArgs = ["--cd", root, "--exec", "bash", "scripts/build-local-native.sh",
      ...(serverOnly ? ["--server-only"] : [])];
    execute("wsl.exe", [...nativeArgs, "--check"]);
    if (checkOnly) {
      console.log("[build] Prerequisites checked; no downloads or builds performed.");
      return;
    }

    console.log("[build] Staging the pinned Pocket Realm database provider...");
    execute("python", [path.join(root, "tools", "stage-pocket-realm-mariadb.py")]);
    console.log("[build] Building native dependencies and AzerothCore from local module sources...");
    execute("wsl.exe", nativeArgs);
    if (serverOnly) {
      console.log("[build] Server runtime ready. Run npm run build:apk to package it into an APK.");
      return;
    }
  } else {
    console.log("[build] Using existing native runtimes; server source changes require npm run build:server or npm run build.");
  }
  console.log("[build] Building the Android debug APK...");
  const wrapper = path.join(root, "android", "gradlew.bat");
  execute(process.env.ComSpec || "cmd.exe", ["/d", "/s", "/c", `""${wrapper}" :app:assembleDebug"`], {
    cwd: path.join(root, "android"),
    windowsVerbatimArguments: true
  });
  const apk = path.join(root, "android", "app", "build", "outputs", "apk", "debug", "app-debug.apk");
  if (!existsSync(apk) || statSync(apk).size === 0) {
    throw new Error(`Build finished without a non-empty APK: ${apk}`);
  }
  console.log(`[build] APK ready: ${apk}`);
}

if (require.main === module) {
  try {
    const args = process.argv.slice(2);
    if (args.some(arg => arg !== "--check" && arg !== "--apk-only" && arg !== "--server-only")) {
      throw new Error("Usage: npm run build [-- --check], npm run build:server [-- --check], or npm run build:apk");
    }
    build({ checkOnly: args.includes("--check"), apkOnly: args.includes("--apk-only"),
      serverOnly: args.includes("--server-only") });
  } catch (error) {
    console.error(`[build] ${error.message}`);
    process.exitCode = 1;
  }
}

module.exports = { build };
