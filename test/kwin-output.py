#!/usr/bin/env python3
"""Change KWin's first output: kwin-output.py scale N | transform N.

A client of kde_output_management_v2 speaking the Wayland wire format, so
that test/wayland-output-test.sh needs no KDE protocol files. transform takes
wl_output's numbers (1: a quarter turn).
"""
import os
import socket
import struct
import sys

what, value = sys.argv[1], float(sys.argv[2])
sock = socket.socket(socket.AF_UNIX)
sock.settimeout(5)
sock.connect(os.path.join(os.environ["XDG_RUNTIME_DIR"],
                          os.environ["WAYLAND_DISPLAY"]))


def send(obj, opcode, payload=b""):
    sock.sendall(struct.pack("=IHH", obj, opcode, 8 + len(payload)) + payload)


def string(text):
    raw = text.encode() + b"\0"
    return struct.pack("=I", len(raw)) + raw + b"\0" * (-len(raw) % 4)


buf = b""


def events_until(done):
    """Read (object, opcode, payload) events up to wl_callback `done`."""
    global buf
    while True:
        while len(buf) >= 8:
            obj, opcode, size = struct.unpack("=IHH", buf[:8])
            if len(buf) < size:
                break
            payload, buf = buf[8:size], buf[size:]
            if obj == 1 and opcode == 0:
                sys.exit("protocol error: %r" % payload)
            if obj == done:
                return
            yield obj, opcode, payload
        data = sock.recv(65536)
        if not data:
            sys.exit("the compositor hung up")
        buf += data


REGISTRY, SYNC, OUTPUT, MANAGER, CONFIG, SYNC2 = range(2, 8)
send(1, 1, struct.pack("=I", REGISTRY))  # wl_display.get_registry
send(1, 0, struct.pack("=I", SYNC))  # wl_display.sync
found = {}
for obj, opcode, payload in events_until(SYNC):
    if obj == REGISTRY and opcode == 0:
        name, length = struct.unpack("=II", payload[:8])
        found.setdefault(payload[8:7 + length].decode(), name)
for interface, new in (("kde_output_device_v2", OUTPUT),
                       ("kde_output_management_v2", MANAGER)):
    if interface not in found:
        sys.exit("no %s" % interface)
    send(REGISTRY, 0, struct.pack("=I", found[interface]) + string(interface) +
         struct.pack("=II", 1, new))
send(MANAGER, 0, struct.pack("=I", CONFIG))  # create_configuration
if what == "scale":
    send(CONFIG, 4, struct.pack("=Ii", OUTPUT, int(value * 256)))
else:
    send(CONFIG, 2, struct.pack("=Ii", OUTPUT, int(value)))
send(CONFIG, 5)  # apply
send(1, 0, struct.pack("=I", SYNC2))
for obj, opcode, payload in events_until(SYNC2):
    if obj == CONFIG and opcode == 1:
        sys.exit("KWin refused the configuration")
