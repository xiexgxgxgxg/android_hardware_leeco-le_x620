/*
 * Bridge between LineageOS 18.1 HIDL rild (libril.so) and the stock MT6797
 * multi-socket RIL blob (/system/lib64/mtk-ril.so).
 */

#define LOG_TAG "RIL_X620_SHIM"
#ifndef RIL_SHLIB
#define RIL_SHLIB
#endif
#ifndef ANDROID_MULTI_SIM
#define ANDROID_MULTI_SIM
#endif
#ifndef ANDROID_SIM_COUNT_2
#define ANDROID_SIM_COUNT_2
#endif

#include <arpa/inet.h>
#include <dlfcn.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <cutils/properties.h>
#include <log/log.h>
#include <telephony/ril.h>

#include "ims_voice.h"
#include "ims_sms.h"
#include "sim_selection.h"
#include <android/api-level.h>

using AospRilEnv = struct RIL_Env;

extern "C" {
void RIL_onRequestComplete(RIL_Token t, RIL_Errno e, void* response, size_t responselen);
void RIL_onUnsolicitedResponseSocket(int unsolResponse, const void* data,
                                     size_t datalen, RIL_SOCKET_ID socket_id);
void RIL_requestProxyTimedCallback(RIL_TimedCallback callback, void* param,
                                   const struct timeval* relativeTime, int proxyId);
int RIL_queryMyProxyIdByThread();
}

namespace {

constexpr const char* kVendorRilPath = "/system/lib64/mtk-ril.so";
constexpr int kMtkChannelsPerSlot = 6;
constexpr int kBootupRetryMax = 40;
constexpr long kBootupRetryUs = 250000;
constexpr size_t kMtkDataCallStride = 4176;
constexpr int kMtkSetCallIndication = 2086;
constexpr int kMtkIncomingCall = 3042;
constexpr int kMtkImsCallInfo = 3049;
constexpr int kMtkImsRegistrationInfo = 3033;
constexpr int kMtkImsVoiceOverLte = 1;
constexpr int kMtkImsDialSource = 1;
constexpr int kMtkImsDialPending = 5;

struct MtkRilEnv {
    void (*OnRequestComplete)(RIL_Token t, RIL_Errno e, void* response, size_t responselen);
    void (*OnUnsolicitedResponse)(int unsolResponse, const void* data, size_t datalen,
                                  RIL_SOCKET_ID socket_id);
    void (*RequestTimedCallback)(RIL_TimedCallback callback, void* param,
                                 const struct timeval* relativeTime);
    void (*RequestProxyTimedCallback)(RIL_TimedCallback callback, void* param,
                                      const struct timeval* relativeTime, int proxyId);
    int (*QueryMyChannelId)(RIL_Token t);
    int (*QueryMyProxyIdByThread)(void);
};

struct PendingTokenInfo {
    int request;
    RIL_SOCKET_ID socket_id;
    int retries;
};

struct MtkInitialAttachApn {
    const char* apn;
    const char* protocol;
    int auth_type;
    const char* username;
    const char* password;
    const char* operator_numeric;
    int can_handle_ims;
};

struct MtkDataCallToken {
    const int* command;
    RIL_Token request_token;
};

struct MtkPdnConfiguration {
    int bearer_qos[6];
    int emergency;
    int pcscf_discovery;
    int ims_signaling;
    int handover;
};

static_assert(offsetof(MtkInitialAttachApn, operator_numeric) == 40);
static_assert(offsetof(MtkInitialAttachApn, can_handle_ims) == 48);

struct BasebandRetryState {
    RIL_Token token;
    RIL_SOCKET_ID socket_id;
    int retries;
};

struct DeviceIdentityJob {
    RIL_Token orig_token;
    RIL_SOCKET_ID socket_id;
    int retries;
    int imei_tag;
    int imeisv_tag;
    int completed;
    bool has_error;
    std::string imei;
    std::string imeisv;
};

struct InternalTokenInfo {
    DeviceIdentityJob* job;
    bool is_imeisv;
};

using MtkRilInitSocketFn = const RIL_RadioFunctions* (*)(const MtkRilEnv*, int, char**);
using MtkRilSapInitFn = const RIL_RadioFunctions* (*)(const MtkRilEnv*, int, char**);
using RilCompleteFn = void (*)(RIL_Token, RIL_Errno, void*, size_t);
using RilUnsolFn = void (*)(int, const void*, size_t, RIL_SOCKET_ID);
using RilTimedCbFn = void (*)(RIL_TimedCallback, void*, const struct timeval*);
using RilProxyTimedCbFn = void (*)(RIL_TimedCallback, void*, const struct timeval*, int);

void* g_legacy_socket_ril = nullptr;
RilCompleteFn g_legacy_complete = nullptr;
RilCompleteFn g_legacy_ims_complete = nullptr;
RilUnsolFn g_legacy_unsol = nullptr;
RilUnsolFn g_legacy_ims_unsol = nullptr;
int (*g_legacy_channel)(RIL_Token) = nullptr;
RilProxyTimedCbFn g_legacy_proxy_callback = nullptr;
int (*g_legacy_proxy_for_thread)() = nullptr;

void* g_vendor_handle = nullptr;
const AospRilEnv* g_aosp_env = nullptr;
const RIL_RadioFunctions* g_vendor_funcs = nullptr;
RIL_RadioFunctions g_shim_funcs = {};
MtkRilEnv g_mtk_env = {};
MtkRilEnv g_mtk_sap_env = {};

std::array<std::atomic<bool>, SIM_COUNT> g_ims_voice_registered{};
std::array<std::atomic<int>, SIM_COUNT> g_lte_registration{};
std::mutex g_token_mutex;
std::unordered_map<RIL_Token, PendingTokenInfo> g_token_info;
std::unordered_map<RIL_Token, InternalTokenInfo> g_internal_tokens;
std::unordered_map<RIL_Token, std::unique_ptr<MtkDataCallToken>> g_data_call_tokens;

RilCompleteFn resolve_aosp_complete() {
    static RilCompleteFn next_fn = nullptr;
    if (next_fn == nullptr) {
        next_fn = reinterpret_cast<RilCompleteFn>(dlsym(RTLD_NEXT, "RIL_onRequestComplete"));
        if (next_fn == nullptr && g_aosp_env != nullptr) {
            next_fn = g_aosp_env->OnRequestComplete;
        }
        if (next_fn == nullptr) {
            RLOGE("Failed to resolve libril RIL_onRequestComplete: %s", dlerror());
        }
    }
    return next_fn;
}

void schedule_timed_callback(RIL_TimedCallback callback, void* param, long delay_us) {
    struct timeval tv = {
            .tv_sec = delay_us / 1000000,
            .tv_usec = delay_us % 1000000,
    };
    g_aosp_env->RequestTimedCallback(callback, param, &tv);
}

void dispatch_device_identity_job(DeviceIdentityJob* job) {
    RIL_Token imei_tok = reinterpret_cast<RIL_Token>(&job->imei_tag);
    RIL_Token imeisv_tok = reinterpret_cast<RIL_Token>(&job->imeisv_tag);
    {
        std::lock_guard<std::mutex> lock(g_token_mutex);
        job->completed = 0;
        job->has_error = false;
        job->imei.clear();
        job->imeisv.clear();
        g_internal_tokens[imei_tok] = {job, false};
        g_internal_tokens[imeisv_tok] = {job, true};
    }
    g_vendor_funcs->onRequest(RIL_REQUEST_GET_IMEI, nullptr, 0, imei_tok, job->socket_id);
    g_vendor_funcs->onRequest(RIL_REQUEST_GET_IMEISV, nullptr, 0, imeisv_tok, job->socket_id);
}

void retry_device_identity_cb(void* param) {
    auto* job = reinterpret_cast<DeviceIdentityJob*>(param);
    dispatch_device_identity_job(job);
}

void retry_baseband_cb(void* param) {
    auto* state = reinterpret_cast<BasebandRetryState*>(param);
    RIL_Token tok = state->token;
    RIL_SOCKET_ID socket_id = state->socket_id;
    int retries = state->retries;
    delete state;
    {
        std::lock_guard<std::mutex> lock(g_token_mutex);
        g_token_info[tok] = {RIL_REQUEST_BASEBAND_VERSION, socket_id, retries};
    }
    g_vendor_funcs->onRequest(RIL_REQUEST_BASEBAND_VERSION, nullptr, 0, tok, socket_id);
}

int shim_query_my_channel_id(RIL_Token t) {
    std::lock_guard<std::mutex> lock(g_token_mutex);
    auto it = g_token_info.find(t);
    if (it != g_token_info.end()) {
        int slot = static_cast<int>(it->second.socket_id);
        return (slot >= 0 && slot < SIM_COUNT) ? (slot * kMtkChannelsPerSlot) : 0;
    }
    auto iit = g_internal_tokens.find(t);
    if (iit != g_internal_tokens.end()) {
        int slot = static_cast<int>(iit->second.job->socket_id);
        return (slot >= 0 && slot < SIM_COUNT) ? (slot * kMtkChannelsPerSlot) : 0;
    }
    auto data_call = g_data_call_tokens.find(t);
    if (data_call != g_data_call_tokens.end()) {
        auto pending = g_token_info.find(data_call->second->request_token);
        if (pending != g_token_info.end()) {
            return static_cast<int>(pending->second.socket_id) * kMtkChannelsPerSlot;
        }
    }
    if (g_legacy_channel != nullptr && t != nullptr) {
        return g_legacy_channel(t);
    }
    return 0;
}

struct MtkAtLine {
    MtkAtLine* next;
    char* line;
};

struct MtkAtResponse {
    int success;
    char* final_response;
    MtkAtLine* intermediates;
};

thread_local int g_poll_slot = -1;

bool ims_voice_enabled(int slot) {
    char state[PROPERTY_VALUE_MAX] = {};
    property_get("gsm.sim.state", state, "");
    const int owner = property_get_int32("persist.radio.simswitch", 1);
    return slot >= 0 && slot < SIM_COUNT && slot == x620::primary_slot(state, owner) &&
           !property_get_bool("ril.mal.flag", false) &&
           property_get_bool("ril.x620.ims_voice", false) &&
           (!property_get_bool("ro.debuggable", false) ||
            property_get_bool("debug.x620.ims_voice", true));
}

// Vendor request 2086 permits ringing. Only the Android dialer issues ANSWER.
// Keep the MTK request origin field (offset 36) zero for this local request.
struct RingPermission {
    const int* command = &kMtkSetCallIndication;
    int reserved[8] = {};
    int args[3] = {};
    RIL_SOCKET_ID socket;
};

void permit_ringing(void* param) {
    auto* job = static_cast<RingPermission*>(param);
    if (!ims_voice_enabled(job->socket) || !g_ims_voice_registered[job->socket].load()) {
        delete job;
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_token_mutex);
        g_token_info[job] = {kMtkSetCallIndication, job->socket, 0};
    }
    g_vendor_funcs->onRequest(kMtkSetCallIndication, job->args, sizeof(job->args), job, job->socket);
}

