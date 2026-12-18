"""A release host on 127.0.0.1 that can misbehave on request."""

from __future__ import annotations

import http.server
import re
import threading
import time
from pathlib import Path

PORT = 8765


class Site:
    """Serves one folder. `cuts` lists how many bytes the next package responses
    send before the connection drops."""

    def __init__(self, folder: Path):
        self.folder = folder
        self.cuts: list[int] = []
        self.bytes_per_second: int | None = None
        self.requests: list[tuple[str, str | None]] = []
        self.server: http.server.ThreadingHTTPServer | None = None

    def start(self) -> "Site":
        site = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *_):
                pass

            def do_GET(self):  # noqa: N802
                wanted = self.headers.get("Range")
                site.requests.append((self.path, wanted))
                path = (site.folder / self.path.lstrip("/")).resolve()
                if not path.is_relative_to(site.folder.resolve()) or not path.is_file():
                    self.send_response(404)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                data = path.read_bytes()
                tag = f'"{len(data):x}-{path.stat().st_mtime_ns:x}"'
                start = 0
                match = re.fullmatch(r"bytes=(\d+)-", wanted or "")
                if match and self.headers.get("If-Range", tag) == tag:
                    start = int(match[1])
                    self.send_response(206)
                    self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
                else:
                    self.send_response(200)
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("ETag", tag)
                self.send_header("Content-Length", str(len(data) - start))
                self.end_headers()
                body = data[start:]
                if site.cuts and self.path.endswith(".zip"):
                    body = body[:site.cuts.pop(0)]
                    self.close_connection = True
                step = 65536
                try:
                    for at in range(0, len(body), step):
                        self.wfile.write(body[at:at + step])
                        if site.bytes_per_second and self.path.endswith(".zip"):
                            time.sleep(step / site.bytes_per_second)
                except OSError:
                    self.close_connection = True

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        return self

    def stop(self) -> None:
        if self.server:
            self.server.shutdown()
            self.server.server_close()
            self.server = None
