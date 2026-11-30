import importlib.util
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("sba_icons", ROOT / "scripts" / "create-sba-icon-pack.py")
icons = importlib.util.module_from_spec(spec)
spec.loader.exec_module(icons)


class IconPackTest(unittest.TestCase):
    def test_build_maps_dbc_ids_to_case_insensitive_extracted_icons(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            strings = b"\0Interface\\Icons\\Example.blp\0Interface\\Icons\\Missing.blp\0"
            dbc = root / "SpellIcon.dbc"
            dbc.write_bytes(struct.pack("<4s4I", b"WDBC", 2, 2, 8, len(strings)) +
                            struct.pack("<4I", 77, 1, 88, 29) + strings)
            images = root / "images"
            images.mkdir()
            png = icons.PNG_SIGNATURE + b"test"
            (images / "EXAMPLE.png").write_bytes(png)
            output = root / "icons.zip"
            self.assertEqual((1, 1), icons.build(dbc, images, output))
            with zipfile.ZipFile(output) as pack:
                self.assertEqual(["77.png"], pack.namelist())
                self.assertEqual(png, pack.read("77.png"))
            with self.assertRaises(ValueError):
                icons.build(dbc, images, output)
            self.assertTrue(output.exists())

    def test_invalid_images_do_not_leave_partial_archive(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            strings = b"\0Interface\\Icons\\Example.blp\0"
            dbc = root / "SpellIcon.dbc"
            dbc.write_bytes(struct.pack("<4s4I", b"WDBC", 1, 2, 8, len(strings)) +
                            struct.pack("<2I", 77, 1) + strings)
            images = root / "images"
            images.mkdir()
            (images / "Example.png").write_bytes(b"not png")
            output = root / "icons.zip"
            with self.assertRaises(ValueError):
                icons.build(dbc, images, output)
            self.assertFalse(output.exists())
