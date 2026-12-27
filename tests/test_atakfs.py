from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import struct
import zlib

import atakfs


class VolumeTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.volume = Path(tmp.name) / "volume.img"
        self.output = Path(tmp.name) / "note"
        atakfs.create(self.volume)

    def test_existing_image_preserved(self):
        with self.assertRaises(FileExistsError):
            atakfs.create(self.volume)
        self.assertEqual(self.volume.stat().st_size, atakfs.SIZE)

    def test_invalid_header(self):
        with self.volume.open("r+b") as disk:
            disk.write(b"BAD")
        with self.assertRaises(ValueError):
            atakfs.extract(self.volume, "/note", self.output)

    def test_extent_bounds(self):
        with self.volume.open("r+b") as disk:
            disk.seek(1048576)
            disk.write(atakfs.NODE.pack(b"note", 513, 32767, 1, -1))
        with self.assertRaises(ValueError):
            atakfs.extract(self.volume, "/note", self.output)
        self.assertFalse(self.output.exists())

    def test_export_no_overwrite(self):
        with self.volume.open("r+b") as disk:
            disk.seek(1048576)
            disk.write(atakfs.NODE.pack(b"note", 3, 4096, 1, -1))
            disk.seek(4096 * 512)
            disk.write(b"abc")
        atakfs.extract(self.volume, "/note", self.output)
        self.assertEqual(self.output.read_bytes(), b"abc")
        with self.assertRaises(FileExistsError):
            atakfs.extract(self.volume, "/note", self.output)

    def test_recovery_read_only(self):
        directory = atakfs.NODE.pack(b"note", 3, 4096, 1, -1).ljust(4096, b"\0")
        with self.volume.open("r+b") as disk:
            disk.seek(2056 * 512)
            disk.write(struct.pack("<8sI", b"ATAKLOG1", zlib.crc32(directory)).ljust(512, b"\0"))
            disk.write(directory)
            disk.seek(4096 * 512)
            disk.write(b"new")
        self.assertEqual(atakfs.check(self.volume), (1, 1, True))
        atakfs.extract(self.volume, "/note", self.output)
        self.assertEqual(self.output.read_bytes(), b"new")
        with self.volume.open("r+b") as disk:
            disk.seek(2057 * 512)
            disk.write(b"X")
        with self.assertRaises(ValueError):
            atakfs.check(self.volume)

    def test_corrupt_metadata(self):
        for entry in ((b"second", 1, 4096, 1, -1), (b"loop", 0, 0, 2, 1),
                      (b"first", 1, 4097, 1, -1)):
            with self.subTest(entry=entry):
                with self.volume.open("r+b") as disk:
                    disk.seek(2048 * 512)
                    disk.write(atakfs.NODE.pack(b"first", 1, 4096, 1, -1))
                    disk.write(atakfs.NODE.pack(*entry))
                with self.assertRaises(ValueError):
                    atakfs.check(self.volume)
