"""Opt-in checks for the native frontend, using the local build only."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor


@unittest.skipUnless(os.environ.get("KIRBY_LAUNCHER_TEST"), "Set KIRBY_LAUNCHER_TEST to the native launcher")
class LauncherTests(unittest.TestCase):
    def test_open_launcher_preserves_settings_saved_by_overlay(self):
        binary = Path(os.environ["KIRBY_LAUNCHER_TEST"]).resolve()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copy2(binary, root / binary.name)
            (root / "kirby-portable.txt").touch()
            config = root / "local/user/settings.toml"
            config.parent.mkdir(parents=True)
            def external_save(scale, volume):
                config.write_text(f'[kirby]\nschema_version = 1\n[video]\nresolution_scale = {scale}\n'
                                  f'[audio]\nvolume = {volume}\n', encoding="utf-8")
            external_save(1, .5)
            env = os.environ.copy()
            env["PATH"] = str(binary.parent) + os.pathsep + env["PATH"]
            env["LD_LIBRARY_PATH"] = str(binary.parent.parent.parent / "local/host-libs") + os.pathsep + env.get("LD_LIBRARY_PATH", "")
            process = subprocess.Popen([root / binary.name, "--ui-service"], cwd=root, env=env,
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                       text=True, encoding="utf-8")
            with ThreadPoolExecutor(max_workers=1) as reader:
                def request(**command):
                    process.stdin.write(json.dumps(command) + "\n")
                    process.stdin.flush()
                    return json.loads(reader.submit(process.stdout.readline).result(timeout=30))
                try:
                    request(cmd="hello")
                    language_file = config.parent / "launcher-language.txt"
                    for code, language in (("zh-CN", 0), ("es", 2), ("en", 1)):
                        language_file.write_text(code + "\n", encoding="utf-8")
                        reply = request(cmd="poll")
                        self.assertEqual(reply["state"]["lang"], language)
                        self.assertEqual(reply["state"]["config"]["volume"], 50)
                    external_save(3, .5)
                    reply = request(cmd="save")
                    self.assertNotIn("error", reply)
                    self.assertEqual(reply["state"]["config"]["scale"], 3)
                    request(cmd="change", key="volume", value=37)
                    external_save(4, .5)
                    reply = request(cmd="save")
                    self.assertNotIn("error", reply)
                    self.assertEqual((reply["state"]["config"]["scale"], reply["state"]["config"]["volume"]), (4, 37))
                    request(cmd="change", key="scale", value=2)
                    external_save(6, .37)
                    before = config.read_bytes()
                    self.assertIn("error", request(cmd="save"))
                    self.assertEqual(config.read_bytes(), before)
                    process.stdin.write('{"cmd":"quit","discard":true}\n')
                    process.stdin.flush()
                    process.wait(timeout=30)
                    self.assertEqual(process.returncode, 0)
                finally:
                    if process.poll() is None:
                        process.kill()
                    process.communicate(timeout=10)

    def invoke(self, *arguments, **kwargs):
        return subprocess.run([os.environ["KIRBY_LAUNCHER_TEST"], *arguments],
                              capture_output=True, encoding="utf-8", timeout=15, **kwargs)

    def test_real_dump_is_verified_without_starting_the_game(self):
        result = self.invoke("--check-data", str(Path("disc/DATA").resolve()))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("RK5E01 Rev 0 (USA) verified", result.stdout)

    def test_wrong_dol_is_rejected_before_launch(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for entry in ("sys/main.dol", "sys/boot.bin", "sys/fst.bin", "ticket.bin", "tmd.bin"):
                path = root / entry
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"synthetic wrong revision")
            (root / "files").mkdir()
            result = self.invoke("--check-data", str(root))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("verification failed", result.stdout)

    def test_incomplete_data_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            result = self.invoke("--check-data", directory)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("Missing sys/main.dol", result.stdout)

    def test_native_setup_client_inspects_the_actual_selected_data(self):
        source=Path("disc/DATA").resolve()
        result=self.invoke("--check-source",str(source))
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertIn("RK5E01 Rev 0 game data verified",result.stdout)
        self.assertIn(str(source),result.stdout)
        with tempfile.TemporaryDirectory(prefix="kirby's unrelated source ") as directory:
            result=self.invoke("--check-source",directory)
        self.assertEqual(result.returncode,1,result.stdout+result.stderr)
        self.assertNotIn("game data verified",result.stdout)

    def test_frontend_renders_and_exits_without_showing_a_window(self):
        env = os.environ.copy()
        env["QT_QPA_PLATFORM"] = "offscreen"
        result = self.invoke("--self-test", env=env)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_qt_host_persists_language_settings_and_key_capture(self):
        binary = Path(os.environ["KIRBY_LAUNCHER_TEST"]).resolve()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copy2(binary, root/binary.name)
            (root/"kirby-portable.txt").touch()
            env = os.environ.copy()
            env["PATH"] = str(binary.parent) + os.pathsep + env["PATH"]
            env["LD_LIBRARY_PATH"] = str(binary.parent.parent.parent/"local/host-libs") + os.pathsep + env.get("LD_LIBRARY_PATH", "")

            # A missing frontend must fail promptly; the CLI host can still be used independently.
            for arguments in ([], ["--self-test"]):
                missing = subprocess.run([root/binary.name, *arguments], cwd=root, env=env,
                                         capture_output=True, encoding="utf-8", timeout=5)
                self.assertNotEqual(missing.returncode, 0)
                self.assertIn("Qt launcher missing", missing.stderr)
            self.assertFalse((root/"local/user").exists())

            def session(commands):
                records = [dict(focused=True, controls=True, **command) for command in commands]
                records.append({"cmd": "quit"})
                result = subprocess.run([root/binary.name, "--ui-service"], cwd=root, env=env,
                                        input="".join(json.dumps(r)+"\n" for r in records),
                                        capture_output=True, encoding="utf-8", timeout=15)
                self.assertEqual(result.returncode, 0, result.stderr)
                replies = [json.loads(line) for line in result.stdout.splitlines()]
                self.assertEqual(len(replies), len(commands))
                self.assertFalse(any("error" in r for r in replies), replies)
                return replies

            replies = session([{"cmd":"hello"}, {"cmd":"lang","value":2},
                               {"cmd":"change","key":"volume","value":37},
                               {"cmd":"bind","action":4,"keyboard":True},
                               {"cmd":"key","key":"F10","down":True},
                               {"cmd":"key","key":"F10","down":False},
                               {"cmd":"change","key":"gameLanguage","value":3},
                               {"cmd":"change","key":"dynamicPrompts","value":True},
                               {"cmd":"change","key":"buttonIcons","value":2}, {"cmd":"save"}])
            self.assertEqual(replies[0]["state"]["lang"], 1)
            self.assertTrue(replies[3]["input"]["keyboardCapture"])
            state = session([{"cmd":"hello"}])[0]["state"]
            self.assertEqual((state["lang"],state["config"]["volume"],state["bindings"][4][2]), (2,37,"F10"))
            self.assertEqual(state["config"]["gameLanguage"], 3)
            self.assertFalse(replies[0]["state"]["config"]["dynamicPrompts"])
            self.assertTrue(state["config"]["dynamicPrompts"])
            self.assertEqual(state["config"]["buttonIcons"], 2)
            preference = root/"local/user/launcher-language.txt"
            for saved, expected in (("zh-CN", 0), ("en", 1), ("unknown", 1), ("", 1)):
                with self.subTest(saved=saved):
                    preference.write_text(saved, encoding="utf-8")
                    self.assertEqual(session([{"cmd":"hello"}])[0]["state"]["lang"], expected)