void on_incoming_voice(const void* data, size_t size, RIL_SOCKET_ID socket_id) {
    if (!ims_voice_enabled(socket_id) || !g_ims_voice_registered[socket_id].load() ||
        !g_vendor_funcs || !g_aosp_env) return;
    auto job = std::make_unique<RingPermission>();
    if (!x620::incoming_voice(static_cast<const char* const*>(data), size,
                              job->args[1], job->args[2])) return;
    job->socket = socket_id;
    // Never wait for an AT response on the unsolicited reader thread.
    schedule_timed_callback(permit_ringing, job.release(), 0);
}

void prepare_ims_voice_dial(const RIL_Dial& dial, RIL_SOCKET_ID socket_id) {
    const int slot = socket_id;
    if (slot < 0 || slot >= SIM_COUNT || !g_ims_voice_registered[slot].load() ||
        dial.address == nullptr) {
        return;
    }

    if (ims_voice_enabled(slot)) {
        if (!x620::ordinary_number(dial.address)) return;
    } else {
        char number[PROPERTY_VALUE_MAX] = {};
        if (!property_get_bool("ro.debuggable", false) ||
            !property_get("debug.x620.ims_test_number", number, "") ||
            strcmp(dial.address, number) != 0) return;
    }

    auto* dial_source = static_cast<int*>(dlsym(g_vendor_handle, "dial_source"));
    auto* dispatch = static_cast<int*>(dlsym(g_vendor_handle, "dispatch_flag"));
    auto* state = static_cast<int*>(dlsym(g_vendor_handle, "call_state"));
    auto* active_slot = static_cast<int*>(dlsym(g_vendor_handle, "activeRilSktID"));
    if (dial_source == nullptr || dispatch == nullptr || state == nullptr || active_slot == nullptr) {
        return;
    }

    // Match EUI's DIALSOURCE_IMS selection while keeping the Android request
    // token and completion path.
    *dial_source = kMtkImsDialSource;
    *dispatch = 1;
    *active_slot = socket_id;
    *state = kMtkImsDialPending;
    RLOGI("Routing the registered IMS voice call on socket %d", slot);
}

