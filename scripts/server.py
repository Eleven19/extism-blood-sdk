"""A small HTTP server for the acceptance test. Prints its port, then serves until it is stopped.

POST /echo returns the request body, with the content type of the request. Other paths are 404.
With the arguments CERTIFICATE KEY it uses TLS.
"""
import faulthandler
import socketserver
import ssl
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer

# If the start takes this many seconds, show where it waits.
faulthandler.dump_traceback_later(5)


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        found = self.path == "/hello"
        body = b"hello from server" if found else b""
        self.send_response(200 if found else 404)
        self.send_header("content-type", "text/plain")
        self.send_header("content-length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("content-length", 0)))
        found = self.path == "/echo"
        self.send_response(200 if found else 404)
        self.send_header("content-type", self.headers.get("content-type", "none"))
        self.send_header("content-length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


class Server(HTTPServer):
    def server_bind(self):
        # HTTPServer also looks up the name of the address, which takes more than 10 s on some computers.
        socketserver.TCPServer.server_bind(self)
        self.server_port = self.server_address[1]


server = Server(("127.0.0.1", 0), Handler)
if len(sys.argv) == 3:
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(sys.argv[1], sys.argv[2])
    server.socket = tls.wrap_socket(server.socket, server_side=True)
faulthandler.cancel_dump_traceback_later()
print(server.server_port, flush=True)
server.serve_forever()
