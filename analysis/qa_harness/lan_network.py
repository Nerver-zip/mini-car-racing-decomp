"""Disposable Linux native LAN test network. No Wine and no external routes.

Call reenter() first in the process supervisor. The parent receives a fresh
user and network namespace. A pipe holds a second network namespace open.
Only network setup helpers retain network administration capabilities.
"""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import selectors
import subprocess
import sys

DROP = ["setpriv", "--no-new-privs", "--bounding-set=-all", "--inh-caps=-all",
        "--ambient-caps=-all", "--"]


def netns():
    return os.readlink("/proc/self/ns/net")


def reenter(module):
    original = os.environ.get("MCR_LAN_OUTER_NETNS")
    if not original:
        os.environ["MCR_LAN_OUTER_NETNS"] = netns()
        os.execvp("unshare", ["unshare", "--user", "--map-root-user", "--net", "--fork",
                               "--kill-child", "--", sys.executable, "-m", module, *sys.argv[1:]])
    if original == netns() or os.geteuid() != 0 or os.getuid() != 0:
        raise RuntimeError("expected fresh user and network namespaces")
    interfaces = json.loads(subprocess.check_output(["ip", "-j", "link"]))
    if [i["ifname"] for i in interfaces] != ["lo"] or "UP" in interfaces[0]["flags"]:
        raise RuntimeError("network namespace was not empty")


def checked(prefix, *command):
    return subprocess.check_output([*prefix, *command], timeout=6, text=True)


def verify(prefix, wanted):
    links = json.loads(checked(prefix, "ip", "-j", "link"))
    if {i["ifname"] for i in links} != wanted or any("UP" not in i["flags"] for i in links):
        raise RuntimeError(f"unexpected network interfaces {links}")
    if checked(prefix, "ip", "route", "show", "default").strip():
        raise RuntimeError("unexpected default route")


@contextmanager
def isolated(module, network, degraded=False):
    reenter(module)
    checked([], "ip", "link", "set", "lo", "up")
    if network == "loopback":
        if degraded:
            raise ValueError("degradation requires the virtual LAN")
        verify([], {"lo"})
        yield [(DROP, "lo"), (DROP, "lo")]
        return
    if network != "lan":
        raise ValueError(network)
    helper = "import os,sys; print(os.readlink('/proc/self/ns/net'),flush=True); sys.stdin.buffer.read(1)"
    with subprocess.Popen(["unshare", "--net", "--", sys.executable, "-c", helper],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as child:
        try:
            with selectors.DefaultSelector() as poll:
                poll.register(child.stdout, selectors.EVENT_READ)
                if not poll.select(5):
                    raise TimeoutError("second namespace did not start")
                child_id = child.stdout.readline().strip()
            if child_id in ("", netns(), os.environ["MCR_LAN_OUTER_NETNS"]):
                raise RuntimeError("second network not isolated")
            enter = ["nsenter", "--target", str(child.pid), "--net", "--"]
            checked([], "ip", "link", "add", "mcr0", "type", "veth", "peer", "name", "mcr1")
            checked([], "ip", "link", "set", "mcr1", "netns", str(child.pid))
            checked(enter, "ip", "link", "set", "lo", "up")
            endpoints = []
            for i, prefix in enumerate(([], enter)):
                dev = f"mcr{i}"
                checked(prefix, "ip", "addr", "add", f"192.0.2.{i+1}/30", "brd", "+", "dev", dev)
                checked(prefix, "ip", "link", "set", dev, "up")
                if degraded:
                    checked(prefix, "tc", "qdisc", "add", "dev", dev, "root", "netem",
                            "delay", "6ms", "1ms", "loss", "0.25%", "duplicate", "0.5%",
                            "reorder", "3%", "seed", str(610+i))
                verify(prefix, {"lo", dev})
                endpoints.append(([*prefix, *DROP], dev))
            print("Native LAN", netns(), child_id, "degraded", degraded, flush=True)
            yield endpoints
        finally:
            child.stdin.close()
            try:
                child.wait(3)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(3)


def main():
    from .lan_processes import run

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("peer", type=Path)
    parser.add_argument("--network", choices=["loopback", "lan"], default="lan")
    parser.add_argument("--degraded", action="store_true")
    args = parser.parse_args()
    with isolated("analysis.qa_harness.lan_network", args.network, args.degraded) as endpoints:
        run(args.peer, "pair", "11", endpoints)
        run(args.peer, "slow", "44", endpoints[::-1])


if __name__ == "__main__":
    main()
