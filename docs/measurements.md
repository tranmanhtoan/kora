# Measurements

## Memory on Windows

Measured on 2026-12-24 with a **Debug** build (`-O0 -g0`, lld, mimalloc off). A Release build is expected to use less
and has not been measured.

| State | Private working set, median | Range | Samples |
| --- | --- | --- | --- |
| Idle, chat open at the newest message | 101 MB | 101 to 107 MB | 20 |
| Scrolling through the chat | 105 MB | 103 to 107 MB | 37 |

Machine: Windows 11 Home Single Language 10.0.26300, AMD Ryzen 7 7435HS (16 threads), 23.7 GB RAM, NVIDIA GeForce
RTX 4060 Laptop GPU (driver 32.0.16.1047). Window 1280x800 at 125% scale, Direct3D 11.

This is not the signed-in app. `ram_probe` (`tests/ram_probe.cpp`) shows the real QML with one synthetic conversation of
3000 text messages: no account, no network, no images, avatars, stickers or history database, and none of the start-up
tuning in `main.cpp`. It is idle for 10 seconds, then scrolls for 15 seconds. Real use with media will need more.

To repeat it, build the `ram_probe` target and run:

    powershell -ExecutionPolicy Bypass -File scripts/measure-ram.ps1 -Probe <build>\ram_probe.exe -RuntimeDir <toolchain>\bin