void shim_on_request(int request, void* data, size_t datalen, RIL_Token t,
                     RIL_SOCKET_ID socket_id) {
    if (request == RIL_REQUEST_DEVICE_IDENTITY) {
        auto* job = new DeviceIdentityJob{};
        job->orig_token = t;
        job->socket_id = socket_id;
        job->retries = 0;
        dispatch_device_identity_job(job);
        return;
    }
    MtkInitialAttachApn mtk_apn = {};
    std::string operator_numeric;
    if (request == RIL_REQUEST_SET_INITIAL_ATTACH_APN) {
        if (data == nullptr || datalen != sizeof(RIL_InitialAttachApn)) {
            RIL_onRequestComplete(t, RIL_E_INVALID_ARGUMENTS, nullptr, 0);
            return;
        }
        const auto& apn = *static_cast<const RIL_InitialAttachApn*>(data);
        char operators[PROPERTY_VALUE_MAX] = {};
        property_get("gsm.sim.operator.numeric", operators, "");
        const std::string_view values(operators);
        const auto separator = values.find(',');
        if (socket_id == RIL_SOCKET_1) {
            operator_numeric = values.substr(0, separator);
        } else if (separator != std::string_view::npos) {
            operator_numeric = values.substr(separator + 1);
        }
        // The stock RIL expects two extra fields and compares the PLMN with strcmp.
        // IMS setup remains delegated to a separate service.
        mtk_apn = {apn.apn ? apn.apn : "", apn.protocol ? apn.protocol : "",
                   apn.authtype, apn.username ? apn.username : "",
                   apn.password ? apn.password : "", operator_numeric.c_str(), 0};
        data = &mtk_apn;
        datalen = sizeof(mtk_apn);
    }
    constexpr size_t kAospDataCallArgCount = 7;
    std::array<const char*, 17> data_call_args;
    if (request == RIL_REQUEST_SETUP_DATA_CALL) {
        if (data == nullptr || datalen != kAospDataCallArgCount * sizeof(const char*)) {
            RIL_onRequestComplete(t, RIL_E_INVALID_ARGUMENTS, nullptr, 0);
            return;
        }
        const auto* args = static_cast<const char* const*>(data);
        std::copy_n(args, kAospDataCallArgCount, data_call_args.begin());
        // MediaTek uses zero in the eighth field to allocate a modem interface.
        data_call_args[7] = "0";
        size_t vendor_args = kAospDataCallArgCount + 1;
        if (g_legacy_socket_ril != nullptr && args[2] != nullptr && strcasecmp(args[2], "ims") == 0) {
            // Reserve ccmni4 for the IMS APN and request P-CSCF addresses through PCO.
            data_call_args[7] = "5";
            std::fill(data_call_args.begin() + 8, data_call_args.end(), "0");
            data_call_args[8] = "1";
            data_call_args[9] = "5";
            data_call_args[15] = "1";
            data_call_args[16] = "1";
            vendor_args = data_call_args.size();
        }
        data = data_call_args.data();
        datalen = vendor_args * sizeof(const char*);
    }
    RIL_Token vendor_token = t;
    {
        std::lock_guard<std::mutex> lock(g_token_mutex);
        g_token_info[t] = {request, socket_id, 0};
        if (request == RIL_REQUEST_SETUP_DATA_CALL) {
            // The MediaTek MAL check reads a command pointer from the first
            // word. The AOSP request starts with the framework serial number.
            static constexpr int kSetupDataCallCommand = RIL_REQUEST_SETUP_DATA_CALL;
            auto token = std::make_unique<MtkDataCallToken>();
            token->command = &kSetupDataCallCommand;
            token->request_token = t;
            vendor_token = token.get();
            g_data_call_tokens.emplace(vendor_token, std::move(token));
        }
    }
    if (request == RIL_REQUEST_ALLOW_DATA && data && datalen == sizeof(int) &&
        *static_cast<const int*>(data) == 0) {
        // After ESIMMAP the secondary protocol is GSM only. EUI implements
        // detach with a modem-wide CGATT=0 loop, tearing down the new primary.
        // Android may still send this stale detach while the SIMs reload.
        const int owner = property_get_int32("persist.radio.simswitch", 0);
        if ((owner == 1 || owner == 2) && socket_id != owner - 1) {
            RLOGI("Secondary slot %d has no data capability to detach", socket_id);
            RIL_onRequestComplete(t, RIL_E_SUCCESS, nullptr, 0);
            return;
        }
    }
    if (request == RIL_REQUEST_DIAL && data != nullptr && datalen == sizeof(RIL_Dial)) {
        prepare_ims_voice_dial(*static_cast<const RIL_Dial*>(data), socket_id);
    }
    // EUI selects the bearer in the modem (EIMSSMS). Unwrap Android's
    // 3GPP envelope but keep the original token and send result for libril.
    if (request == RIL_REQUEST_IMS_SEND_SMS && ims_voice_enabled(socket_id) &&
        g_ims_voice_registered[socket_id].load()) {
        auto* sms = static_cast<RIL_IMS_SMS_Message*>(data);
        if (!x620::unwrap_sms(sms, datalen, RADIO_TECH_3GPP)) {
            RIL_onRequestComplete(t, RIL_E_INVALID_ARGUMENTS, nullptr, 0);
            return;
        }
        request = RIL_REQUEST_SEND_SMS;
        data = sms->message.gsmMessage;
        datalen = 2 * sizeof(char*);
        RLOGI("Submitting 3GPP SMS through EUI on socket %d", socket_id);
    }
    RIL_RadioCapability capability = {};
    using SetSdk = void (*)(int);
    static const auto set_sdk = []() -> SetSdk {
        void* lib = dlopen("libdl_android.so", RTLD_NOW);
        return lib ? reinterpret_cast<SetSdk>(dlsym(lib, "android_set_application_target_sdk_version"))
                   : nullptr;
    }();
    int previous_sdk = -1;
    if (request == RIL_REQUEST_SET_RADIO_CAPABILITY && data && datalen == sizeof(capability)) {
        capability = *static_cast<const RIL_RadioCapability*>(data);
        capability.rat = x620::vendor_family(capability.rat);
        data = &capability;
        RLOGI("Radio capability on slot %d phase %d RAF %d", socket_id, capability.phase,
              capability.rat);
        // EUI probes exited AT readers with pthread_kill(thread, 0) in
        // doSimSwitchWithoutMdReset. Bionic must return ESRCH during APPLY.
        if (capability.phase == RC_PHASE_APPLY && set_sdk) {
            previous_sdk = android_get_application_target_sdk_version();
            set_sdk(25);
        }
    }
    const int previous_poll = g_poll_slot;
    g_poll_slot = request == RIL_REQUEST_GET_CURRENT_CALLS ? static_cast<int>(socket_id) : -1;
    g_vendor_funcs->onRequest(request, data, datalen, vendor_token, socket_id);
    g_poll_slot = previous_poll;
    if (previous_sdk >= 0) set_sdk(previous_sdk);
}

