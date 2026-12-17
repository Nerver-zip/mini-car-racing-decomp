"""Exercise independent LAN endpoints. Only the UDP rendezvous port is shared.

Peers may mix builds: pass several executables and process n uses
executable n modulo their count. On a non-Windows host a Windows `.exe`
runs through Wine with the prefix from WINEPREFIX (the caller isolates it
and unsets the display); on Windows it runs directly.
"""
import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import subprocess
import tempfile
import time


def launch(stack, command):
    folder = Path(stack.enter_context(tempfile.TemporaryDirectory()))
    log = stack.enter_context(open(folder / "peer.log", "wb"))
    proc = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)

    def cleanup():
        if proc.poll() is None:
            proc.kill()
        proc.wait(timeout=5)
    stack.callback(cleanup)
    return proc, log


def output(log):
    # Separate read handle, so observing the journal cannot affect its writer.
    return Path(log.name).read_text(errors="replace")


def wait_for(process, marker, timeout=6):
    until = time.monotonic() + timeout
    proc, log = process
    while time.monotonic() < until:
        for line in output(log).splitlines():
            if line.startswith(marker):
                return line.split()
        if proc.poll() is not None:
            break
        time.sleep(.01)
    raise RuntimeError(f"missing {marker} in process {proc.pid}")


def command(exe):
    # Wine gets no audio driver: a Windows peer must never reach the host's sound server.
    return (["env", "WINEDLLOVERRIDES=mscoree,mshtml,winepulse.drv,winealsa.drv,wineoss.drv=",
             "SDL_AUDIO_DRIVER=dummy", "wine", str(exe)]
            if str(exe).lower().endswith(".exe") and os.name != "nt" else [str(exe)])


def run(exe, case, seats, endpoints=None):
    exes = exe if isinstance(exe, (list, tuple)) else [exe]
    if endpoints is None:
        endpoints = [([], "loopback")] * len(seats)
    total = str(sum(int(n) for n in seats))
    peers = []
    with ExitStack() as stack:
        try:
            for n, (count, (prefix, interface)) in enumerate(zip(seats, endpoints, strict=True)):
                role = "guest" if n else "host"
                peer = launch(stack, [*prefix, *command(exes[n % len(exes)]), role, case,
                                      interface, count, total, port if n else "0"])
                peers.append(peer)
                if not n:
                    _, port, tcp, session = wait_for(peer, "LISTEN ")
                    assert int(port) and int(tcp) and int(session)
            if case in ("kill", "hang"):
                wait_for(peers[1], "STOPPED", timeout=10)
                if case == "kill":
                    peers[1][0].kill()
            active = peers[:1] if case in ("kill", "hang") else peers
            timeout = 32 if case == "hang" else 18
            until = time.monotonic() + timeout
            while time.monotonic() < until:
                codes = [p.poll() for p, _ in active]
                if any(c for c in codes):
                    raise RuntimeError(f"peer failed {codes}")
                if all(c == 0 for c in codes):
                    break
                time.sleep(.02)
            else:
                raise TimeoutError(f"{case} failed to exit")
            generations = []
            for _, log in active:
                reports = [line.split()[1:] for line in output(log).splitlines()
                           if line.startswith("PASS ")]
                if len(reports) != (2 if case == "pair" else 1):
                    raise RuntimeError(f"missing peer reports {reports}")
                ids = [r[0] for r in reports]
                if len(set(ids)) != len(ids) or (generations and generations != ids):
                    raise RuntimeError("reused or mismatched generation")
                generations = ids
                print(f"{case} {seats} {reports}", flush=True)
        except BaseException:
            for p, log in peers:
                print(f"process {p.pid}\n{output(log)}", flush=True)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("peer", type=Path, nargs="+")
    parser.add_argument("--case", choices=["pair", "slow", "kill", "hang", "leave", "corrupt"])
    parser.add_argument("--seats", default="11")
    args = parser.parse_args()
    if args.case:
        run(args.peer, args.case, args.seats)
    else:
        for case, seats in (("pair","11"), ("slow","44"), ("slow","212"), ("leave","12"),
                            ("corrupt","11"), ("kill","12"), ("hang","11")):
            run(args.peer, case, seats)


if __name__ == "__main__":
    main()
