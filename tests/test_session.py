"""Opt-in lock flow, exercised without a visible window."""
import unittest
from unittest.mock import patch

try:
    import tkinter
    from session import SessionLock
except ImportError:
    tkinter = None


@unittest.skipIf(tkinter is None, "Tk unavailable")
class LockTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tkinter.Tk()
        except tkinter.TclError as exc:
            raise unittest.SkipTest(str(exc))
        cls.root.withdraw()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def test_session(self):
        lock = SessionLock(self.root, tkinter.Canvas(self.root))

        def enter(text):
            lock.secret.insert(0, text)
            lock.submit()

        lock.show()
        enter("1")
        self.assertIsNone(lock.first)
        lock.cancel()
        self.assertIsNone(lock.panel)
        lock.show()
        enter("test-pin")
        enter("different")
        self.assertIsNone(lock.digest)
        enter("test-pin")
        self.assertIsNotNone(lock.digest)
        lock.cancel()
        self.assertIsNotNone(lock.panel)
        with patch("session.time.monotonic", return_value=20):
            enter("incorrect")
            enter("test-pin")
            self.assertIsNotNone(lock.panel)
        with patch("session.time.monotonic", return_value=30):
            enter("test-pin")
            self.assertIsNone(lock.panel)
        lock.show()
        enter("test-pin")
        self.assertIsNone(lock.panel)
