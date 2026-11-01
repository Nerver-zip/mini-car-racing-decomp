#!/usr/bin/env python3
"""Drain diagnostic output while retaining at most 16 MiB per file."""
import sys

remaining = 16 * 1024 * 1024
truncated = False
with open(sys.argv[1], "wb", buffering=0) as output:
    while True:
        block = sys.stdin.buffer.read(65536)
        if not block:
            break
        if len(block) > remaining:
            truncated = True
        if remaining:
            output.write(block[:remaining])
            remaining -= min(remaining, len(block))
    if truncated:
        output.write(b"\n[diagnostic output truncated]\n")
