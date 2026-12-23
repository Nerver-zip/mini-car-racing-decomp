"""Run one LAN peer on another computer over SSH, for the application matrix.

The peer gets a private X server there, as here. Its files live in a scratch copy
of the harness (REMOTE_ROOT, see `install`) and are copied back while it runs, so
the supervisor reads them as if the peer were local. The race itself uses the
real network between the two computers, not SSH. Programs in REMOTE_ROOT/bin are
preferred there: Xvfb 26.1 reports a 1280x1024 screen whatever its size is, and a
21.1 binary can be placed in it.
"""
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
REMOTE_ROOT = ".cache/mcr-lan-peer"  # below the remote home
OURS = ("initial.ini", "launch.json", "commands.txt", "path.json", "course.txt", "worker.log")


def rsync(*args):
    subprocess.run(["rsync", "-a", *map(str, args)], check=True, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL)


def install(host, *files):
    """Copy the harness, the game and its data. Only what differs is sent."""
    subprocess.run(["ssh", host, f"mkdir -p {REMOTE_ROOT}/analysis/raw/mcr16/native"], check=True,
                   stdin=subprocess.DEVNULL)
    names = ["analysis/qa_harness", "analysis/scripts",
             *(str(Path(f).resolve().relative_to(ROOT)) for f in files)]
    rsync("--relative", "--exclude=__pycache__", *(f"{ROOT}/./{n}" for n in names),
          f"{host}:{REMOTE_ROOT}/")


def prefix(host):
    return [sys.executable, "-m", "analysis.qa_harness.lan_remote", host]


def clock_offset(host):
    """What to add to that computer's steady clock to get ours, in microseconds."""
    echo = "import sys,time\nfor _ in sys.stdin: print('T', time.monotonic_ns(), flush=True)"
    samples = []
    with subprocess.Popen(["ssh", host, f"python3 -c {shlex.quote(echo)}"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as clock:
        for _ in range(20):
            before = time.monotonic_ns()
            print(file=clock.stdin, flush=True)
            theirs = int(re.search(r"T (\d+)", clock.stdout.readline())[1])
            after = time.monotonic_ns()
            samples.append((after-before, (before+after)//2-theirs))
        clock.stdin.close()
    trip, offset = min(samples)
    print(f"clock offset {offset} ns, within {trip//2000} us", file=sys.stderr)
    return offset // 1000


def aligned(timing, host):
    """A copy of that computer's timing file on our clock."""
    offset = clock_offset(host)
    rows = (line.split() for line in timing.read_text().splitlines())
    result = timing.with_name("timing-aligned")
    result.write_text("".join(f"{' '.join([code, str(int(at)+offset), *rest])}\n"
                              for code, at, *rest in rows))
    return result


def main():
    host, *command = sys.argv[1:]
    out = Path(command[-1])
    # A shell may print something of its own when it starts.
    home = re.search(r"^HOME=(/\S+)$", subprocess.check_output(
        ["ssh", host, "echo; echo HOME=$HOME"], text=True, stdin=subprocess.DEVNULL), re.M)[1]
    there = f"{home}/{REMOTE_ROOT}"

    def translated(text):
        return text.replace(str(ROOT), there)

    folder = f"{host}:{translated(str(out))}/"
    launch = out / "launch.json"
    local = launch.read_text()
    json.loads(local)
    rsync("--mkpath", "--exclude=worker.log", f"{out}/", folder)
    subprocess.run(["ssh", host, f"cat > {shlex.quote(translated(str(launch)))}"],
                   input=translated(local), text=True, check=True)
    lock = threading.Lock()
    done = threading.Event()

    def pull(*options):
        with lock:
            rsync("--inplace", *options, *(f"--exclude={name}" for name in OURS), folder, f"{out}/")

    def follow():
        while not done.wait(.1):
            pull("--append")

    remote = ["env", "-u", "DISPLAY", "-u", "WAYLAND_DISPLAY", "-u", "XAUTHORITY", "LP_NUM_THREADS=2",
              f"PATH={there}/bin:/usr/bin:/bin",
              *(["python3" if c == sys.executable else translated(c) for c in command])]
    with subprocess.Popen(["ssh", host, f"cd {shlex.quote(there)} && exec {shlex.join(remote)}"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as peer:
        def forward():
            for line in sys.stdin.buffer:
                if json.loads(line)[0] == "drive":
                    rsync(*(p for p in (out / "path.json", out / "course.txt") if p.exists()), folder)
                peer.stdin.write(line)
                peer.stdin.flush()
            peer.stdin.close()

        threading.Thread(target=forward, daemon=True).start()
        threading.Thread(target=follow, daemon=True).start()
        for line in peer.stdout:
            # What the peer wrote before it answered must be here first.
            start = min((i for i in (line.find(b"{"), line.find(b"OK")) if i >= 0), default=None)
            if start is None:
                continue
            pull("--append")
            line = line[start:]
            sys.stdout.buffer.write(line)
            sys.stdout.buffer.flush()
        status = peer.wait()
    done.set()
    pull("--ignore-times")
    return status


if __name__ == "__main__":
    sys.exit(main())
