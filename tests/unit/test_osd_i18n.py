"""Validate the OSD English-key catalog against its page sources, as Longshot does."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
OSD = ROOT / "runtime/src/app/osd"
STRING = r'"(?:[^"\\]|\\.)*"'
GROUP = r'(?:' + STRING + r'\s*)+'


def decode(text):
    return "".join(json.loads(s) for s in re.findall(STRING, text))


def strings(text):
    # Join adjacent C++ string literals, including long wrapped help paragraphs.
    return [decode(match[0]) for match in re.finditer(GROUP, text)]


def source_files():
    return [ROOT / "runtime/src/app/settings_overlay.cpp",
            *(p for p in OSD.glob("*.cpp") if p.name != "translations.cpp")]


class OsdI18nTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        text = (OSD / "menu_i18n.h").read_text(encoding="utf-8")
        entries = text.split("kEntries[]{", 1)[1].split("};", 1)[0]
        pattern = r'\{\s*(' + GROUP + r'),\s*(' + GROUP + r'),\s*(' + GROUP + r')\}'
        cls.rows = [tuple(map(decode, match.groups())) for match in re.finditer(pattern, entries)]
        cls.keys = {row[0] for row in cls.rows}
        cls.sources = "\n".join(p.read_text(encoding="utf-8") for p in source_files())

    def test_complete_unique_utf8_entries(self):
        self.assertTrue(self.rows)
        self.assertEqual(len(self.rows), len(self.keys), "Duplicate English keys")
        for row in self.rows:
            for text in row:
                self.assertTrue(text, row[0])
                self.assertNotIn("\ufffd", text, row[0])
                self.assertNotIn("\x00", text, row[0])

    def test_static_and_dynamic_keys_are_present(self):
        direct = {decode(m[1]) for m in re.finditer(r'\bT\(\s*(' + GROUP + r')\)', self.sources)}
        motion = (OSD / "motion_page.cpp").read_text(encoding="utf-8").split("CopyRows{{", 1)[1].split("}};", 1)[0]
        actions = (ROOT / "runtime/include/kirby/input/bindings.h").read_text(encoding="utf-8")
        action_labels = {decode(m[1]) for m in re.finditer(r'\{"[^"\n]*",\s*(' + STRING + r')', actions)}
        required = direct | set(strings(motion)) | action_labels
        self.assertFalse(required - self.keys, f"Missing translations: {sorted(required - self.keys)}")
        self.assertFalse(self.keys - required, f"Stale translations: {sorted(self.keys - required)}")

    def test_page_literals_contain_no_embedded_translations(self):
        for path in source_files():
            for text in strings(path.read_text(encoding="utf-8")):
                self.assertTrue(text.isascii(), f"Move translated text to menu_i18n.h: {path.name}: {text}")

    def test_formats_and_fragment_whitespace_match(self):
        conversion = re.compile(r'%[-+#0]*\d*(?:\.\d+)?[lhz]*[sducxgf%]')
        for english, *translations in self.rows:
            for translated in translations:
                self.assertEqual(conversion.findall(english), conversion.findall(translated), english)
                self.assertEqual(english[:len(english)-len(english.lstrip())],
                                 translated[:len(translated)-len(translated.lstrip())], english)
                self.assertEqual(english[len(english.rstrip()):], translated[len(translated.rstrip()):], english)


if __name__ == "__main__":
    unittest.main()
