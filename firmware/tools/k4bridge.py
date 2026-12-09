"""K4 bridge: lets RemoteStick reach an Elecraft K4 that is only routable over this PC's VPN.

The K4 network protocol (plain TCP port 9205) is passed through byte for byte.
Nothing is decoded or changed, so the radio password hash, CAT text, audio and
spectrum frames all go through untouched. Each client gets its own session to
the radio, exactly as if it had connected directly.

Usage:
    python tools/k4bridge.py --radio 192.168.73.116
    python tools/k4bridge.py --radio 192.168.73.116 --listen 0.0.0.0 --port 9205

Then in RemoteStick: Settings -> K4 radio, Host = this PC's LAN address (printed
at start-up), Port = 9205, Password = the K4's remote password.

Stop with Ctrl+C. Requires Python 3.8+ and no extra packages.
"""
import argparse
import asyncio
import socket
import sys
import time

BUF = 65536


def ts():
    return time.strftime("%H:%M:%S")


def lan_addresses():
    """Best-effort list of this PC's IPv4 addresses (excluding loopback)."""
    addrs = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            addrs.add(info[4][0])
    except OSError:
        pass
    # The address used for the default route is the most useful one.
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        addrs.add(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    return sorted(a for a in addrs if not a.startswith("127."))


def fmt_bytes(n):
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024:
            return "%.0f %s" % (n, unit) if unit == "B" else "%.1f %s" % (n, unit)
        n /= 1024.0
    return "%.1f TB" % n


HDR = b"\xfe\xfd\xfc\xfb"
FTR = b"\xfb\xfc\xfd\xfe"
TAP_QUIET = (b"PING", b"SM", b"SM$", b"TQ", b"TM", b"#", b"SN")  # noisy, not interesting


class CatTap:
    """Read-only decoder for --tap: prints the CAT text inside the framed stream.

    It sees a copy of the bytes; nothing it does affects what is forwarded.
    """

    def __init__(self, label, wanted):
        self.label = label
        self.wanted = wanted  # None = all commands, else tuple of prefixes
        self.buf = bytearray()

    def feed(self, data):
        self.buf += data
        while True:
            i = self.buf.find(HDR)
            if i < 0:
                del self.buf[:-3]  # a marker may straddle two reads
                return
            if i:
                del self.buf[:i]  # unframed bytes (the password hash) are skipped
            if len(self.buf) < 8:
                return
            n = int.from_bytes(self.buf[4:8], "big")
            if n > 4 * 1024 * 1024:
                del self.buf[:4]
                continue
            if len(self.buf) < 8 + n + 4:
                return
            payload = bytes(self.buf[8:8 + n])
            del self.buf[:8 + n + 4]
            if payload and payload[0] == 0 and len(payload) > 3:
                self.show(payload[3:])

    def show(self, text):
        for cmd in text.split(b";"):
            if not cmd:
                continue
            if cmd.startswith(TAP_QUIET):
                continue
            if self.wanted and not cmd.startswith(self.wanted):
                continue
            print("%s %s %s;" % (ts(), self.label, cmd.decode("ascii", "replace")[:120]), flush=True)


class Bridge:
    def __init__(self, args):
        self.a = args
        self.active = 0
        self.total = 0

    async def pipe(self, reader, writer, counter, key, src_name, dst_name):
        """Copy one direction. Returns a short reason when it stops."""
        reason = "cancelled"
        try:
            while True:
                data = await reader.read(BUF)
                if not data:
                    reason = "%s closed the connection" % src_name
                    break
                counter[key] += len(data)
                counter[key + "_t"] = time.time()
                tap = counter.get(key + "_tap")
                if tap is not None:
                    try:
                        tap.feed(data)
                    except Exception:  # noqa: BLE001 - the trace must never break the bridge
                        counter[key + "_tap"] = None
                writer.write(data)
                try:
                    await writer.drain()
                except (ConnectionError, OSError) as e:
                    reason = "write to %s failed: %s" % (dst_name, e or type(e).__name__)
                    break
        except asyncio.CancelledError:
            reason = "cancelled"
        except (ConnectionError, OSError) as e:
            reason = "read from %s failed: %s" % (src_name, e or type(e).__name__)
        finally:
            try:
                writer.close()
            except Exception:
                pass
        return reason

    async def handle(self, cr, cw):
        peer = cw.get_extra_info("peername")
        who = "%s:%d" % (peer[0], peer[1]) if peer else "?"
        self.total += 1
        sid = self.total
        t0 = time.time()
        print("%s [%d] client %s connected" % (ts(), sid, who), flush=True)
        try:
            rr, rw = await asyncio.wait_for(
                asyncio.open_connection(self.a.radio, self.a.radio_port), self.a.timeout
            )
        except Exception as e:  # noqa: BLE001 - report any failure to the operator
            print("%s [%d]   cannot reach radio %s:%d: %s"
                  % (ts(), sid, self.a.radio, self.a.radio_port, e or type(e).__name__), flush=True)
            cw.close()
            return
        for w in (cw, rw):
            sock = w.get_extra_info("socket")
            if sock is not None:
                try:
                    sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                except OSError:
                    pass
        self.active += 1
        print("%s [%d]   linked to radio %s:%d  (%d active)"
              % (ts(), sid, self.a.radio, self.a.radio_port, self.active), flush=True)
        now0 = time.time()
        stats = {"up": 0, "down": 0, "up_t": now0, "down_t": now0}
        if self.a.tap:
            wanted = tuple(p.encode() for p in self.a.tap_only.split(",")) if self.a.tap_only else None
            stats["up_tap"] = CatTap("[%d] %s >> radio" % (sid, peer[0] if peer else "?"), wanted)
            stats["down_tap"] = CatTap("[%d] radio >> %s" % (sid, peer[0] if peer else "?"), wanted)
        up = asyncio.ensure_future(self.pipe(cr, rw, stats, "up", "stick", "radio"))
        down = asyncio.ensure_future(self.pipe(rr, cw, stats, "down", "radio", "stick"))
        # When either side closes, close the other one too.
        done, pending = await asyncio.wait({up, down}, return_when=asyncio.FIRST_COMPLETED)
        first = next(iter(done))
        why = first.result() if not first.cancelled() else "cancelled"
        tnow = time.time()
        print("%s [%d]   ended: %s  (last stick->radio %.1fs ago, last radio->stick %.1fs ago)"
              % (ts(), sid, why, tnow - stats["up_t"], tnow - stats["down_t"]), flush=True)
        for p in pending:
            p.cancel()
        for w in (cw, rw):
            try:
                w.close()
            except Exception:
                pass
        self.active -= 1
        dt = time.time() - t0
        print("%s [%d] closed after %.0fs  stick->radio %s  radio->stick %s  (%d active)"
              % (ts(), sid, dt, fmt_bytes(stats["up"]), fmt_bytes(stats["down"]), self.active), flush=True)

    async def check_radio(self):
        try:
            r, w = await asyncio.wait_for(
                asyncio.open_connection(self.a.radio, self.a.radio_port), self.a.timeout
            )
            w.close()
            print("radio %s:%d is reachable" % (self.a.radio, self.a.radio_port), flush=True)
        except Exception as e:  # noqa: BLE001
            print("WARNING: radio %s:%d is not reachable right now (%s). Is the VPN up?"
                  % (self.a.radio, self.a.radio_port, e or type(e).__name__), flush=True)

    async def run(self):
        srv = await asyncio.start_server(self.handle, self.a.listen, self.a.port)
        print("K4 bridge listening on %s:%d -> radio %s:%d"
              % (self.a.listen, self.a.port, self.a.radio, self.a.radio_port), flush=True)
        if self.a.listen in ("0.0.0.0", ""):
            addrs = lan_addresses()
            if addrs:
                print("Set RemoteStick K4 host to one of: %s  (port %d)"
                      % (", ".join(addrs), self.a.port), flush=True)
        await self.check_radio()
        print("Ctrl+C to stop.", flush=True)
        async with srv:
            await srv.serve_forever()


def main():
    ap = argparse.ArgumentParser(description="TCP bridge from the LAN to an Elecraft K4 on the VPN.")
    ap.add_argument("--radio", required=True, help="K4 IP address or host name (on the VPN)")
    ap.add_argument("--radio-port", type=int, default=9205, help="K4 port (default 9205, plain)")
    ap.add_argument("--listen", default="0.0.0.0", help="local address to listen on (default all)")
    ap.add_argument("--port", type=int, default=9205, help="local port to listen on (default 9205)")
    ap.add_argument("--timeout", type=float, default=5.0, help="radio connect timeout in seconds")
    ap.add_argument("--tap", action="store_true",
                    help="print the CAT commands passing through (both directions); diagnosis only")
    ap.add_argument("--tap-only", default="FA,FB,MD,BN,AB,FT,FR,SB,SW",
                    help="comma-separated command prefixes to print with --tap ('' = all)")
    a = ap.parse_args()
    if a.radio_port == 9204:
        print("Port 9204 is the K4's TLS port. RemoteStick uses the plain port 9205.", file=sys.stderr)
    try:
        asyncio.run(Bridge(a).run())
    except KeyboardInterrupt:
        print("\nstopped")
    except OSError as e:
        print("cannot listen on %s:%d: %s" % (a.listen, a.port, e), file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
