#!/usr/bin/env python3
"""A pretend RTSP camera, to try the Camera relay without a real one.

    python3 tools/rtsp_camera.py --port 8554
    -> rtsp://<this computer>:8554/live

ffmpeg makes a moving test picture; this server sends it over RTSP, on TCP or
UDP, with the habits of real cameras on demand: a login, a refused or silent
transport, lost or shuffled packets, H.265, JPEG. Python 3 and ffmpeg only.

It is a test tool, not a camera: passing here says nothing about a given brand.
"""

import argparse
import hashlib
import os
import random
import re
import socket
import socketserver
import subprocess
import tempfile
import threading
import time

CODECS = {
    "h264": ["-c:v", "libx264", "-profile:v", "high", "-preset", "veryfast", "-bf", "0"],
    "h264-bframes": ["-c:v", "libx264", "-profile:v", "high", "-preset", "veryfast", "-bf", "2"],
    "h265": ["-c:v", "libx265", "-preset", "ultrafast", "-x265-params", "log-level=none"],
    "jpeg": ["-c:v", "mjpeg", "-huffman", "default", "-pix_fmt", "yuvj420p", "-force_duplicated_matrix", "1", "-q:v", "6"],
}


class Source:
    """ffmpeg's RTP packets, handed to every viewer."""

    def __init__(self, options):
        self.viewers = {}
        self.lock = threading.Lock()
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        self.socket.bind(("127.0.0.1", 0))
        port = self.socket.getsockname()[1]
        folder = tempfile.mkdtemp()
        sdp = os.path.join(folder, "camera.sdp")
        command = [options.ffmpeg, "-hide_banner", "-loglevel", "error", "-re", "-f", "lavfi", "-i",
                   f"testsrc2=size={options.size}:rate={options.fps}", *CODECS[options.codec]]
        if options.codec != "jpeg":
            command += ["-g", str(options.gop), "-keyint_min", str(options.gop), "-b:v", options.bitrate,
                        "-maxrate", options.bitrate, "-bufsize", options.bitrate, "-pix_fmt", "yuv420p"]
            if not options.no_sprop:
                command += ["-flags", "+global_header"]
        if options.no_sprop or options.in_band:
            command += ["-bsf:v", "dump_extra=freq=keyframe"]
        command += ["-sdp_file", sdp, "-f", "rtp", f"rtp://127.0.0.1:{port}?pkt_size=1400"]
        self.process = subprocess.Popen(command, stdin=subprocess.DEVNULL)
        for _ in range(100):
            time.sleep(0.1)
            if os.path.exists(sdp) and "m=video" in open(sdp).read():
                break
        text = open(sdp).read()
        lines = [line for line in text.splitlines() if re.match(r"[vost]=|m=|a=(rtpmap|fmtp)|b=", line)]
        lines = [re.sub(r"^m=video \d+", "m=video 0", line) for line in lines]
        if options.no_sprop:
            lines = [line for line in lines if not line.startswith("a=fmtp")]
        self.sdp = "\r\n".join(lines + ["a=control:trackID=1", ""])
        threading.Thread(target=self.pump, daemon=True).start()

    def pump(self):
        while True:
            packet = self.socket.recv(65536)
            if 200 <= packet[1] <= 204:
                continue  # RTCP comes on the next port, but be sure
            with self.lock:
                viewers = list(self.viewers.values())
            for viewer in viewers:
                viewer(packet)


