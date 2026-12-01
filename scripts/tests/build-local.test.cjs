const assert = require("node:assert/strict");
const { test } = require("node:test");
const { build } = require("../build-local.cjs");

test("preflight checks Python 3.10, Java, and WSL without downloading or building", () => {
  const calls = [];
  build({ platform: "win32", checkOnly: true, execute: (...args) => calls.push(args) });
  assert.deepEqual(calls.map(call => call[0]), ["python", "py", "java", "wsl.exe"]);
  assert.deepEqual(calls[1][1], ["-3.10", "--version"]);
  assert.equal(calls[3][1].at(-1), "--check");
});

test("build orders provider staging, native build, and APK assembly", () => {
  const calls = [];
  // Prevent depending on an existing APK: stop at the final external command.
  assert.throws(() => build({
    platform: "win32",
    execute: (command, args, options) => {
      calls.push({ command, args, options });
      if (calls.length === 7) throw new Error("reached Gradle");
    }
  }), /reached Gradle/);
  assert.equal(calls.length, 7);
  assert.match(calls[4].args[0], /stage-pocket-realm-mariadb\.py$/);
  assert.equal(calls[5].command, "wsl.exe");
  assert.equal(calls[5].args.at(-1), "scripts/build-local-native.sh");
  assert.match(calls[6].args.at(-1), /gradlew\.bat" :app:assembleDebug"$/);
  assert.equal(calls[6].options.windowsVerbatimArguments, true);
});

test("preflight failure stops before downloads or builds", () => {
  let count = 0;
  assert.throws(() => build({
    platform: "win32",
    execute: () => { count++; throw new Error("missing prerequisite"); }
  }), /missing prerequisite/);
  assert.equal(count, 1);
});

test("APK-only build runs Gradle without WSL or native staging", () => {
  const calls = [];
  assert.throws(() => build({
    platform: "win32",
    apkOnly: true,
    execute: (command, args, options) => {
      calls.push({ command, args, options });
      if (calls.length === 4) throw new Error("reached Gradle");
    }
  }), /reached Gradle/);
  assert.deepEqual(calls.map(call => call.command).slice(0, 3), ["python", "py", "java"]);
  assert.match(calls[3].args.at(-1), /gradlew\.bat" :app:assembleDebug"$/);
  assert.equal(calls[3].options.windowsVerbatimArguments, true);
});

test("APK-only and preflight modes cannot be combined", () => {
  assert.throws(() => build({
    platform: "win32", apkOnly: true, checkOnly: true, execute: () => assert.fail()
  }), /cannot be combined/);
});

test("server-only build stages the provider and builds the server without Java, Ollama or Gradle", () => {
  const calls = [];
  build({ platform: "win32", serverOnly: true, execute: (command, args) => calls.push({ command, args }) });
  assert.deepEqual(calls.map(call => call.command), ["python", "wsl.exe", "python", "wsl.exe"]);
  assert.deepEqual(calls[1].args.slice(-2), ["--server-only", "--check"]);
  assert.match(calls[2].args[0], /stage-pocket-realm-mariadb\.py$/);
  assert.deepEqual(calls[3].args.slice(-2), ["scripts/build-local-native.sh", "--server-only"]);
});

test("server-only preflight skips APK prerequisites and never builds", () => {
  const calls = [];
  build({ platform: "win32", serverOnly: true, checkOnly: true, execute: (command, args) => calls.push({ command, args }) });
  assert.deepEqual(calls.map(call => call.command), ["python", "wsl.exe"]);
  assert.deepEqual(calls[1].args.slice(-2), ["--server-only", "--check"]);
});

test("server-only provider and native failures stop the build", () => {
  for (const failedCall of [3, 4]) {
    let count = 0;
    assert.throws(() => build({
      platform: "win32", serverOnly: true,
      execute: () => { if (++count === failedCall) throw new Error("build failed"); }
    }), /build failed/);
    assert.equal(count, failedCall);
  }
});

test("server-only and APK-only modes cannot be combined", () => {
  assert.throws(() => build({
    platform: "win32", apkOnly: true, serverOnly: true, execute: () => assert.fail()
  }), /cannot be combined/);
});

test("unsupported hosts fail explicitly", () => {
  assert.throws(() => build({ platform: "linux", execute: () => assert.fail() }), /Windows/);
});
