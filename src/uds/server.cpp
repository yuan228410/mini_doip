// diag/uds/server.cpp
#include "diag/uds/server.hpp"
#include "diag/core/endian.hpp"
#include "diag/core/logger.hpp"

namespace diag::uds {

using core::Task;

namespace {
RawResponse neg(uint8_t sid, Nrc n) { return build_negative(sid, n); }
RawResponse pos(uint8_t sid, std::span<const std::byte> data) {
    return build_positive(sid, data);
}
} // namespace

UdsServer::UdsServer() {
    register_sid(static_cast<uint8_t>(Sid::DiagnosticSessionControl),
        [this](Request r, Context c) { return sv_session_control(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::EcuReset),
        [this](Request r, Context c) { return sv_ecu_reset(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::TesterPresent),
        [this](Request r, Context c) { return sv_tester_present(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::ReadDataByIdentifier),
        [this](Request r, Context c) { return sv_read_did(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::WriteDataByIdentifier),
        [this](Request r, Context c) { return sv_write_did(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::RoutineControl),
        [this](Request r, Context c) { return sv_routine_control(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::SecurityAccess),
        [this](Request r, Context c) { return sv_security_access(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::ClearDiagnosticInformation),
        [this](Request r, Context c) { return sv_clear_dtc(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::ReadDtcInformation),
        [this](Request r, Context c) { return sv_read_dtc(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::CommunicationControl),
        [this](Request r, Context c) { return sv_comm_control(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::ControlDtcSetting),
        [this](Request r, Context c) { return sv_ctrl_dtc_setting(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::RequestDownload),
        [this](Request r, Context c) { return sv_request_download(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::TransferData),
        [this](Request r, Context c) { return sv_transfer_data(std::move(r), c); });
    register_sid(static_cast<uint8_t>(Sid::RequestTransferExit),
        [this](Request r, Context c) { return sv_request_transfer_exit(std::move(r), c); });
}

void UdsServer::register_sid(uint8_t s, Handler h) { sid_[s] = std::move(h); }
void UdsServer::register_did(uint16_t d, DidReader r, DidWriter w) {
    did_read_[d] = std::move(r);
    if (w.write) did_write_[d] = std::move(w);
}
void UdsServer::register_routine(uint16_t rid, RoutineImpl i) { routines_[rid] = std::move(i); }
void UdsServer::set_security_backend(SecurityBackend b) { sec_backend_ = std::move(b); }
void UdsServer::set_flash_backend(FlashBackend b)        { flash_ = std::move(b); }

Task<std::vector<std::byte>>
UdsServer::handle(uint16_t source, uint16_t target,
                  std::span<const std::byte> payload) {
    session_.touch();
    if (payload.empty()) co_return build_negative(0, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t sid = static_cast<uint8_t>(payload[0]);
    Request r; r.sid = sid;
    r.data.assign(payload.begin() + 1, payload.end());

    auto it = sid_.find(sid);
    if (it == sid_.end()) co_return build_negative(sid, Nrc::ServiceNotSupported);

    Context c{source, target, &session_};
    co_return co_await it->second(std::move(r), c);
}

Task<RawResponse> UdsServer::sv_session_control(Request r, Context) {
    if (r.data.size() < 1)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    auto sub = static_cast<uint8_t>(r.data[0]) & 0x7F;
    session_.set(static_cast<SessionType>(sub));
    // P2/P2* server defaults = 50ms / 5000ms
    std::byte body[5] = {
        std::byte{static_cast<uint8_t>(sub)},
        std::byte{0x00}, std::byte{0x32}, std::byte{0x01}, std::byte{0xF4}
    };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_ecu_reset(Request r, Context) {
    if (r.data.size() < 1)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    std::byte body[1] = { r.data[0] };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_tester_present(Request r, Context) {
    if (r.data.size() < 1)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t sub = static_cast<uint8_t>(r.data[0]);
    if (sub & 0x80) co_return RawResponse{}; // suppress positive response
    std::byte b[1] = { std::byte{static_cast<uint8_t>(sub & 0x7F)} };
    co_return pos(r.sid, b);
}

Task<RawResponse> UdsServer::sv_read_did(Request r, Context) {
    if (r.data.size() < 2 || (r.data.size() % 2) != 0)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    std::vector<std::byte> body;
    for (std::size_t i = 0; i + 1 < r.data.size(); i += 2) {
        uint16_t did = core::load_be16(&r.data[i]);
        auto it = did_read_.find(did);
        if (it == did_read_.end())
            co_return neg(r.sid, Nrc::RequestOutOfRange);
        auto v = it->second.read();
        std::byte h[2]; core::store_be16(h, did);
        body.push_back(h[0]); body.push_back(h[1]);
        body.insert(body.end(), v.begin(), v.end());
    }
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_write_did(Request r, Context) {
    if (r.data.size() < 3)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint16_t did = core::load_be16(r.data.data());
    auto it = did_write_.find(did);
    if (it == did_write_.end()) co_return neg(r.sid, Nrc::RequestOutOfRange);
    bool ok = it->second.write(std::span<const std::byte>(r.data).subspan(2));
    if (!ok) co_return neg(r.sid, Nrc::ConditionsNotCorrect);
    std::byte echo[2]; core::store_be16(echo, did);
    co_return pos(r.sid, echo);
}

Task<RawResponse> UdsServer::sv_routine_control(Request r, Context) {
    if (r.data.size() < 3)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    auto op = static_cast<RoutineControlType>(static_cast<uint8_t>(r.data[0]));
    uint16_t rid = core::load_be16(&r.data[1]);
    auto it = routines_.find(rid);
    if (it == routines_.end()) co_return neg(r.sid, Nrc::RequestOutOfRange);
    auto arg = std::span<const std::byte>(r.data).subspan(3);
    auto res = it->second.run(op, arg);
    std::vector<std::byte> body;
    body.push_back(std::byte{static_cast<uint8_t>(op)});
    std::byte h[2]; core::store_be16(h, rid);
    body.push_back(h[0]); body.push_back(h[1]);
    body.insert(body.end(), res.begin(), res.end());
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_security_access(Request r, Context) {
    if (r.data.size() < 1)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t sub = static_cast<uint8_t>(r.data[0]);
    bool is_seed_req = (sub % 2) == 1;
    if (is_seed_req) {
        if (!sec_backend_.seed) co_return neg(r.sid, Nrc::SubFunctionNotSupported);
        auto seed = sec_backend_.seed(sub);
        if (seed.empty()) co_return neg(r.sid, Nrc::ConditionsNotCorrect);
        std::vector<std::byte> body;
        body.push_back(std::byte{sub});
        body.insert(body.end(), seed.begin(), seed.end());
        co_return pos(r.sid, body);
    }
    if (!sec_backend_.verify) co_return neg(r.sid, Nrc::SubFunctionNotSupported);
    auto key = std::span<const std::byte>(r.data).subspan(1);
    if (sec_backend_.verify(sub, key)) {
        failed_sec_attempts_ = 0;
        session_.set_security_level(sub - 1);
        std::byte body[1] = { std::byte{sub} };
        co_return pos(r.sid, body);
    }
    ++failed_sec_attempts_;
    if (failed_sec_attempts_ >= sec_backend_.max_failed)
        co_return neg(r.sid, Nrc::ExceedNumberOfAttempts);
    co_return neg(r.sid, Nrc::InvalidKey);
}

Task<RawResponse> UdsServer::sv_clear_dtc(Request r, Context) {
    if (r.data.size() != 3) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    co_return pos(r.sid, {});
}

Task<RawResponse> UdsServer::sv_read_dtc(Request r, Context) {
    if (r.data.empty()) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t sub = static_cast<uint8_t>(r.data[0]);
    // Minimal: support 0x01 (count) and 0x02 (by mask) returning empty list.
    if (sub == static_cast<uint8_t>(DtcSubFn::ReportNumberOfDtcByStatusMask)) {
        std::byte body[4] = { r.data[0], r.data.size() >= 2 ? r.data[1] : std::byte{0},
                              std::byte{0x01}, std::byte{0x00} };
        co_return pos(r.sid, body);
    }
    if (sub == static_cast<uint8_t>(DtcSubFn::ReportDtcByStatusMask)) {
        std::byte body[2] = { r.data[0], r.data.size() >= 2 ? r.data[1] : std::byte{0} };
        co_return pos(r.sid, body);
    }
    co_return neg(r.sid, Nrc::SubFunctionNotSupported);
}

Task<RawResponse> UdsServer::sv_comm_control(Request r, Context) {
    if (r.data.size() < 2) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    std::byte body[1] = { r.data[0] };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_ctrl_dtc_setting(Request r, Context) {
    if (r.data.empty()) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    std::byte body[1] = { r.data[0] };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_request_download(Request r, Context) {
    if (r.data.size() < 4) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t fmt  = static_cast<uint8_t>(r.data[1]);
    uint8_t na   = fmt & 0x0F;
    uint8_t ns   = (fmt >> 4) & 0x0F;
    if (r.data.size() < 2u + na + ns)
        co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint32_t addr = 0;
    for (uint8_t i = 0; i < na && i < 4; ++i)
        addr = (addr << 8) | static_cast<uint8_t>(r.data[2 + i]);
    uint32_t size = 0;
    for (uint8_t i = 0; i < ns && i < 4; ++i)
        size = (size << 8) | static_cast<uint8_t>(r.data[2 + na + i]);
    if (flash_.begin && !flash_.begin(addr, size))
        co_return neg(r.sid, Nrc::ConditionsNotCorrect);
    transfer_active_ = true;
    expected_seq_ = 1;
    uint32_t block = flash_.max_block ? flash_.max_block : 0x0FF0u;
    std::byte body[3] = { std::byte{0x20},
                          std::byte{static_cast<uint8_t>((block + 2) >> 8)},
                          std::byte{static_cast<uint8_t>((block + 2) & 0xFF)} };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_transfer_data(Request r, Context) {
    if (!transfer_active_) co_return neg(r.sid, Nrc::RequestSequenceError);
    if (r.data.empty()) co_return neg(r.sid, Nrc::IncorrectMessageLengthOrInvalidFormat);
    uint8_t seq = static_cast<uint8_t>(r.data[0]);
    if (seq != expected_seq_) co_return neg(r.sid, Nrc::WrongBlockSequenceCounter);
    if (flash_.write && !flash_.write(seq, std::span<const std::byte>(r.data).subspan(1)))
        co_return neg(r.sid, Nrc::GeneralProgrammingFailure);
    expected_seq_ = static_cast<uint8_t>(expected_seq_ + 1);
    std::byte body[1] = { std::byte{seq} };
    co_return pos(r.sid, body);
}

Task<RawResponse> UdsServer::sv_request_transfer_exit(Request r, Context) {
    if (!transfer_active_) co_return neg(r.sid, Nrc::RequestSequenceError);
    bool ok = flash_.finish ? flash_.finish() : true;
    transfer_active_ = false;
    if (!ok) co_return neg(r.sid, Nrc::GeneralProgrammingFailure);
    co_return pos(r.sid, {});
}

} // namespace diag::uds