bool repack_signal_strength(const void* data, size_t datalen, RIL_SignalStrength_v10* out) {
    if (data == nullptr || datalen < sizeof(RIL_SignalStrength_v10)) {
        return false;
    }
    memcpy(out, data, sizeof(RIL_SignalStrength_v10));
    if (out->CDMA_SignalStrength.dbm == 0 && out->CDMA_SignalStrength.ecio == 0) {
        out->CDMA_SignalStrength.dbm = -1;
        out->CDMA_SignalStrength.ecio = -1;
        out->EVDO_SignalStrength.dbm = -1;
        out->EVDO_SignalStrength.ecio = -1;
        out->EVDO_SignalStrength.signalNoiseRatio = -1;
    }
    if (out->LTE_SignalStrength.timingAdvance < 0 ||
        out->LTE_SignalStrength.timingAdvance > 1282) {
        out->LTE_SignalStrength.timingAdvance = INT_MAX;
    }
    if (out->TD_SCDMA_SignalStrength.rscp <= 0) {
        out->TD_SCDMA_SignalStrength.rscp = INT_MAX;
    }
    return true;
}

struct DataCallResponses {
    std::vector<RIL_Data_Call_Response_v11> calls;
    std::vector<std::string> pcscf_addresses;
};

std::string normalize_pcscf_addresses(const char* raw) {
    std::string result;
    std::string_view remaining(raw);
    while (!remaining.empty()) {
        const size_t space = remaining.find(' ');
        const auto address = remaining.substr(0, space);
        remaining.remove_prefix(space == remaining.npos ? remaining.size() : space + 1);
        if (address.empty()) {
            continue;
        }
        if (!result.empty()) {
            result += ' ';
        }
        // TS 27.007 renders IPv6 as sixteen decimal octets in CGCONTRDP.
        // Android's radio interface expects the usual colon-separated form.
        if (std::count(address.begin(), address.end(), '.') == 15) {
            std::array<uint8_t, 16> bytes;
            const char* part = address.data();
            const char* end = part + address.size();
            size_t length = 0;
            for (auto& byte : bytes) {
                unsigned int value = 0;
                const auto parsed = std::from_chars(part, end, value);
                if (parsed.ec != std::errc{} || value > UINT8_MAX ||
                    (parsed.ptr != end && *parsed.ptr != '.')) {
                    break;
                }
                byte = static_cast<uint8_t>(value);
                ++length;
                part = parsed.ptr == end ? end : parsed.ptr + 1;
            }
            char address_text[INET6_ADDRSTRLEN];
            if (length == bytes.size() && part == end &&
                inet_ntop(AF_INET6, bytes.data(), address_text, sizeof(address_text)) != nullptr) {
                result += address_text;
                continue;
            }
        }
        result += address;
    }
    return result;
}

bool repack_data_calls(const void* data, size_t datalen, DataCallResponses* out) {
    if (data == nullptr || datalen == 0 || datalen % kMtkDataCallStride != 0) {
        return false;
    }
    const size_t count = datalen / kMtkDataCallStride;
    out->calls.resize(count);
    out->pcscf_addresses.resize(count);
    const auto* bytes = static_cast<const char*>(data);
    // The MTK records have the same fields through pcscf, followed by
    // MediaTek bearer data in place of the AOSP MTU field.
    constexpr size_t kCommonFields = offsetof(RIL_Data_Call_Response_v11, mtu);
    static_assert(kCommonFields == 64);
    for (size_t i = 0; i < count; ++i) {
        auto& call = out->calls[i];
        memcpy(&call, bytes + i * kMtkDataCallStride, kCommonFields);
        if (call.pcscf != nullptr && *call.pcscf != '\0') {
            auto& pcscf = out->pcscf_addresses[i];
            pcscf = normalize_pcscf_addresses(call.pcscf);
            call.pcscf = pcscf.data();
        }
    }
    return true;
}

void init_mtk_env(MtkRilEnv* out, const AospRilEnv* env, bool use_shim_complete) {
    out->OnRequestComplete = use_shim_complete ? RIL_onRequestComplete : env->OnRequestComplete;
    out->OnUnsolicitedResponse = RIL_onUnsolicitedResponseSocket;
    out->RequestTimedCallback = env->RequestTimedCallback;
    out->RequestProxyTimedCallback = RIL_requestProxyTimedCallback;
    out->QueryMyChannelId = shim_query_my_channel_id;
    out->QueryMyProxyIdByThread = RIL_queryMyProxyIdByThread;
}

// mtk-ril.so's RIL_InitSocket getopt() rejects rild's appended "-c <id>".
void build_filtered_args(int argc, char** argv, std::vector<char*>* out) {
    out->clear();
    for (int i = 0; i < argc; ++i) {
        if (strcmp(argv[i], "-c") == 0) {
            if (i + 1 < argc) {
                ++i;
            }
            continue;
        }
        out->push_back(argv[i]);
    }
    out->push_back(nullptr);
}

static_assert(sizeof(RIL_CellInfo) == 72, "Expected 72-byte RIL_CellInfo v11 struct");

