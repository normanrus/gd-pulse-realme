#!/usr/bin/env python3
"""
sample-bridge.py — minimal TCP server that emits synthetic heart-rate data so
you can test the GD Pulse mod without the phone/watch.

Wire format (must match what the mod parses):
    bpm=<int>;ts=<unix_ms>\n

Usage:
    python3 sample-bridge.py [--port 38217]

Press 'd' to simulate a death (HR crashes), 'q' to quit.
"""
import argparse
import math
import socket
import sys
import threading
import time
import select


def emit(conn: socket.socket, bpm: int) -> None:
    msg = f"bpm={bpm};ts={int(time.time() * 1000)}\n".encode()
    try:
        conn.sendall(msg)
    except OSError:
        raise


def serve(port: int) -> None:
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(1)
    print(f"[bridge] listening on 127.0.0.1:{port}, waiting for GD...")

    while True:
        try:
            conn, addr = srv.accept()
        except OSError:
            return
        print(f"[bridge] GD connected from {addr}")

        death_dip_until = 0.0
        try:
            t0 = time.monotonic()
            while True:
                # Simulate ramp-up: start at 80 bpm, climb to ~140 over 30s, oscillate.
                t = time.monotonic() - t0
                base = 80 + 30 * math.tanh(t / 15.0) + 8 * math.sin(t * 0.7)
                now = time.monotonic()
                if now < death_dip_until:
                    # Simulate death dip: drop sharply for 5 seconds.
                    base = 75 + 8 * math.sin(now * 4.0)
                bpm = int(round(base))
                try:
                    emit(conn, bpm)
                except OSError:
                    break

                # Read keyboard input (non-blocking) for death / quit.
                r, _, _ = select.select([sys.stdin], [], [], 0.5)
                if r:
                    ch = sys.stdin.read(1)
                    if ch == "d":
                        print("[bridge] simulating death dip")
                        death_dip_until = time.monotonic() + 5.0
                    elif ch in ("q", "\x03"):
                        print("[bridge] quit")
                        conn.close()
                        srv.close()
                        return
        finally:
            try:
                conn.close()
            except OSError:
                pass
            print("[bridge] GD disconnected")


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--port", type=int, default=38217)
    args = p.parse_args()
    serve(args.port)


if __name__ == "__main__":
    main()
