// diag/uds/client.cpp

#include "diag/uds/client.hpp"
#include "diag/core/endian.hpp"
#include "diag/core/logger.hpp"

namespace diag::uds {

using core::Error;
using core::Result;
using core::Task;

UdsClient::UdsClient(doip::DoipClient& d, ClientTimings t) : doip_(d), t_(t) {}

Task<Result<Response>> UdsClient::send(Request req) {
    auto bytes = encode_request(req);
    auto deadline = t_.p2_client;
    while (true) {
        auto r = co_await doip_.request(std::span<const std::byte>(bytes), deadline);
        if (!r) co_return r.error();
        Response resp = decode_response(r.value());
        if (resp.negative && resp.nrc == Nrc::RequestCorrectlyReceivedResponsePending) {
            deadline = t_.p2_star_client;
            continue;
        }
        co_return resp;
    }
}

Task<Result<Response>> UdsClient::diagnostic_session_control(SessionType s) {
    Request r; r.sid = static_cast<uint8_t>(Sid::DiagnosticSessionControl);
    r.data.push_back(std::byte{static_cast<uint8_t>(s)});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::ecu_reset(ResetType t) {
    Request r; r.sid = static_cast<uint8_t>(Sid::EcuReset);
    r.data.push_back(std::byte{static_cast<uint8_t>(t)});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::tester_present(bool suppress) {
    Request r; r.sid = static_cast<uint8_t>(Sid::TesterPresent);
    r.data.push_back(std::byte{suppress ? uint8_t(0x80) : uint8_t(0x00)});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::read_data_by_identifier(uint16_t did) {
    uint16_t arr[] = {did};
    co_return co_await read_data_by_identifier(std::span<const uint16_t>(arr, 1));
}

Task<Result<Response>> UdsClient::read_data_by_identifier(std::span<const uint16_t> dids) {
    Request r; r.sid = static_cast<uint8_t>(Sid::ReadDataByIdentifier);
    for (auto d : dids) {
        std::byte b[2]; core::store_be16(b, d);
        r.data.push_back(b[0]); r.data.push_back(b[1]);
    }
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::write_data_by_identifier(uint16_t did,
                                                           std::span<const std::byte> data) {
    Request r; r.sid = static_cast<uint8_t>(Sid::WriteDataByIdentifier);
    std::byte b[2]; core::store_be16(b, did);
    r.data.push_back(b[0]); r.data.push_back(b[1]);
    r.data.insert(r.data.end(), data.begin(), data.end());
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::clear_diagnostic_information(uint32_t group) {
    Request r; r.sid = static_cast<uint8_t>(Sid::ClearDiagnosticInformation);
    r.data.push_back(std::byte{static_cast<uint8_t>((group >> 16) & 0xFF)});
    r.data.push_back(std::byte{static_cast<uint8_t>((group >> 8) & 0xFF)});
    r.data.push_back(std::byte{static_cast<uint8_t>(group & 0xFF)});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::read_dtc_information_by_status_mask(uint8_t mask) {
    Request r; r.sid = static_cast<uint8_t>(Sid::ReadDtcInformation);
    r.data.push_back(std::byte{static_cast<uint8_t>(DtcSubFn::ReportDtcByStatusMask)});
    r.data.push_back(std::byte{mask});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::routine_control(RoutineControlType op, uint16_t rid,
                                                  std::span<const std::byte> data) {
    Request r; r.sid = static_cast<uint8_t>(Sid::RoutineControl);
    r.data.push_back(std::byte{static_cast<uint8_t>(op)});
    std::byte b[2]; core::store_be16(b, rid);
    r.data.push_back(b[0]); r.data.push_back(b[1]);
    r.data.insert(r.data.end(), data.begin(), data.end());
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::security_access(uint8_t level, KeyDeriver kd) {
    Request req_seed; req_seed.sid = static_cast<uint8_t>(Sid::SecurityAccess);
    req_seed.data.push_back(std::byte{level}); // odd -> request seed
    auto sr = co_await send(std::move(req_seed));
    if (!sr) co_return sr.error();
    if (sr.value().negative) co_return sr.value();

    std::span<const std::byte> seed(sr.value().data);
    auto key = kd(seed);
    Request req_key; req_key.sid = static_cast<uint8_t>(Sid::SecurityAccess);
    req_key.data.push_back(std::byte{static_cast<uint8_t>(level + 1)});
    req_key.data.insert(req_key.data.end(), key.begin(), key.end());
    co_return co_await send(std::move(req_key));
}

Task<Result<Response>> UdsClient::communication_control(CommCtrlType op, uint8_t comm_type) {
    Request r; r.sid = static_cast<uint8_t>(Sid::CommunicationControl);
    r.data.push_back(std::byte{static_cast<uint8_t>(op)});
    r.data.push_back(std::byte{comm_type});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::control_dtc_setting(bool on) {
    Request r; r.sid = static_cast<uint8_t>(Sid::ControlDtcSetting);
    r.data.push_back(std::byte{static_cast<uint8_t>(on ? 0x01 : 0x02)});
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::request_download(uint8_t df, uint8_t fmt,
                                                   std::span<const std::byte> addr,
                                                   std::span<const std::byte> sz) {
    Request r; r.sid = static_cast<uint8_t>(Sid::RequestDownload);
    r.data.push_back(std::byte{df});
    r.data.push_back(std::byte{fmt});
    r.data.insert(r.data.end(), addr.begin(), addr.end());
    r.data.insert(r.data.end(), sz.begin(), sz.end());
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::transfer_data(uint8_t block_seq,
                                                std::span<const std::byte> data) {
    Request r; r.sid = static_cast<uint8_t>(Sid::TransferData);
    r.data.push_back(std::byte{block_seq});
    r.data.insert(r.data.end(), data.begin(), data.end());
    co_return co_await send(std::move(r));
}

Task<Result<Response>> UdsClient::request_transfer_exit() {
    Request r; r.sid = static_cast<uint8_t>(Sid::RequestTransferExit);
    co_return co_await send(std::move(r));
}

Task<Result<void>> UdsClient::download(std::span<const std::byte> image,
                                       uint32_t memory_address,
                                       uint32_t memory_size) {
    std::byte addr[4], size[4];
    core::store_be32(addr, memory_address);
    core::store_be32(size, memory_size);
    auto rd = co_await request_download(0x00, 0x44, addr, size);
    if (!rd) co_return rd.error();
    if (rd.value().negative)
        co_return Error::uds(static_cast<int>(rd.value().nrc), "request_download");
    // Default block size 0x0FF2 if server didn't tell us.
    uint32_t max_block = 0x0FF0;
    if (rd.value().data.size() >= 2) {
        uint8_t fmt = static_cast<uint8_t>(rd.value().data[0]);
        uint8_t n   = (fmt >> 4) & 0x0F;
        if (n > 0 && rd.value().data.size() >= 1u + n) {
            uint32_t v = 0;
            for (uint8_t i = 0; i < n && i < 4; ++i) {
                v = (v << 8) |
                    static_cast<uint8_t>(rd.value().data[1 + i]);
            }
            if (v > 2 && v < 0x100000) max_block = v - 2; // minus SID+seq
        }
    }

    uint8_t seq = 1;
    std::size_t off = 0;
    while (off < image.size()) {
        std::size_t chunk = std::min<std::size_t>(max_block, image.size() - off);
        auto td = co_await transfer_data(seq, image.subspan(off, chunk));
        if (!td) co_return td.error();
        if (td.value().negative)
            co_return Error::uds(static_cast<int>(td.value().nrc), "transfer_data");
        off += chunk;
        seq = static_cast<uint8_t>(seq + 1);
    }
    auto ex = co_await request_transfer_exit();
    if (!ex) co_return ex.error();
    if (ex.value().negative)
        co_return Error::uds(static_cast<int>(ex.value().nrc), "request_transfer_exit");
    co_return Result<void>{};
}

} // namespace diag::uds