class Camera(socketserver.StreamRequestHandler):
    def setup(self):
        self.request.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        super().setup()

    def handle(self):
        o = self.server.options
        self.writing = threading.Lock()
        self.nonce = os.urandom(8).hex()
        self.send_packet = None
        self.heard = time.monotonic()
        print(f"viewer {self.client_address[0]} connected", flush=True)
        try:
            while self.one(o):
                pass
        except (ConnectionError, ValueError, TimeoutError) as error:
            print(f"viewer lost: {type(error).__name__}", flush=True)
        finally:
            with self.server.source.lock:
                self.server.source.viewers.pop(id(self), None)
            print("viewer gone", flush=True)

    def allowed(self, o, method, headers):
        if not o.user or method == "OPTIONS":
            return True
        given = headers.get("authorization", "")
        if o.auth == "basic":
            import base64
            return given == "Basic " + base64.b64encode(f"{o.user}:{o.password}".encode()).decode()
        fields = dict(re.findall(r'(\w+)="?([^",]*)"?', given))
        md5 = lambda text: hashlib.md5(text.encode()).hexdigest()
        ha1, ha2 = md5(f"{o.user}:camera:{o.password}"), md5(f"{method}:{fields.get('uri', '')}")
        if o.auth == "digest-qop":
            expected = md5(f"{ha1}:{self.nonce}:{fields.get('nc')}:{fields.get('cnonce')}:auth:{ha2}")
        else:
            expected = md5(f"{ha1}:{self.nonce}:{ha2}")
        return fields.get("nonce") == self.nonce and fields.get("response") == expected

    def one(self, o):
        first = self.rfile.read(1)
        if not first:
            return False
        if first == b"$":  # RTCP from the viewer
            head = self.rfile.read(3)
            self.rfile.read(head[1] << 8 | head[2])
            return True
        line = (first + self.rfile.readline()).decode().strip()
        if not line:
            return True
        method, url, _ = line.split(" ", 2)
        headers = {}
        while True:
            text = self.rfile.readline().decode().strip()
            if not text:
                break
            name, _, value = text.partition(":")
            headers[name.lower()] = value.strip()
        self.heard = time.monotonic()
        status, extra, body, after = "200 OK", [], "", None
        if not self.allowed(o, method, headers):
            status = "401 Unauthorized"
            qop = ', qop="auth"' if o.auth == "digest-qop" else ""
            extra = ['WWW-Authenticate: Basic realm="camera"'] if o.auth == "basic" else [
                f'WWW-Authenticate: Digest realm="camera", nonce="{self.nonce}"{qop}']
        elif method == "OPTIONS":
            extra = ["Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN, GET_PARAMETER"]
        elif method == "DESCRIBE":
            body = self.server.source.sdp
            extra = [f"Content-Base: {url}/", "Content-Type: application/sdp"]
        elif method == "SETUP":
            transport = headers.get("transport", "")
            if "/TCP" in transport.upper():
                if o.transport == "udp":
                    status = "461 Unsupported Transport"
                else:
                    self.send_packet = self.over_tcp
                    extra = ["Transport: RTP/AVP/TCP;unicast;interleaved=0-1"]
            elif o.transport == "tcp":
                status = "461 Unsupported Transport"
            else:
                port = int(re.search(r"client_port=(\d+)", transport).group(1))
                self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                self.udp.bind((self.request.getsockname()[0], 0))
                mine = self.udp.getsockname()[1]
                self.to = (self.client_address[0], port)
                self.send_packet = self.over_udp
                extra = [f"Transport: RTP/AVP;unicast;client_port={port}-{port + 1};server_port={mine}-{mine + 1}"]
            extra.append(f"Session: 12345678;timeout={o.timeout}")
        elif method == "PLAY":
            after = self.play
        elif method not in ("GET_PARAMETER", "TEARDOWN"):
            status = "501 Not Implemented"
        print(f"  {method} {status}", flush=True)
        text = "\r\n".join([f"RTSP/1.0 {status}", f"CSeq: {headers.get('cseq', '0')}", "Server: Pretend Camera", *extra,
                            *([f"Content-Length: {len(body)}"] if body else []), "", body])
        with self.writing:
            self.request.sendall(text.encode())
        if after:
            after(o)
        return method != "TEARDOWN"

    def play(self, o):
        if o.mute_tcp and self.send_packet == self.over_tcp:
            return
        held = []

        def packet(data):
            if time.monotonic() - self.heard > o.timeout:
                print("  session timed out", flush=True)
                with self.server.source.lock:
                    self.server.source.viewers.pop(id(self), None)
                self.request.shutdown(socket.SHUT_RDWR)
                return
            if random.random() * 100 < o.loss:
                return
            if held:
                self.send_packet(data)
                self.send_packet(held.pop())
            elif random.random() * 100 < o.shuffle:
                held.append(data)
            else:
                self.send_packet(data)

        with self.server.source.lock:
            self.server.source.viewers[id(self)] = packet

    def over_tcp(self, data):
        try:
            with self.writing:
                self.request.sendall(b"$\0" + len(data).to_bytes(2, "big") + data)
        except OSError:
            pass

    def over_udp(self, data):
        self.udp.sendto(data, self.to)


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=8554)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--codec", choices=CODECS, default="h264")
    parser.add_argument("--size", default="1280x720")
    parser.add_argument("--fps", type=int, default=15)
    parser.add_argument("--gop", type=int, default=30, help="pictures between two key ones")
    parser.add_argument("--bitrate", default="1500k")
    parser.add_argument("--user", default="")
    parser.add_argument("--password", default="")
    parser.add_argument("--auth", choices=["digest", "digest-qop", "basic"], default="digest")
    parser.add_argument("--transport", choices=["any", "tcp", "udp"], default="any", help="refuse the other one (461)")
    parser.add_argument("--mute-tcp", action="store_true", help="accept TCP, then send nothing over it")
    parser.add_argument("--loss", type=float, default=0, help="%% of the packets")
    parser.add_argument("--shuffle", type=float, default=0, help="%% of the packets sent late")
    parser.add_argument("--timeout", type=int, default=60, help="of the session, seconds; really enforced")
    parser.add_argument("--no-sprop", action="store_true", help="SPS and PPS only among the pictures")
    parser.add_argument("--in-band", action="store_true", help="SPS and PPS among the pictures too")
    options = parser.parse_args()
    server = Server(("", options.port), Camera)
    server.options = options
    server.source = Source(options)
    print(f"rtsp://<this computer>:{options.port}/live", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.source.process.terminate()


if __name__ == "__main__":
    main()
