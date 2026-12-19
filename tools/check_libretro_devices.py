"""Drive descriptor, device and loopback I/O checks through the libretro ABI."""
import os
from pathlib import Path
import shutil
import socketserver
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class Probe(socketserver.StreamRequestHandler):
    def wait_for_close(self):
        # Accept the request but never send a response.
        start = time.monotonic()
        self.request.settimeout(6)
        if not self.rfile.read(1):
            self.server.disconnected = time.monotonic() - start
            self.server.closed.set()

    def handle(self):
        self.request.settimeout(4)
        first = self.rfile.read(1)
        self.server.requests.append(first)
        if first == b"Z":
            if getattr(self.server, "stall", None) == "TCP":
                return self.wait_for_close()
            self.wfile.write(b"K")
        elif first == b"G":
            while self.rfile.readline(4096) not in (b"\r\n", b"\n", b""):
                pass
            if getattr(self.server, "stall", None) == "HTTP":
                return self.wait_for_close()
            if getattr(self.server, "reuse", False):
                self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nConnection: keep-alive\r\n\r\nA")
                if not self.rfile.readline(4096).startswith(b"GET /second "):
                    return
                while self.rfile.readline(4096) not in (b"\r\n", b"\n", b""):
                    pass
                self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nConnection: close\r\n\r\nB")
                return
            self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nConnection: close\r\n\r\nA")


def main(work, frontend, core):
    if not shutil.which("javac"):
        print("SKIP javac not installed")
        return 77
    stubs = subprocess.check_output(
        [sys.executable, ROOT / "tools/midp_stubs.py", "--quiet", "--out", work / "stubs"],
        text=True).strip()
    subprocess.run(["javac", "--release", "8", "-nowarn", "-classpath", stubs, "-d", work,
                    ROOT / "tests/featuredemo/PortDemo.java"], check=True)
    jar = work / "My Probe.jar"
    with zipfile.ZipFile(jar, "w") as bundle:
        bundle.writestr("META-INF/MANIFEST.MF",
                        "Manifest-Version: 1.0\r\nMIDlet-1: Bad, , WrongClass\r\n"
                        "Probe-Value: jar\r\nProbe-Manifest: ok\r\n\r\n")
        for cls in work.glob("*.class"):
            bundle.write(cls, cls.name)
    jad = work / "launch.JAD"

    def run(*args, expect=()):
        cmd = [frontend, "--core", core, "--jar", jad, "--frames", "45", "--pace-us", "1500",
               "--save-dir", work / "save", *args]
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=45,
                                env=dict(os.environ, NO_PROXY="127.0.0.1", no_proxy="127.0.0.1"))
        log = result.stdout + result.stderr
        missing = [key for key in expect if key not in log]
        if result.returncode or missing:
            print(log)
            raise RuntimeError(f"frontend exited {result.returncode}, missing {missing}")
        return log

    with socketserver.TCPServer(("127.0.0.1", 0), Probe) as server:
        server.requests = []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        attrs = ("\ufeffMIDlet-1: Probe, , PortDemo\r\n\r\nProbe-Value: jad\r\n"
                 f"Probe-Port: {server.server_address[1]}\r\n"
                 f"MIDlet-Jar-Size: {jar.stat().st_size}\r\n"
                 "MIDlet-Jar-URL: My%20Probe.jar\r\n")
        jad.write_bytes(attrs.encode())
        base = run("--legacy-options", "--sensor-check", "--strong-only",
                   "--set", "nano_j2me_sensors=enabled",
                   expect=("PORT property=jad/ok", "PORT acceleration=9806",
                           "PORT angular_velocity=500", "PORT luminance=42000",
                           "PORT radio=absent", "PORT http=failed", "PORT tcp=failed",
                           "PASS unserialize_after_reset"))
        if server.requests:
            raise RuntimeError("network active by default")
        print("PASS JAD overrides, reset and state, sensors, strong motor fallback, offline defaults")
        if "key=nano_j2me_network " in base:
            server.reuse = True
            jad.write_bytes((attrs + "Probe-Reuse: yes\r\n").encode())
            run("--set", "nano_j2me_network=enabled", expect=(
                "PORT http=200/65", "PORT reuse=200/66", "PORT tcp=75", "serialize_size=0", "PORT acceleration=absent"))
            if server.requests != [b"G", b"Z"]:
                raise RuntimeError(f"unexpected loopback requests {server.requests}")
            print("PASS MIDlet HTTP keep-alive across two requests and TCP loopback")
            server.reuse = False
            jad.write_bytes(attrs.encode())
            for protocol in ("HTTP", "TCP"):
                server.closed = threading.Event()
                server.disconnected = None
                server.stall = protocol
                run("--set", "nano_j2me_network=enabled", expect=("serialize_size=0",))
                server.closed.wait(1)
                server.stall = None
                elapsed = server.disconnected
                if elapsed is None or elapsed > 2:
                    raise RuntimeError(f"unload left {protocol} pending for {elapsed}s")
                print(f"PASS unload cancelled stalled {protocol} in {elapsed:.3f}s")
        elif os.environ.get("NJ_REQUIRE_NETWORK") == "1":
            raise RuntimeError("network option missing in network build")
        else:
            print("SKIP build without libcurl")
        enabled = ["--set", "nano_j2me_deterministic=enabled",
                   "--set", "nano_j2me_sensors=enabled"]
        for name in ("network", "bluetooth"):
            if f"key=nano_j2me_{name} " in base:
                enabled += ["--set", f"nano_j2me_{name}=enabled"]
        count = len(server.requests)
        run(*enabled, expect=("PORT http=failed", "PORT tcp=failed", "PORT radio=absent",
                              "PORT acceleration=absent", "PASS unserialize_after_reset"))
        if len(server.requests) != count:
            raise RuntimeError("deterministic game reached a loopback service")
        print("PASS deterministic timing isolates external inputs and keeps save states")
        if "key=nano_j2me_bluetooth " in base:
            # Query the local adapter only. Never pair or contact a peer.
            log = run("--set", "nano_j2me_bluetooth=enabled")
            if "BlueZ RFCOMM client enabled" in log and "PORT radio=true" in log:
                print("PASS local BlueZ adapter")
            elif "no active BlueZ adapter" in log and "PORT radio=absent" in log:
                print("PASS no-adapter fallback")
            else:
                raise RuntimeError(log)
        server.shutdown()
    for bad in ("../My Probe.jar", "%2e%2e%2fMy%20Probe.jar", "https://localhost/a.jar",
                "My%00Probe.jar", "C:%5cMy%20Probe.jar", "My%20Probe.jar%"):
        jad.write_bytes(attrs.replace("My%20Probe.jar", bad).encode())
        run("--expect-load-fail")
    jad.write_bytes(attrs.replace(str(jar.stat().st_size), "1").encode())
    run("--expect-load-fail")
    print("PASS rejected invalid JAD paths and incorrect size")
    return 0


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="nj-ports-") as folder:
        sys.exit(main(Path(folder), Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()))
