import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "scripts" / "build-local-native.sh"


class NativeBuildModesTest(unittest.TestCase):
    def test_native_build_scopes_and_check(self):
        bash = shutil.which("bash")
        if not bash:
            self.skipTest("bash required")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            scripts = root / "scripts"
            scripts.mkdir()
            shutil.copyfile(SOURCE, scripts / SOURCE.name)
            calls = root / "calls"
            for name in ("build-android-deps.sh", "build-server-runtime.sh", "build-ollama-runtime.sh"):
                (scripts / name).write_text(f'printf "%s\\n" "{name}" >> "$BUILD_TEST_CALLS"\n')
            ndk = root / "ndk"
            compiler = ndk / "toolchains" / "llvm" / "prebuilt" / "linux-x86_64" / "bin" / "aarch64-linux-android30-clang"
            compiler.parent.mkdir(parents=True)
            compiler.touch(mode=0o755)
            (ndk / "source.properties").write_text("test")
            env = dict(os.environ, HOME=str(root / "home"), ANDROID_NDK_ROOT=str(ndk),
                       BUILD_TEST_CALLS=str(calls))

            def invoke(*args):
                return subprocess.run([bash, str(scripts / SOURCE.name), *args],
                                      env=env, capture_output=True, text=True)

            self.assertEqual(invoke("--server-only", "--check").returncode, 0)
            self.assertFalse(calls.exists())
            self.assertNotEqual(invoke("--invalid").returncode, 0)
            self.assertFalse(calls.exists())
            result = invoke("--server-only")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(calls.read_text().splitlines(),
                             ["build-android-deps.sh", "build-server-runtime.sh"])
            calls.unlink()
            result = invoke()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(calls.read_text().splitlines(),
                             ["build-android-deps.sh", "build-server-runtime.sh", "build-ollama-runtime.sh"])


if __name__ == "__main__":
    unittest.main()
