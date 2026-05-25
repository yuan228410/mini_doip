# diag — DoIP / UDS Framework

High-performance cross-platform DoIP (ISO 13400-2:2019) + UDS (ISO 14229-1:2020)
protocol stack written in C++20. Depends only on the C++ standard library and
OS-native APIs (OpenSSL optional, for DoIP over TLS).

## Highlights

- **Pure C++20**: coroutines (`Task<T>`), `std::span`, `std::variant`,
  concepts. No Boost/ASIO/Protobuf — only libc + OS sockets.
- **Cross-platform reactor**: `epoll` on Linux, `kqueue` on macOS/BSD,
  `select`-based fallback on Windows (IOCP-ready interface).
- **Both sides**: Tester (client) and ECU (server) implemented symmetrically.
- **DoIP**: Vehicle Identification/Announcement, Routing Activation, Diagnostic
  Message + ACK/NACK, Alive Check, Entity Status, UDP discovery.
- **UDS**: Session, SecurityAccess, TesterPresent, ECUReset, ReadDTC/Clear,
  ReadDID/WriteDID, RoutineControl, CommunicationControl, ControlDTCSetting,
  RequestDownload/TransferData/RequestTransferExit. `0x78` pending handling.
- **Tools**: `doipctl` (CLI tester) and `ecu_sim` (INI-driven ECU simulator).
- **PCAP**: pure-C++ classic PCAP reader/writer with offline DoIP/UDS decode.

## Build

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Options:

| Option                     | Default | Meaning                                  |
| -------------------------- | ------- | ---------------------------------------- |
| `-DDIAG_WITH_TLS=ON`       | OFF     | DoIP over TLS (requires OpenSSL)         |
| `-DDIAG_BUILD_TOOLS=OFF`   | ON      | skip `doipctl` / `ecu_sim`               |
| `-DDIAG_BUILD_TESTS=OFF`   | ON      | skip tests                               |
| `-DDIAG_ENABLE_ASAN=ON`    | OFF     | AddressSanitizer + UBSan                 |

Tested on macOS (AppleClang), Linux (GCC/Clang). Windows builds produce the
same libraries using the `select`-based reactor.

## Quick Start

Launch a simulated ECU:

```
./build/tools/ecu_sim/ecu_sim --config examples/ecu.ini --port 13400
```

Run a Tester against it:

```
./build/tools/doipctl/doipctl discover --iface lo0
./build/tools/doipctl/doipctl session 0x1000 --sa 0x0E03 --ta 0x1000 --mode extended
./build/tools/doipctl/doipctl read 0x1000 0xF190
./build/tools/doipctl/doipctl routine start 0x0202
./build/tools/doipctl/doipctl replay capture.pcap
```

Or use the library directly from C++ (see `examples/`):

```cpp
#include "diag/doip/client.hpp"
#include "diag/uds/client.hpp"

auto reactor = diag::net::make_reactor();
diag::doip::Client doip(*reactor);
co_await doip.connect(endpoint);
co_await doip.activate_routing(0x0E03, 0x1000);
diag::uds::Client uds(doip);
auto rsp = co_await uds.read_data_by_identifier(0xF190);
```

## Layout

```
include/diag/
  core/    endian, buffer, result, task, logger, cancellation
  net/     socket, reactor (epoll/kqueue/select), timer, tls
  doip/    message, codec, client, server, discovery
  uds/     services, nrc, pdu, session, security, client, server
  pcap/    pcap reader/writer with DoIP/UDS decoder
src/       implementation (1:1 with headers)
tools/
  doipctl/ command-line tester (discover/session/read/write/routine/replay)
  ecu_sim/ INI-driven ECU simulator
tests/     self-contained unit & integration tests (no gtest dependency)
examples/  minimal tester/ECU demos + sample ecu.ini
```

See `.comate/specs/doip-uds-framework/doc.md` for the full architecture and
requirements spec, `tasks.md` for the task breakdown and `summary.md` for the
delivery summary.

## License

BSD-2-Clause (per-file headers).
