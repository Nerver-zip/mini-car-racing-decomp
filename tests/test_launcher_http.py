"""The launcher's libcurl client against real sockets on 127.0.0.1."""

import hashlib
import http.server
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

PROBE = sys.argv.pop(1)
DATA = bytes(range(256)) * 2000
SHA = hashlib.sha256(DATA).hexdigest()


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    ranges: list = []
    cuts: list = []  # bytes to send before dropping each next connection
    tag = '"one"'
    honor_ranges = True

    def log_message(self, *_):
        pass

    def do_GET(self):  # noqa: N802
        cls = Handler
        if self.path.startswith("/hop"):
            left = int(self.path[4:])
            self.send_response(302)
            self.send_header("Location", f"/hop{left - 1}" if left else "/file")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if self.path == "/missing":
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        data = DATA + b"more" if self.path == "/long" else DATA
        if self.path == "/altered":
            data = b"x" + DATA[1:]
        wanted = self.headers.get("Range")
        cls.ranges.append(wanted)
        start = 0
        if wanted and cls.honor_ranges and self.headers.get("If-Range") == cls.tag:
            start = int(wanted[6:-1])
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
        else:
            self.send_response(200)
        self.send_header("ETag", cls.tag)
        self.send_header("Content-Length", str(len(data) - start))
        self.end_headers()
        body = data[start:]
        if cls.cuts:
            body = body[:cls.cuts.pop(0)]
            self.close_connection = True
        self.wfile.write(body)


class Server(http.server.ThreadingHTTPServer):
    def handle_error(self, *_):
        pass  # clients that hang up are part of these tests


class HttpTest(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp(prefix="mcr-http-"))
        self.addCleanup(shutil.rmtree, self.folder)
        Handler.ranges = []
        Handler.cuts = []
        Handler.tag = '"one"'
        Handler.honor_ranges = True
        self.server = Server(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.base = f"http://127.0.0.1:{self.server.server_port}"

    def get(self, path="/file", base=None, env=None):
        result = subprocess.run([PROBE, (base or self.base) + path, self.folder / "out",
                                 str(len(DATA)), SHA], capture_output=True, text=True, timeout=60,
                                env=env)
        return result.returncode, result.stdout

    def assert_complete(self, result):
        self.assertEqual(result[0], 0, result[1])
        self.assertEqual((self.folder / "out").read_bytes(), DATA)

    def test_plain_and_redirected(self):
        self.assert_complete(self.get())
        (self.folder / "out").unlink()
        self.assert_complete(self.get("/hop3"))

    def test_too_many_redirects(self):
        self.assertEqual(self.get("/hop9")[0], 1)

    def test_resumes_after_a_lost_connection(self):
        Handler.cuts = [100_000]
        self.assert_complete(self.get())
        self.assertRegex(Handler.ranges[-1], r"^bytes=[1-9]\d*-$")

    def interrupt(self):
        Handler.cuts = [100_000] + [0] * 20
        self.assertEqual(self.get()[0], 1)
        self.assertFalse((self.folder / "out").exists())
        Handler.cuts = []

    def test_resumes_in_a_later_run(self):
        self.interrupt()
        self.assert_complete(self.get())
        self.assertRegex(Handler.ranges[-1], r"^bytes=[1-9]\d*-$")

    def test_restarts_when_the_file_changed(self):
        self.interrupt()
        Handler.tag = '"two"'
        self.assert_complete(self.get())

    def test_restarts_when_ranges_are_ignored(self):
        self.interrupt()
        Handler.honor_ranges = False
        self.assert_complete(self.get())

    def test_refuses_other_bytes_and_sizes(self):
        for path in ("/altered", "/long", "/missing"):
            code, text = self.get(path)
            self.assertEqual(code, 1, text)
            self.assertFalse((self.folder / "out").exists())

    @unittest.skipUnless(sys.platform == "linux" and shutil.which("openssl"), "needs openssl")
    def test_https_certificates_are_checked(self):
        cert, key = self.folder / "cert.pem", self.folder / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
                        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                        "-keyout", key, "-out", cert], check=True, capture_output=True)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(cert, key)
        server = Server(("127.0.0.1", 0), Handler)
        server.socket = context.wrap_socket(server.socket, server_side=True)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        port = server.server_port
        code, text = self.get(base=f"https://localhost:{port}")
        self.assertEqual(code, 1, "an unknown certificate was accepted")
        self.assertIn("could not be reached", text)
        trusted = {"SSL_CERT_FILE": str(cert)}
        # The certificate names localhost, not the address.
        self.assertEqual(self.get(base=f"https://127.0.0.1:{port}", env=trusted)[0], 1)
        self.assert_complete(self.get(base=f"https://localhost:{port}", env=trusted))


if __name__ == "__main__":
    unittest.main()
