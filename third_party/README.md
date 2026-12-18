---
title: "Vendored third-party sources"
summary: "Origin, version, hash, license and use of every third-party file committed to the repository."
category: directory-guide
status: current
tags:
  - dependencies
  - licensing
  - packaging
---

# Vendored third-party sources

Every file here is an unmodified upstream release. They are committed so that
a build needs no downloads. Replace a whole directory to update one.

| Directory | Version | Origin | SHA-256 of the download | License | Used by |
| --- | --- | --- | --- | --- | --- |
| `khronos` | OpenGL registry headers | Khronos registry | see file headers | MIT | game renderer |
| `imgui` | 1.93.1 | `github.com/ocornut/imgui`, tag `v1.93.1` | `ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af` | MIT | launcher interface |
| `miniz` | 3.1.2 | `github.com/richgel999/miniz`, release zip | `f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a` | MIT | packages |
| `monocypher` | 4.0.3 | `monocypher.org`, release tarball | `8cc9bc341a66249016db9bd70e9142d8d0aef9945973744b1ac05dbc55d8ee66` | CC0 or BSD-2 | Ed25519 signatures |
| `nlohmann` | 3.12.0 | `github.com/nlohmann/json`, single header | `aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63` | MIT | launcher records |
| `barlow` | commit `dc2940e2e04e` | `github.com/jpt/barlow` | per file, below | OFL 1.1 | launcher text |

| Font | SHA-256 |
| --- | --- |
| `Barlow-Medium.ttf` | `2f51d2a9de6641d33bc2a7c3e7081c37388587377430cc99c89d0d514c52f687` |
| `Barlow-SemiBold.ttf` | `4921fa2882d1835d2f487b3b1121ba483373726c50f92f5381d078846e36f61d` |
| `BarlowCondensed-ExtraBoldItalic.ttf` | `86d1f2d671023cfc88dd216bd118039f5942ca01aa48495e491fea51df52c022` |
| `BarlowCondensed-SemiBold.ttf` | `31f11ff391c790a36b977fc01e0880656762ac26f6634a0e6ff4f80c7d4c534f` |
| `OFL.txt` | `186d750eb496a4c17a76385f82be6aea2ac1cf2de074a811d63786cf374ea73f` |

The game and the headless simulation link none of these except the Khronos
headers. libcurl and, on Linux, Mbed TLS are built from hash-pinned releases
in `packaging/docker/`; a development build uses the system's libcurl. Every
player package carries the license texts in `NOTICES.txt`.
