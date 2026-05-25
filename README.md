# diag — DoIP / UDS 个人学习项目

> **声明**：这是一个个人学习项目，主要用于对 DoIP 协议（ISO 13400-2）的深刻理解。
> 项目从零实现协议栈，以"造轮子"的方式深入掌握 DoIP/UDS 的报文格式、状态机、
> 诊断交互流程及网络模型。不适用于生产环境。

## 项目动机

- **深入理解 DoIP**：通过亲手编解码每一条 DoIP 报文，理解 Vehicle Identification、
  Routing Activation、Diagnostic Message 等核心流程的细节与边界条件。
- **同步学习 UDS**：DoIP 是传输层，UDS（ISO 14229-1）是应用层，二者密不可分。
  实现 UDS 服务有助于理解诊断会话、安全访问、数据传输等完整链路。
- **实践现代 C++**：以 C++20 协程、`std::variant`、concepts 等特性构建异步网络框架，
  在实际场景中练习而非停留在语法层面。
- **跨平台网络编程**：基于 `epoll`/`kqueue`/IOCP 实现事件驱动 reactor，
  理解不同 OS 下异步 I/O 的差异与统一抽象。

## 技术特点

- **纯 C++20**：协程（`Task<T>`）、`std::span`、`std::variant`、concepts，
  仅依赖标准库与操作系统原生 API（OpenSSL 可选，用于 DoIP over TLS）。
- **跨平台 Reactor**：Linux `epoll`、macOS `kqueue`、Windows `select`（预留 IOCP 接口）。
- **双端实现**：Tester（客户端）与 ECU（服务端）对称实现，便于协议交互验证。
- **DoIP 完整流程**：Vehicle Identification/Announcement、Routing Activation、
  Diagnostic Message + ACK/NACK、Alive Check、Entity Status、UDP Discovery。
- **UDS 常用服务**：Session、SecurityAccess、TesterPresent、ECUReset、
  ReadDTC/Clear、ReadDID/WriteDID、RoutineControl、CommunicationControl、
  ControlDTCSetting、RequestDownload/TransferData/RequestTransferExit，含 `0x78` pending 处理。
- **工具**：`doipctl`（CLI 诊断测试工具）和 `ecu_sim`（INI 驱动的 ECU 模拟器）。
- **PCAP**：纯 C++ PCAP 读写，支持离线 DoIP/UDS 报文解析回放。

## 构建

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

构建选项：

| 选项                       | 默认值 | 说明                          |
| -------------------------- | ------ | ----------------------------- |
| `-DDIAG_WITH_TLS=ON`       | OFF    | 启用 DoIP over TLS（需 OpenSSL）|
| `-DDIAG_BUILD_TOOLS=OFF`   | ON     | 跳过 `doipctl` / `ecu_sim`    |
| `-DDIAG_BUILD_TESTS=OFF`   | ON     | 跳过测试                      |
| `-DDIAG_ENABLE_ASAN=ON`    | OFF    | 启用 AddressSanitizer + UBSan |

已验证平台：macOS（AppleClang）、Linux（GCC/Clang）。Windows 使用 select reactor 可正常构建。

## 快速上手

启动模拟 ECU：

```bash
./build/tools/ecu_sim/ecu_sim --config examples/ecu.ini --port 13400
```

使用 Tester 进行诊断：

```bash
./build/tools/doipctl/doipctl discover --iface lo0
./build/tools/doipctl/doipctl session 0x1000 --sa 0x0E03 --ta 0x1000 --mode extended
./build/tools/doipctl/doipctl read 0x1000 0xF190
./build/tools/doipctl/doipctl routine start 0x0202
./build/tools/doipctl/doipctl replay capture.pcap
```

C++ 库方式调用（见 `examples/`）：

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

## 目录结构

```
include/diag/
  core/    endian, buffer, result, task, logger, cancellation
  net/     socket, reactor (epoll/kqueue/select), timer, tls
  doip/    message, codec, client, server, discovery
  uds/     services, nrc, pdu, session, security, client, server
  pcap/    pcap reader/writer with DoIP/UDS decoder
src/       实现文件（与头文件一一对应）
tools/
  doipctl/ 命令行诊断测试工具
  ecu_sim/ INI 驱动的 ECU 模拟器
tests/     单元测试与集成测试（无 gtest 依赖）
examples/  最小化 tester/ECU 示例 + ecu.ini 配置
```

## License

BSD-2-Clause
