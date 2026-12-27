import socket
import bridge
import unittest
from unittest.mock import patch

import pusula


class ReaderTests(unittest.TestCase):
    def test_uefi_discards_firmware_output(self):
        sender, receiver = socket.socketpair()
        with sender, receiver:
            sender.sendall(b"I       Install boot files\r\nQunused\n@A3:Qexample.com\n@A3:Iprivate\n")
            sender.shutdown(socket.SHUT_WR)
            with patch("bridge.response", return_value=["E\n"]) as respond:
                output = []
                bridge.serve(receiver, output.append, prefix=b"@A3:")
                self.assertEqual(output, [b"E\n", b"E\n"])
                self.assertEqual([c.args[0] for c in respond.call_args_list], ["example.com", "private"])
                self.assertIsNot(respond.call_args_list[0].args[1], respond.call_args_list[1].args[1])

    def test_text_and_links(self):
        html = ('<title>Test</title><p>Navigation</p><main><p>Merhaba '
                '<script>bad()</script><a href="/next">Dünya</a></p>'
                '<a href="javascript:bad()">No</a></main>')
        with patch("pusula.fetch", return_value=("https://example.com/", "text/html", html)):
            lines = list(pusula.response("example.com", []))
        self.assertIn("PMerhaba Dünya\n", lines)
        self.assertIn("LDünya\thttps://example.com/next\n", lines)
        self.assertNotIn("Navigation", "".join(lines))
        self.assertNotIn("bad()", "".join(lines))
        self.assertEqual(lines[-1], "E\n")

    def test_offline_search(self):
        with patch("pusula.fetch", side_effect=socket.timeout):
            lines = list(pusula.response("python", []))
        self.assertTrue(any(row.startswith("LPython") for row in lines))
        self.assertIn("ulaşılamadı", "".join(lines))

    def test_public_network_only(self):
        for url in ("http://127.0.0.1", "http://169.254.169.254/", "http://10.0.2.2",
                    "http://224.0.0.1", "http://a:b@example.com/", "file:///data",
                    "https://example.com:8443"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                pusula.endpoint(url)

    def test_redirect_to_localhost(self):
        with patch("pusula.endpoint", wraps=pusula.endpoint) as endpoint, \
                patch("pusula.http.client.HTTPSConnection") as connection:
            http = connection.return_value.getresponse.return_value
            http.status = 302
            http.getheader.return_value = "https://127.0.0.1/"
            with self.assertRaises(ValueError):
                pusula.fetch("https://1.1.1.1/")
            self.assertEqual(endpoint.call_count, 2)

    def test_record_boundaries(self):
        with patch("pusula.browse", return_value=[("L", "a\nK000x", "https://example.com/\nM0000")]):
            lines = list(pusula.response("test", []))
        self.assertEqual(lines, ["La K000x\thttps://example.com/%0AM0000\n", "E\n"])


if __name__ == "__main__":
    unittest.main()