void repack_cell_info_list(const void* data, size_t datalen,
                           std::vector<RIL_CellInfo_v12>* out) {
    out->clear();
    if (data == nullptr || datalen < sizeof(RIL_CellInfo)) {
        return;
    }
    const size_t count = datalen / sizeof(RIL_CellInfo);
    const auto* src_list = reinterpret_cast<const RIL_CellInfo*>(data);
    out->reserve(count);

    for (size_t i = 0; i < count; ++i) {
        const RIL_CellInfo& src = src_list[i];
        if (src.cellInfoType < RIL_CELL_INFO_TYPE_GSM ||
            src.cellInfoType > RIL_CELL_INFO_TYPE_TD_SCDMA) {
            continue;
        }
        RIL_CellInfo_v12 dst = {};
        dst.cellInfoType = src.cellInfoType;
        dst.registered = src.registered;
        dst.timeStampType = src.timeStampType;
        dst.timeStamp = src.timeStamp;
        switch (src.cellInfoType) {
            case RIL_CELL_INFO_TYPE_GSM:
                dst.CellInfo.gsm.cellIdentityGsm.mcc = src.CellInfo.gsm.cellIdentityGsm.mcc;
                dst.CellInfo.gsm.cellIdentityGsm.mnc = src.CellInfo.gsm.cellIdentityGsm.mnc;
                dst.CellInfo.gsm.cellIdentityGsm.lac = src.CellInfo.gsm.cellIdentityGsm.lac;
                dst.CellInfo.gsm.cellIdentityGsm.cid = src.CellInfo.gsm.cellIdentityGsm.cid;
                dst.CellInfo.gsm.cellIdentityGsm.arfcn = INT_MAX;
                dst.CellInfo.gsm.cellIdentityGsm.bsic = 0xFF;
                dst.CellInfo.gsm.signalStrengthGsm.signalStrength =
                        src.CellInfo.gsm.signalStrengthGsm.signalStrength;
                dst.CellInfo.gsm.signalStrengthGsm.bitErrorRate =
                        src.CellInfo.gsm.signalStrengthGsm.bitErrorRate;
                dst.CellInfo.gsm.signalStrengthGsm.timingAdvance = INT_MAX;
                break;
            case RIL_CELL_INFO_TYPE_CDMA:
                dst.CellInfo.cdma = src.CellInfo.cdma;
                break;
            case RIL_CELL_INFO_TYPE_LTE:
                dst.CellInfo.lte.cellIdentityLte.mcc = src.CellInfo.lte.cellIdentityLte.mcc;
                dst.CellInfo.lte.cellIdentityLte.mnc = src.CellInfo.lte.cellIdentityLte.mnc;
                dst.CellInfo.lte.cellIdentityLte.ci = src.CellInfo.lte.cellIdentityLte.ci;
                dst.CellInfo.lte.cellIdentityLte.pci = src.CellInfo.lte.cellIdentityLte.pci;
                dst.CellInfo.lte.cellIdentityLte.tac = src.CellInfo.lte.cellIdentityLte.tac;
                dst.CellInfo.lte.cellIdentityLte.earfcn = INT_MAX;
                dst.CellInfo.lte.signalStrengthLte = src.CellInfo.lte.signalStrengthLte;
                break;
            case RIL_CELL_INFO_TYPE_WCDMA:
                dst.CellInfo.wcdma.cellIdentityWcdma.mcc =
                        src.CellInfo.wcdma.cellIdentityWcdma.mcc;
                dst.CellInfo.wcdma.cellIdentityWcdma.mnc =
                        src.CellInfo.wcdma.cellIdentityWcdma.mnc;
                dst.CellInfo.wcdma.cellIdentityWcdma.lac =
                        src.CellInfo.wcdma.cellIdentityWcdma.lac;
                dst.CellInfo.wcdma.cellIdentityWcdma.cid =
                        src.CellInfo.wcdma.cellIdentityWcdma.cid;
                dst.CellInfo.wcdma.cellIdentityWcdma.psc =
                        src.CellInfo.wcdma.cellIdentityWcdma.psc;
                dst.CellInfo.wcdma.cellIdentityWcdma.uarfcn = INT_MAX;
                dst.CellInfo.wcdma.signalStrengthWcdma = src.CellInfo.wcdma.signalStrengthWcdma;
                break;
            case RIL_CELL_INFO_TYPE_TD_SCDMA:
                dst.CellInfo.tdscdma = src.CellInfo.tdscdma;
                break;
            default:
                continue;
        }
        out->push_back(dst);
    }
}

void* load_vendor_ril() {
    if (g_vendor_handle != nullptr) {
        return g_vendor_handle;
    }
    g_vendor_handle = dlopen(kVendorRilPath, RTLD_NOW);
    if (g_vendor_handle == nullptr) {
        RLOGE("dlopen(%s) failed: %s", kVendorRilPath, dlerror());
    }
    return g_vendor_handle;
}

}  // namespace

