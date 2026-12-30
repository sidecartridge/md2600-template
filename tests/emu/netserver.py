"""The web server that the network's demos ask in app_test.py: Booster's test server
(tools/dev/testserver.py), with examples/network as its files and some more ways to
answer, on ports that the computer has free, http and https.

Before a file's name: late- a second and a half later, half- half of it and nothing
more, open- with no length, small- the start of it, its length in small letters, chunked-
in chunks, silent- no answer, once- the file, but not the first time, empty- nothing,
kept- the file on a connection that stays open; to-query-, to-same- and to-kept-, sent
elsewhere: an address in the query, "//host", and with the connection open.
"""

import functools
import os
import sys
import threading
import time

from common import REPO

sys.path.insert(0, os.path.join(REPO, "tools", "dev"))
import testserver  # noqa: E402

FILES = os.path.join(REPO, "examples", "network")
asked = []  # every path, as it came
names = []  # the host's name in each encrypted connection


class Handler(testserver.Handler):
    def do_GET(self):
        asked.append(self.path)
        how, _, name = self.path.lstrip("/").partition("-")
        if how == "once" and asked.count(self.path) == 1:
            self.send(503)
        elif how in ("late", "once"):
            time.sleep(1.5 if how == "late" else 0)
            self.send(200, testserver.root_file(name.partition("-")[2]))
        elif how == "half":
            body = testserver.root_file(name)
            self.send(200, body[:len(body) // 2], length=len(body))
            self.wfile.flush()
            time.sleep(60)
        elif how in ("open", "chunked"):
            body = testserver.root_file(name)
            self.send_response(200)
            if how == "chunked":
                self.send_header("Transfer-Encoding", "chunked")
                body = b"%x\r\n%s\r\n0\r\n\r\n" % (len(body), body)
            self.end_headers()
            self.wfile.write(body)
            self.close_connection = True
        elif how == "small":
            body = testserver.root_file(name)
            self.wfile.write(b"HTTP/1.1 200 OK\r\ncontent-length:%d\r\n\r\n" % len(body) + body[:100])
            self.close_connection = True
        elif how == "empty":
            self.send(200, b"")
            self.wfile.flush()
            time.sleep(60)
        elif how == "kept":
            self.send(200, testserver.root_file(name))
            self.wfile.flush()
            time.sleep(60)
        elif how == "to":
            where, _, name = name.partition("-")
            self.redirect(302, {"query": "/%s?from=http://nobody.invalid/" % name,
                                "same": "//%s:%d/%s" % (self.headers["Host"], self.server.server_port, name),
                                "kept": "/" + name}[where])
            self.wfile.flush()
            if where == "kept":
                time.sleep(60)
        elif how == "silent":
            time.sleep(60)
        else:
            super().do_GET()

    def log_message(self, fmt, *args):
        pass


class Quiet(testserver.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        pass  # the app may leave in the middle


@functools.cache
def ports():
    """Started the first time: the port of each kind."""
    testserver.ROOT, testserver.Handler = FILES, Handler
    testserver.ThreadingHTTPServer = Quiet
    servers = {"http": Quiet(("127.0.0.1", 0), Handler)}
    for name, certificate in (("https", "rsa"), ("ecdsa", "ecdsa"), ("sha384", "sha384")):
        servers[name] = testserver.tls_server(0, certificate)
        servers[name].socket.context.sni_callback = lambda _, host, __: names.append(host)
    for name, server in servers.items():
        testserver.PORTS[name] = server.server_port
        threading.Thread(target=server.serve_forever, daemon=True).start()
    return {name: server.server_port for name, server in servers.items()}


lock = threading.Lock()


def url(kind, route=""):
    """Where the emulated board finds `route`: this computer is 10.0.2.2 there."""
    with lock:
        port = ports()[kind]
    return "%s://10.0.2.2:%d/%s" % ("http" if kind == "http" else "https", port, route)
