"""Run a command in a private network whose only cable leads to another computer.

Each end holds one network namespace with one interface. Ethernet frames travel
in UDP datagrams between the two given addresses, for example over a VPN. The
command sees a two-computer LAN with broadcast. No system setting changes, and
neither end can reach the real network. Linux only, without root.

  lan_cable.py 192.0.2.1/30 LOCAL_ADDRESS REMOTE_ADDRESS COMMAND...
"""
import fcntl
import os
import socket
import struct
import subprocess
import sys
import threading

from .lan_network import DROP, verify

PORT = 47110
MTU = 1200  # frames must fit the 1280 bytes of a WireGuard link


def main():
    network, local, remote, *command = sys.argv[1:]
    outside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    outside.bind((local, PORT))
    outside.connect((remote, PORT))  # accept datagrams from the other end only

    user, group = os.getuid(), os.getgid()
    os.unshare(os.CLONE_NEWUSER | os.CLONE_NEWNET)
    for name, value in (("setgroups", "deny"), ("uid_map", f"0 {user} 1"), ("gid_map", f"0 {group} 1")):
        with open(f"/proc/self/{name}", "w") as setting:
            setting.write(value)
    inside = os.open("/dev/net/tun", os.O_RDWR | os.O_CLOEXEC)
    fcntl.ioctl(inside, 0x400454ca, struct.pack("16sH22x", b"mcr0", 0x1002))  # TUNSETIFF, TAP | NO_PI
    for args in (("link", "set", "lo", "up"), ("link", "set", "mcr0", "mtu", str(MTU)),
                 ("addr", "add", network, "brd", "+", "dev", "mcr0"), ("link", "set", "mcr0", "up")):
        subprocess.run(["ip", *args], check=True)
    verify([], {"lo", "mcr0"})

    def leave():
        while True:
            frame = os.read(inside, 2048)
            try:
                outside.send(frame)
            except OSError:
                pass  # the other end is not up yet, or gone: a cable without a peer

    def arrive():
        while True:
            try:
                os.write(inside, outside.recv(2048))
            except OSError:
                pass

    for relay in (leave, arrive):
        threading.Thread(target=relay, daemon=True).start()
    return subprocess.run([*DROP, *command]).returncode


if __name__ == "__main__":
    status = main()
    sys.stdout.flush()
    os._exit(status & 0xff)