extern "C" {

int at_send_command(const char* command, MtkAtResponse** response, void* channel) {
    static const auto send = reinterpret_cast<decltype(&at_send_command)>(
            dlsym(g_vendor_handle, "at_send_command"));
    if (!send) return -1;
    int result = send(command, response, channel);
    // EUI force-dispatches radio power on the same channel as SIM reads.
    // It reports success to Android even if the channel rejected EFUN
    // before writing it. Only retry those two pre-write contention errors.
    if ((result == -5 || result == -3) && command && x620::radio_power_command(command)) {
        int retries = 0;
        do {
            usleep(50000);
            result = send(command, response, channel);
            ++retries;
        } while ((result == -5 || result == -3) && retries < 30);
        RLOGI("Radio power channel retries=%d result=%d", retries, result);
    }
    return result;
}

int at_send_command_multiline(const char* command, const char* prefix,
                              MtkAtResponse** response, void* channel) {
    static const auto send = reinterpret_cast<decltype(&at_send_command_multiline)>(
            dlsym(g_vendor_handle, "at_send_command_multiline"));
    if (!send) return -1;
    const int result = send(command, prefix, response, channel);
    if (result == 0 && response && *response && (*response)->success &&
        g_poll_slot >= 0 && g_poll_slot < SIM_COUNT && g_ims_voice_registered[g_poll_slot].load() &&
        command && strcmp(command, "AT+CLCC") == 0) {
        char number[PROPERTY_VALUE_MAX] = {};
        const bool full_voice = ims_voice_enabled(g_poll_slot);
        if (full_voice || (property_get_bool("ro.debuggable", false) &&
                           property_get("debug.x620.ims_test_number", number, "") > 0)) {
            for (auto* node = (*response)->intermediates; node; node = node->next) {
                x620::normalize_ims_voice(node->line, full_voice, number,
                                           node == (*response)->intermediates && !node->next);
            }
        }
    }
    return result;
}

int definePdnCtx(const MtkPdnConfiguration* config, const char* apn, int protocol,
                 int cid, int auth, const char* user, const char* password, void* channel) {
    using DefinePdnFn = decltype(&definePdnCtx);
    static const auto vendor_define = reinterpret_cast<DefinePdnFn>(
            dlsym(g_vendor_handle, "definePdnCtx"));
    MtkPdnConfiguration ims_config{};
    if (g_legacy_socket_ril != nullptr && apn != nullptr && strcasecmp(apn, "ims") == 0) {
        if (config != nullptr) {
            ims_config = *config;
        }
        // The MAL manager replaces the setup request's flags with its cached
        // profile before constructing CGDCONT.
        ims_config.pcscf_discovery = 1;
        ims_config.ims_signaling = 1;
        config = &ims_config;
    }
    return vendor_define(config, apn, protocol, cid, auth, user, password, channel);
}

void RIL_onRequestComplete(RIL_Token t, RIL_Errno e, void* response, size_t responselen) {
    RilCompleteFn next_fn = resolve_aosp_complete();
    if (next_fn == nullptr) {
        return;
    }

    {
        DeviceIdentityJob* finished_job = nullptr;
        bool should_retry = false;
        std::string imei_copy;
        std::string imeisv_copy;
        RIL_Token orig_tok = nullptr;

        {
            std::lock_guard<std::mutex> lock(g_token_mutex);
            auto iit = g_internal_tokens.find(t);
            if (iit != g_internal_tokens.end()) {
                DeviceIdentityJob* job = iit->second.job;
                bool is_imeisv = iit->second.is_imeisv;
                g_internal_tokens.erase(iit);

                if (e == RIL_E_SUCCESS && response != nullptr) {
                    const char* str = reinterpret_cast<const char*>(response);
                    if (is_imeisv) {
                        job->imeisv = str;
                    } else {
                        job->imei = str;
                    }
                } else {
                    job->has_error = true;
                }

                if (++job->completed == 2) {
                    if (!job->has_error && !job->imei.empty()) {
                        finished_job = job;
                        imei_copy = job->imei;
                        imeisv_copy = job->imeisv;
                        orig_tok = job->orig_token;
                    } else if (job->retries < kBootupRetryMax) {
                        ++job->retries;
                        should_retry = true;
                        finished_job = job;
                    } else {
                        finished_job = job;
                        orig_tok = job->orig_token;
                    }
                }
                if (finished_job == nullptr) {
                    return;
                }
            }
        }

        if (finished_job != nullptr) {
            if (should_retry) {
                schedule_timed_callback(retry_device_identity_cb, finished_job, kBootupRetryUs);
                return;
            }
            if (!imei_copy.empty()) {
                const char* identity[4] = {
                        imei_copy.c_str(),
                        imeisv_copy.c_str(),
                        "",
                        "",
                };
                next_fn(orig_tok, RIL_E_SUCCESS, const_cast<char**>(identity), sizeof(identity));
            } else {
                next_fn(orig_tok, RIL_E_GENERIC_FAILURE, nullptr, 0);
            }
            delete finished_job;
            return;
        }
    }

    int request = -1;
    RIL_SOCKET_ID socket_id = RIL_SOCKET_1;
    int retries = 0;
    {
        std::lock_guard<std::mutex> lock(g_token_mutex);
        auto data_call = g_data_call_tokens.find(t);
        if (data_call != g_data_call_tokens.end()) {
            t = data_call->second->request_token;
            g_data_call_tokens.erase(data_call);
        }
        auto it = g_token_info.find(t);
        if (it != g_token_info.end()) {
            request = it->second.request;
            socket_id = it->second.socket_id;
            retries = it->second.retries;
            g_token_info.erase(it);
        }
    }

    if (request == kMtkSetCallIndication) {
        delete static_cast<RingPermission*>(t);
        RLOGI("IMS ringing permission completed on socket %d, result %d", socket_id, e);
        return;
    }

    if (request == -1 && g_legacy_complete != nullptr) {
        g_legacy_complete(t, e, response, responselen);
        return;
    }

    if ((request == RIL_REQUEST_SETUP_DATA_CALL || request == RIL_REQUEST_DATA_CALL_LIST) &&
        e == RIL_E_SUCCESS) {
        DataCallResponses packed;
        if (repack_data_calls(response, responselen, &packed)) {
            next_fn(t, e, packed.calls.data(), packed.calls.size() * sizeof(packed.calls.front()));
            return;
        }
    }

    if (request == RIL_REQUEST_GET_SIM_STATUS && response != nullptr &&
        responselen == sizeof(RIL_CardStatus_v6)) {
        RIL_CardStatus_v6 fixed = *reinterpret_cast<const RIL_CardStatus_v6*>(response);
        if (fixed.gsm_umts_subscription_app_index < 0 ||
            fixed.gsm_umts_subscription_app_index >= fixed.num_applications) {
            fixed.gsm_umts_subscription_app_index = -1;
        }
        if (fixed.cdma_subscription_app_index < 0 ||
            fixed.cdma_subscription_app_index >= fixed.num_applications) {
            fixed.cdma_subscription_app_index = -1;
        }
        if (fixed.ims_subscription_app_index < 0 ||
            fixed.ims_subscription_app_index >= fixed.num_applications) {
            fixed.ims_subscription_app_index = -1;
        }
        next_fn(t, e, &fixed, sizeof(fixed));
        return;
    }

    if (request == RIL_REQUEST_BASEBAND_VERSION) {
        if (e != RIL_E_SUCCESS && retries < kBootupRetryMax) {
            auto* state = new BasebandRetryState{t, socket_id, retries + 1};
            schedule_timed_callback(retry_baseband_cb, state, kBootupRetryUs);
            return;
        }
        if (e == RIL_E_SUCCESS && response != nullptr && responselen > 0) {
            const char* ver = reinterpret_cast<const char*>(response);
            const char* comma = strchr(ver, ',');
            if (comma != nullptr) {
                size_t len = static_cast<size_t>(comma - ver);
                std::vector<char> short_ver(len + 1);
                memcpy(short_ver.data(), ver, len);
                short_ver[len] = '\0';
                next_fn(t, e, short_ver.data(), len + 1);
                return;
            }
        }
    }

    if (request == RIL_REQUEST_OPERATOR && e == RIL_E_SUCCESS && response == nullptr) {
        const char* empty_op[3] = {nullptr, nullptr, nullptr};
        next_fn(t, e, const_cast<char**>(empty_op), sizeof(empty_op));
        return;
    }

    const int slot = socket_id;
    if (request == RIL_REQUEST_DATA_REGISTRATION_STATE && slot >= 0 && slot < SIM_COUNT) {
        int state = 0;
        if (e == RIL_E_SUCCESS && response && responselen >= 4 * sizeof(char*)) {
            const auto* fields = static_cast<const char* const*>(response);
            if (fields[0] && fields[3] && strcmp(fields[3], "14") == 0) {
                if (strcmp(fields[0], "1") == 0) state = 1;
                if (strcmp(fields[0], "5") == 0) state = 5;
            }
        }
        if (g_lte_registration[slot].exchange(state) != state &&
            ims_voice_enabled(slot) && g_ims_voice_registered[slot].load()) {
            RIL_onUnsolicitedResponseSocket(RIL_UNSOL_RESPONSE_VOICE_NETWORK_STATE_CHANGED,
                                             nullptr, 0, socket_id);
        }
    }

    if (request == RIL_REQUEST_VOICE_REGISTRATION_STATE && e == RIL_E_SUCCESS &&
        response != nullptr) {
        const size_t count = responselen / sizeof(char*);
        if (count > 0 && count <= 15) {
            const char* padded[15] = {};
            const auto* src = reinterpret_cast<const char* const*>(response);
            for (size_t i = 0; i < count; ++i) {
                padded[i] = src[i];
            }
            // Android routes these calls through GsmCdmaPhone. Report LTE voice
            // service only while the modem confirms both LTE and IMS voice.
            if (ims_voice_enabled(slot) && g_ims_voice_registered[slot].load()) {
                const int lte = g_lte_registration[slot].load();
                if (lte && (!padded[0] || (strcmp(padded[0], "1") && strcmp(padded[0], "5")))) {
                    padded[0] = lte == 5 ? "5" : "1";
                    padded[3] = "14";
                    padded[13] = "0";
                }
            }
            next_fn(t, e, const_cast<char**>(padded), sizeof(padded));
            return;
        }
    }

    if (request == RIL_REQUEST_DATA_REGISTRATION_STATE && e == RIL_E_SUCCESS &&
        response != nullptr) {
        const size_t count = responselen / sizeof(char*);
        if (count > 0 && count != 6 && count != 11 && count != 13) {
            const char* padded[6] = {};
            const auto* src = reinterpret_cast<const char* const*>(response);
            const size_t n = std::min<size_t>(count, 6);
            for (size_t i = 0; i < n; ++i) {
                padded[i] = src[i];
            }
            if (padded[5] == nullptr) {
                padded[5] = "1";
            }
            next_fn(t, e, const_cast<char**>(padded), sizeof(padded));
            return;
        }
    }

    if (request == RIL_REQUEST_SIGNAL_STRENGTH && e == RIL_E_SUCCESS) {
        RIL_SignalStrength_v10 ss = {};
        if (repack_signal_strength(response, responselen, &ss)) {
            next_fn(t, e, &ss, sizeof(ss));
            return;
        }
    }

    if (request == RIL_REQUEST_GET_CELL_INFO_LIST && e == RIL_E_SUCCESS) {
        std::vector<RIL_CellInfo_v12> repacked;
        repack_cell_info_list(response, responselen, &repacked);
        next_fn(t, e, repacked.empty() ? nullptr : repacked.data(),
                repacked.size() * sizeof(RIL_CellInfo_v12));
        return;
    }

    next_fn(t, e, response, responselen);
}

const RIL_RadioFunctions* RIL_Init(const AospRilEnv* env, int argc, char** argv) {
    void* handle = load_vendor_ril();
    if (handle == nullptr) {
        return nullptr;
    }
    auto init_socket = reinterpret_cast<MtkRilInitSocketFn>(dlsym(handle, "RIL_InitSocket"));
    if (init_socket == nullptr) {
        RLOGE("RIL_InitSocket missing in %s: %s", kVendorRilPath, dlerror());
        return nullptr;
    }
    g_aosp_env = env;
    void (*register_legacy_sockets)(const RIL_RadioFunctions*) = nullptr;
    if (property_get_bool("ro.mtk_ims_support", false) &&
        getenv("ANDROID_SOCKET_rild_ims") != nullptr) {
        g_legacy_socket_ril = dlopen("/system/lib64/librilmtk.so", RTLD_NOW);
        if (g_legacy_socket_ril != nullptr) {
            auto start_legacy_loop = reinterpret_cast<void (*)()>(
                    dlsym(g_legacy_socket_ril, "RIL_startEventLoop"));
            register_legacy_sockets = reinterpret_cast<void (*)(const RIL_RadioFunctions*)>(
                    dlsym(g_legacy_socket_ril, "RIL_registerSocket"));
            g_legacy_complete = reinterpret_cast<RilCompleteFn>(
                    dlsym(g_legacy_socket_ril, "RIL_onRequestComplete"));
            g_legacy_ims_complete = reinterpret_cast<RilCompleteFn>(
                    dlsym(g_legacy_socket_ril, "IMS_RIL_onRequestComplete"));
            g_legacy_unsol = reinterpret_cast<RilUnsolFn>(
                    dlsym(g_legacy_socket_ril, "RIL_onUnsolicitedResponseSocket"));
            g_legacy_ims_unsol = reinterpret_cast<RilUnsolFn>(
                    dlsym(g_legacy_socket_ril, "IMS_RIL_onUnsolicitedResponse"));
            g_legacy_channel = reinterpret_cast<int (*)(RIL_Token)>(
                    dlsym(g_legacy_socket_ril, "RIL_queryMyChannelId"));
            for (const char* socket : {"rild-ims", "rild-mal", "rild-mal-at", "rild-debug",
                                       "rild-oem", "rild-atci", "rild-mbim", "rild-vsim"}) {
                const std::string legacy = "ANDROID_SOCKET_" + std::string(socket);
                std::string modern = legacy;
                std::replace(modern.begin(), modern.end(), '-', '_');
                if (const char* fd = getenv(modern.c_str())) {
                    setenv(legacy.c_str(), fd, 0);
                }
            }
            if (start_legacy_loop != nullptr) {
                start_legacy_loop();
                g_legacy_proxy_callback = reinterpret_cast<RilProxyTimedCbFn>(
                        dlsym(g_legacy_socket_ril, "RIL_requestProxyTimedCallback"));
                g_legacy_proxy_for_thread = reinterpret_cast<int (*)()>(
                        dlsym(g_legacy_socket_ril, "RIL_queryMyProxyIdByThread"));
            }
        }
    }
    init_mtk_env(&g_mtk_env, env, true);
    std::vector<char*> filtered;
    build_filtered_args(argc, argv, &filtered);
    optind = 1;
    RLOGI("Initializing %s via RIL_InitSocket", kVendorRilPath);
    g_vendor_funcs = init_socket(&g_mtk_env, static_cast<int>(filtered.size()) - 1, filtered.data());
    if (g_vendor_funcs == nullptr) {
        return nullptr;
    }
    if (register_legacy_sockets != nullptr) {
        auto* ims_callbacks = static_cast<RIL_RadioFunctions*>(
                dlsym(g_legacy_socket_ril, "_ZN7android21ims_s_callbacksSocketE"));
        if (ims_callbacks != nullptr) {
            *ims_callbacks = *g_vendor_funcs;
        }
        register_legacy_sockets(g_vendor_funcs);
    }
    g_shim_funcs = *g_vendor_funcs;
    g_shim_funcs.onRequest = shim_on_request;
    return &g_shim_funcs;
}

const RIL_RadioFunctions* RIL_SAP_Init(const AospRilEnv* env, int argc, char** argv) {
    void* handle = load_vendor_ril();
    if (handle == nullptr) {
        return nullptr;
    }
    auto sap_init = reinterpret_cast<MtkRilSapInitFn>(dlsym(handle, "RIL_SAP_Init"));
    if (sap_init == nullptr) {
        RLOGW("RIL_SAP_Init missing in %s: %s", kVendorRilPath, dlerror());
        return nullptr;
    }
    init_mtk_env(&g_mtk_sap_env, env, false);
    std::vector<char*> filtered;
    build_filtered_args(argc, argv, &filtered);
    optind = 1;
    return sap_init(&g_mtk_sap_env, static_cast<int>(filtered.size()) - 1, filtered.data());
}

void RIL_onUnsolicitedResponseSocket(int unsolResponse, const void* data,
                                     size_t datalen, RIL_SOCKET_ID socket_id) {
    const int slot = socket_id;
    if ((unsolResponse == RIL_UNSOL_RESPONSE_RADIO_STATE_CHANGED ||
         unsolResponse == RIL_UNSOL_RESPONSE_SIM_STATUS_CHANGED) &&
        slot >= 0 && slot < SIM_COUNT) {
        g_ims_voice_registered[slot].store(false);
        g_lte_registration[slot].store(0);
    }
    if (unsolResponse == kMtkIncomingCall) {
        on_incoming_voice(data, datalen, socket_id);
        return;
    }
    // EUI keeps a separate cached 3G/LTE socket for QCI 1 notifications.
    // Forward its primary-slot update even though Android uses HIDL.
    constexpr int kMtkPrimarySlot = 3075;
    if (unsolResponse == kMtkPrimarySlot && g_legacy_unsol && data && datalen == sizeof(int)) {
        g_legacy_unsol(unsolResponse, data, datalen, socket_id);
        return;
    }
    // Dedicated bearer activation, modification and release belong to MAL.
    if (unsolResponse >= 3034 && unsolResponse <= 3036 && g_legacy_unsol) {
        // Some modem switch paths omit the EUI notification. Synchronize
        // the cache with the confirmed owner before delivering its event.
        static const auto cached_slot = reinterpret_cast<int (*)()>(
                dlsym(g_legacy_socket_ril, "RIL_get3GSimInfo"));
        if (cached_slot && slot == property_get_int32("persist.radio.simswitch", 1) - 1 &&
            cached_slot() != slot) {
            g_legacy_unsol(kMtkPrimarySlot, &slot, sizeof(slot), socket_id);
        }
        RLOGI("Forwarding dedicated bearer event %d (%zu bytes)", unsolResponse, datalen);
        g_legacy_unsol(unsolResponse, data, datalen, socket_id);
        return;
    }
    if (unsolResponse >= 3000) {
        return;
    }
    static RilUnsolFn fn = nullptr;
    if (fn == nullptr) {
        fn = reinterpret_cast<RilUnsolFn>(dlsym(RTLD_DEFAULT, "RIL_onUnsolicitedResponse"));
        if (fn == nullptr) {
            RLOGE("Failed to resolve RIL_onUnsolicitedResponse: %s", dlerror());
            return;
        }
    }
    if (unsolResponse == RIL_UNSOL_RESPONSE_NEW_SMS ||
        unsolResponse == RIL_UNSOL_RESPONSE_NEW_SMS_STATUS_REPORT) {
        const size_t length = x620::sms_hex_length(static_cast<const char*>(data), datalen);
        if (!length) {
            RLOGE("Invalid incoming SMS framing on socket %d", slot);
            return;
        }
        fn(unsolResponse, data, length, socket_id);
        return;
    }
    if (unsolResponse == RIL_UNSOL_SIGNAL_STRENGTH) {
        RIL_SignalStrength_v10 ss = {};
        if (repack_signal_strength(data, datalen, &ss)) {
            fn(unsolResponse, &ss, sizeof(ss), socket_id);
        }
        return;
    }
    if (unsolResponse == RIL_UNSOL_CELL_INFO_LIST) {
        std::vector<RIL_CellInfo_v12> repacked;
        repack_cell_info_list(data, datalen, &repacked);
        fn(unsolResponse, repacked.empty() ? nullptr : repacked.data(),
           repacked.size() * sizeof(RIL_CellInfo_v12), socket_id);
        return;
    }
    if (unsolResponse == RIL_UNSOL_DATA_CALL_LIST_CHANGED) {
        DataCallResponses packed;
        if (repack_data_calls(data, datalen, &packed)) {
            fn(unsolResponse, packed.calls.data(),
               packed.calls.size() * sizeof(packed.calls.front()), socket_id);
            return;
        }
    }
    fn(unsolResponse, data, datalen, socket_id);
}

void RIL_requestProxyTimedCallback(RIL_TimedCallback callback, void* param,
                                   const struct timeval* relativeTime,
                                   int proxyId) {
    if (g_legacy_proxy_callback != nullptr) {
        g_legacy_proxy_callback(callback, param, relativeTime, proxyId);
        return;
    }
    static RilTimedCbFn fn = nullptr;
    if (fn == nullptr) {
        fn = reinterpret_cast<RilTimedCbFn>(dlsym(RTLD_DEFAULT, "RIL_requestTimedCallback"));
        if (fn == nullptr && g_aosp_env != nullptr) {
            fn = g_aosp_env->RequestTimedCallback;
        }
        if (fn == nullptr) {
            RLOGE("Failed to resolve RIL_requestTimedCallback: %s", dlerror());
            return;
        }
    }
    fn(callback, param, relativeTime);
}

int RIL_queryMyProxyIdByThread() {
    return g_legacy_proxy_for_thread != nullptr ? g_legacy_proxy_for_thread() : 0;
}

void IMS_RIL_onRequestComplete(RIL_Token t, RIL_Errno e, void* response, size_t responselen) {
    if (g_legacy_ims_complete != nullptr) {
        g_legacy_ims_complete(t, e, response, responselen);
    }
}

void IMS_RIL_onUnsolicitedResponse(int unsolResponse, const void* data,
                                   size_t datalen, RIL_SOCKET_ID socket_id) {
    const int slot = socket_id;
    if (unsolResponse == kMtkImsRegistrationInfo && data != nullptr &&
        datalen == 3 * sizeof(int) && slot >= 0 && slot < SIM_COUNT) {
        const auto* registration = static_cast<const int*>(data);
        if (registration[2] == slot) {
            const bool registered = registration[0] == 1 &&
                                    (registration[1] & kMtkImsVoiceOverLte) != 0;
            if (g_ims_voice_registered[slot].exchange(registered) != registered &&
                ims_voice_enabled(slot)) {
                RIL_onUnsolicitedResponseSocket(RIL_UNSOL_RESPONSE_VOICE_NETWORK_STATE_CHANGED,
                                                 nullptr, 0, socket_id);
            }
        }
    }
    if (unsolResponse == kMtkIncomingCall) {
        on_incoming_voice(data, datalen, socket_id);
    }
    if (unsolResponse == kMtkImsCallInfo && slot >= 0 && slot < SIM_COUNT &&
        g_ims_voice_registered[slot].load()) {
        RIL_onUnsolicitedResponseSocket(RIL_UNSOL_RESPONSE_CALL_STATE_CHANGED, nullptr, 0, socket_id);
    }
    if (g_legacy_ims_unsol != nullptr) {
        g_legacy_ims_unsol(unsolResponse, data, datalen, socket_id);
    }
}

void RIL_UpdateToVT(int /* vtType */, int /* msgId */, const void* /* data */,
                    int /* datalen */, RIL_SOCKET_ID /* socket_id */) {
}

}  // extern "C"
