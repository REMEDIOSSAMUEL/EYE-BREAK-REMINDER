#!/usr/bin/env python3
"""Loopback HTTPS feed for the production-binary Windows update acceptance test.

The workflow temporarily maps only the official GitHub hostnames to loopback
and installs this test's ephemeral CA in the disposable runner's machine Root
store. The production binary executes its normal TLS, signature and hash
checks. This feed is never configured into a release build.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import socket
import sys
import threading
import time
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


REPOSITORY = "REMEDIOSSAMUEL/EYE-BREAK-REMINDER"
VERSION = "v1.4.1"
API_PATH = f"/repos/{REPOSITORY}/releases/latest"


class TLSHTTPServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def process_request_thread(self, connection, address):
        # Handshake in the worker so a second loopback connection can be accepted immediately.
        connection.settimeout(10)
        try:
            secure = self.ssl_context.wrap_socket(connection, server_side=True)
        except OSError as error:
            connection.close()
            print(f"TLS handshake closed on {address[0]}:{address[1]}: {error}", file=sys.stderr, flush=True)
            return
        secure.settimeout(None)
        super().process_request_thread(secure, address)


class IPv6ThreadingHTTPServer(TLSHTTPServer):
    address_family = socket.AF_INET6
    daemon_threads = True
    allow_reuse_address = True

    def server_bind(self):
        self.socket.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
        super().server_bind()


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def make_handler(
    setup_path: Path,
    app_path: Path,
    request_log: Path,
    redirect_marker: Path | None = None,
    redirect_location: str = "https://unexpected-updates.example.invalid/unsafe.exe",
    manifest: Path | None = None,
    signature: Path | None = None,
    payload_delay: float = 0,
    version: str = VERSION,
):
    if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Expected an exact stable release tag.")
    asset_root = f"/{REPOSITORY}/releases/download/{version}/"
    setup_path = setup_path.resolve(strict=True)
    app_path = app_path.resolve(strict=True)
    if redirect_marker is not None:
        redirect_marker = redirect_marker.resolve()
    assets = {
        "EyeBreakReminder-Setup-x64.exe": setup_path,
        "EyeBreakReminder.exe": app_path,
    }
    if (manifest is None) != (signature is None):
        raise ValueError("Supply the public manifest and signature together.")
    if manifest is not None and signature is not None:
        assets["EyeBreakReminder-UpdateManifest.json"] = manifest.resolve(strict=True)
        assets["EyeBreakReminder-UpdateManifest.sig"] = signature.resolve(strict=True)
    release = {
        "tag_name": version,
        "html_url": f"https://github.com/{REPOSITORY}/releases/tag/{version}",
        "draft": False,
        "prerelease": False,
        "body": "Controlled production-updater transaction served only by an isolated Windows runner.",
        "assets": [
            {
                "name": name,
                "browser_download_url": f"https://github.com{asset_root}{name}",
                "size": path.stat().st_size,
                "digest": f"sha256:{sha256(path)}",
            }
            for name, path in assets.items()
        ],
    }
    encoded_release = json.dumps(release, separators=(",", ":")).encode("utf-8")
    log_lock = threading.Lock()

    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, _format, *_args):
            return

        def do_HEAD(self):
            host = self.headers.get("Host", "").lower().removesuffix(":443")
            self.send_response(204 if self.path == "/__ebr_fixture_health" and host in {"api.github.com", "github.com"} else 404)
            self.send_header("Content-Length", "0")
            self.send_header("Connection", "close")
            self.end_headers()

        def do_GET(self):
            host = self.headers.get("Host", "").lower()
            if host.endswith(":443"):
                host = host[:-4]
            record = {
                "utc": datetime.now(timezone.utc).isoformat(),
                "host": host,
                "path": self.path,
                "method": "GET",
            }
            def log_request() -> None:
                with log_lock:
                    with request_log.open("a", encoding="utf-8") as log:
                        log.write(json.dumps(record, separators=(",", ":")) + "\n")

            if host == "api.github.com" and self.path == API_PATH:
                record["response_status"] = 200
                log_request()
                self.send_response(200)
                self.send_header("Content-Type", "application/vnd.github+json")
                self.send_header("Content-Length", str(len(encoded_release)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(encoded_release)
                return

            if host == "github.com" and self.path.startswith(asset_root):
                name = self.path[len(asset_root):]
                path = assets.get(name)
                if path is not None and "/" not in name:
                    if name == "EyeBreakReminder-Setup-x64.exe" and redirect_marker is not None:
                        with log_lock:
                            if redirect_marker.is_file():
                                redirect_marker.unlink()
                                record["response_status"] = 302
                                record["location"] = redirect_location
                                with request_log.open("a", encoding="utf-8") as log:
                                    log.write(json.dumps(record, separators=(",", ":")) + "\n")
                                self.send_response(302)
                                self.send_header("Location", redirect_location)
                                self.send_header("Content-Length", "0")
                                self.send_header("Connection", "close")
                                self.end_headers()
                                return

                    record["response_status"] = 200
                    log_request()
                    size = path.stat().st_size
                    self.send_response(200)
                    self.send_header("Content-Type", "application/octet-stream")
                    self.send_header("Content-Length", str(size))
                    self.send_header("Connection", "close")
                    self.end_headers()
                    with path.open("rb") as source:
                        for block in iter(lambda: source.read(64 * 1024), b""):
                            self.wfile.write(block)
                            if payload_delay and name in ("EyeBreakReminder.exe", "EyeBreakReminder-Setup-x64.exe"):
                                time.sleep(payload_delay)
                    return

            record["response_status"] = 404
            log_request()
            body = b"not found\n"
            self.send_response(404)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)

    return Handler


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--certificate", required=True, type=Path)
    parser.add_argument("--private-key", required=True, type=Path)
    parser.add_argument("--setup", required=True, type=Path)
    parser.add_argument("--app", required=True, type=Path)
    parser.add_argument("--request-log", required=True, type=Path)
    parser.add_argument("--ready-file", required=True, type=Path)
    parser.add_argument("--redirect-marker", type=Path)
    parser.add_argument(
        "--redirect-location",
        default="https://unexpected-updates.example.invalid/unsafe.exe",
    )
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--signature", type=Path)
    parser.add_argument("--version", default=VERSION)
    args = parser.parse_args()

    handler = make_handler(
        args.setup,
        args.app,
        args.request_log,
        args.redirect_marker,
        args.redirect_location,
        args.manifest,
        args.signature,
        payload_delay=0.12 if args.manifest else 0,
        version=args.version,
    )
    servers = [
        TLSHTTPServer(("127.0.0.1", 443), handler),
        IPv6ThreadingHTTPServer(("::1", 443), handler),
    ]
    import ssl

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(str(args.certificate), str(args.private_key))
    for server in servers:
        server.ssl_context = context
    threads = [
        threading.Thread(target=server.serve_forever, name=f"feed-{index}", daemon=True)
        for index, server in enumerate(servers)
    ]
    for thread in threads:
        thread.start()
    args.ready_file.write_text("ready\n", encoding="ascii")
    try:
        for thread in threads:
            thread.join()
    except KeyboardInterrupt:
        pass
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
