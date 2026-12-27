# RAMstream

> **Not verified on real hardware**: Ver.0.1.0 is a development version. Host tests and a real compile for Arduino Nano have passed, but no real-hardware verification has been done yet (see "Verification status" below).

A C++11 header-only, Arduino-independent library that handles a fixed-capacity ring buffer stream-style (`<<` / `>>`). Part of the Stream series; split out as an individual library from the Phase 1 minimal prototype in the series planning repository.

With no hardware dependency it can serve as a relay buffer for serial, IMU, logging, WiFi/BLE and similar data, and as a small proof of the stream-state vocabulary (good / fail / eof) under the six principles (Low RAM / Low CPU / High Speed / High Quality / Low Storage / Very Useful).

- Version: **0.1.0** (`RAMSTREAM_VERSION`)
- Japanese version: [README.md](README.md)
- Changelog: [CHANGELOG.md](CHANGELOG.md)
- License: [LICENSE](LICENSE) (Low Copyright Custom License v2.4)

## Design decisions

- **Capacity is a template argument** (compile-time constant). No dynamic allocation, no virtual functions, no exceptions. Capacity 0 is rejected at compile time by `static_assert`.
- **No overwriting.** Writing to a full buffer fails and sets the `fail` state. It is deliberately not a ring buffer that silently discards old data (data loss must not be silent).
- **State is sticky.** While `fail` / `eof` is set, `<<` / `>>` do nothing. Recovery is only by an explicit `clear()` call, so processing cannot proceed past an unnoticed failure.
- **`clear()` and `discard()` are distinct.** `clear()` resets only the state and keeps the data (same meaning as `std::ios::clear`); `discard()` erases both data and state.
- **`peek()` does not dirty the state.** On an empty buffer it just returns `false` (for polling), whereas an empty `pop()` is an underflow and sets `eof|fail`.
- **Index type is minimized for the capacity.** `uint8_t` up to capacity 255, `uint16_t` up to 65535. Control RAM is 4 bytes at capacity 64 (buffer 64 + control 4 = `sizeof` 68, host-verified).
- **Namespace `ramstream`, type `RingBuffer<Capacity>`**, chosen not to collide with existing series namespaces.

## API

```cpp
#include "RAMstream.h"

ramstream::RingBuffer<64> rb;

rb << static_cast<uint8_t>(0x41);   // write (fail if full)
uint8_t v;
rb >> v;                            // read (eof|fail if empty, v unchanged)
if (!rb) { /* detect failure */ rb.clear(); }

rb.push(0x42);                      // bool-returning form
rb.pop(v);
rb.peek(v);                         // look at head without consuming (state unchanged)

uint8_t buf[16];
size_t n = rb.write(buf, 16);  // bulk write; fail on partial transfer
size_t m = rb.read(buf, 16);   // bulk read; eof|fail if short

rb.size(); rb.capacity(); rb.available();        // readable bytes
rb.available_to_write(); rb.empty(); rb.full();
rb.good(); rb.fail(); rb.eof(); rb.state();
rb.clear();    // reset state only
rb.discard();  // erase data and state
```

State meanings:

| State | Set when | Recovery |
| :--- | :--- | :--- |
| `fail` | write to full buffer, partial bulk transfer, NULL pointer | `clear()` or `discard()` |
| `eof` | read from empty buffer (`pop` / `>>` / short bulk read) | same |
| `good` | neither of the above | — |

Example: [`examples/RamRingBuffer/`](examples/RamRingBuffer/)

## Not supported (honestly)

- **Thread / interrupt safety is not guaranteed.** Sharing one buffer between an interrupt handler and the main loop needs user-side exclusion (e.g. interrupt-disabled sections). A lock-free single-producer/single-consumer form is a future consideration (it trades against constraints such as power-of-two capacity, so it was not included from the start).
- `<<` / `>>` for types other than `uint8_t` (number/string formatting) is not supported; it will be added only after the need is proven.
- Overwrite mode (discard old data, keep newest) is not supported; if logging use needs it, it will be considered as an explicit separate policy.
- No real-hardware verification yet (see below).

## Architectures

`architectures=*` in `library.properties`: the header is Arduino/hardware independent (C headers only) with no architecture-specific branches. However, the only real compile verified so far is Arduino Nano (AVR); compilation and hardware behavior on other architectures are unverified.

## Verification status (recorded in three layers)

| Layer | Content | Result |
| :--- | :--- | :--- |
| 1. Host | [`tests/host_test.cpp`](tests/host_test.cpp) (wrap-around, full, empty, partial bulk transfer, state transitions and reset, peek, capacity boundaries 1 / 255 / 256 / 300, long FIFO run, version constant) | **All pass** (34,761 checks, `g++ -std=c++11 -Wall -Wextra -Werror`) |
| 1. Host | ASan + UBSan build (`RAMSTREAM_SANITIZE=1 bash tests/run_host_tests.sh`) | **All pass** (34,761 checks) |
| 1. Host | Compile-failure check for capacity 0 ([`tests/compile_fail/capacity_zero.cpp`](tests/compile_fail/capacity_zero.cpp)) | **Confirmed** (rejected by `static_assert`) |
| 2. Real compile | [`examples/RamRingBuffer/`](examples/RamRingBuffer/) for Arduino Nano (`arduino:avr:nano`, AVR core 1.8.8) | **Success** (Flash 1,722 B / 30,720 B, RAM 266 B / 2,048 B, whole sketch including Serial output) |
| 3. Hardware | — | **Not done** |

## Development-internal documents

