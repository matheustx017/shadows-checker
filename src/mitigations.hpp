#pragma once

#include <windows.h>

#include <array>
#include <cstdint>
#include <optional>

namespace shadows::mitigations {

enum class PolicyId : ULONG {
    Dep = 0,
    Aslr = 1,
    ControlFlowGuard = 7,
    Sehop = 13,
    Heap = 14,
};

enum class Target {
    Cfg,
    Dep,
    MandatoryAslr,
    BottomUp,
    HighEntropy,
    Sehop,
    Heap,
};

struct DepPolicy {
    uint64_t dep = 0;
};

struct AslrPolicy {
    uint64_t forceRelocateImages = 0;
    uint64_t bottomUpRandomization = 0;
    uint64_t highEntropyRandomization = 0;
};

struct CfgPolicy {
    uint64_t controlFlowGuard = 0;
    uint64_t strictControlFlowGuard = 0;
};

struct SehopPolicy {
    uint64_t sehop = 0;
};

struct HeapPolicy {
    uint64_t terminateOnHeapErrors = 0;
};

using QueryFn = LONG(NTAPI*)(PCWSTR imagePath, ULONG policy, ULONG flags, PVOID buffer, ULONG bufferSize);
using SetFn = LONG(NTAPI*)(PCWSTR imagePath, ULONG policy, ULONG flags, PVOID buffer, ULONG bufferSize);

constexpr LONG statusObjectNameNotFound = static_cast<LONG>(0xC0000034L);
constexpr LONG statusNotFound = static_cast<LONG>(0xC0000225L);
constexpr LONG statusAccessDenied = static_cast<LONG>(0xC0000022L);
constexpr uint64_t stateMask = 3ULL;
constexpr uint64_t stateOn = 1ULL;
constexpr uint64_t stateOff = 2ULL;

inline bool isNotConfiguredStatus(LONG status) {
    return status == statusObjectNameNotFound || status == statusNotFound;
}

template <typename T>
inline bool queryPolicy(QueryFn query, PolicyId id, T& out) {
    out = {};
    const LONG status = query(nullptr, static_cast<ULONG>(id), 0, &out, static_cast<ULONG>(sizeof(T)));
    if (status == 0) return true;
    if (isNotConfiguredStatus(status)) {
        out = {};
        return true;
    }
    return false;
}

inline uint8_t stateOf(uint64_t policyState) {
    const uint64_t s = policyState & stateMask;
    return s <= 2ULL ? static_cast<uint8_t>(s) : 0u;
}

// Returns {CFG, DEP, MandatoryAslr, BottomUp, HighEntropy, SEHOP, Heap}, each 0=NotSet, 1=On, 2=Off.
inline std::optional<std::array<uint8_t, 7>> querySystemMitigationsNative() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return std::nullopt;
    const auto query = reinterpret_cast<QueryFn>(GetProcAddress(ntdll, "RtlQueryImageMitigationPolicy"));
    if (!query) return std::nullopt;

    CfgPolicy cfg{};
    DepPolicy dep{};
    AslrPolicy aslr{};
    SehopPolicy sehop{};
    HeapPolicy heap{};
    if (!queryPolicy(query, PolicyId::ControlFlowGuard, cfg) ||
        !queryPolicy(query, PolicyId::Dep, dep) ||
        !queryPolicy(query, PolicyId::Aslr, aslr) ||
        !queryPolicy(query, PolicyId::Sehop, sehop) ||
        !queryPolicy(query, PolicyId::Heap, heap)) {
        return std::nullopt;
    }
    return std::array<uint8_t, 7>{
        stateOf(cfg.controlFlowGuard),
        stateOf(dep.dep),
        stateOf(aslr.forceRelocateImages),
        stateOf(aslr.bottomUpRandomization),
        stateOf(aslr.highEntropyRandomization),
        stateOf(sehop.sehop),
        stateOf(heap.terminateOnHeapErrors),
    };
}

inline unsigned long setSystemMitigationNative(Target target, bool enable) {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return 12;
    const auto query = reinterpret_cast<QueryFn>(GetProcAddress(ntdll, "RtlQueryImageMitigationPolicy"));
    const auto set = reinterpret_cast<SetFn>(GetProcAddress(ntdll, "RtlSetImageMitigationPolicy"));
    if (!query || !set) return 12;

    const uint64_t desired = enable ? stateOn : stateOff;
    auto apply = [&](PolicyId id, auto& policy, uint64_t& field) -> unsigned long {
        if (!queryPolicy(query, id, policy)) return 12;
        if (stateOf(field) == desired) return 10;
        field = (field & ~stateMask) | desired;
        const LONG status = set(nullptr, static_cast<ULONG>(id), 0, &policy, static_cast<ULONG>(sizeof(policy)));
        if (status == statusAccessDenied) return 13;
        if (status < 0) return 12;
        if (!queryPolicy(query, id, policy)) return 11;
        return stateOf(field) == desired ? 0 : 11;
    };

    switch (target) {
    case Target::Cfg: {
        CfgPolicy p{};
        return apply(PolicyId::ControlFlowGuard, p, p.controlFlowGuard);
    }
    case Target::Dep: {
        DepPolicy p{};
        return apply(PolicyId::Dep, p, p.dep);
    }
    case Target::MandatoryAslr: {
        AslrPolicy p{};
        return apply(PolicyId::Aslr, p, p.forceRelocateImages);
    }
    case Target::BottomUp: {
        AslrPolicy p{};
        return apply(PolicyId::Aslr, p, p.bottomUpRandomization);
    }
    case Target::HighEntropy: {
        AslrPolicy p{};
        return apply(PolicyId::Aslr, p, p.highEntropyRandomization);
    }
    case Target::Sehop: {
        SehopPolicy p{};
        return apply(PolicyId::Sehop, p, p.sehop);
    }
    case Target::Heap: {
        HeapPolicy p{};
        return apply(PolicyId::Heap, p, p.terminateOnHeapErrors);
    }
    }
    return 12;
}

inline unsigned long disableAllSystemMitigationsNative() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return 12;
    const auto query = reinterpret_cast<QueryFn>(GetProcAddress(ntdll, "RtlQueryImageMitigationPolicy"));
    const auto set = reinterpret_cast<SetFn>(GetProcAddress(ntdll, "RtlSetImageMitigationPolicy"));
    if (!query || !set) return 12;

    bool anyDenied = false;
    bool anyError = false;
    auto disablePolicy = [&](PolicyId id, auto& policy, auto&& mutate, auto&& verify) {
        if (!queryPolicy(query, id, policy)) {
            anyError = true;
            return;
        }
        mutate(policy);
        const LONG status = set(nullptr, static_cast<ULONG>(id), 0, &policy, static_cast<ULONG>(sizeof(policy)));
        if (status == statusAccessDenied) {
            anyDenied = true;
            return;
        }
        if (status < 0) {
            anyError = true;
            return;
        }
        if (!queryPolicy(query, id, policy) || !verify(policy)) anyError = true;
    };

    CfgPolicy cfg{};
    disablePolicy(PolicyId::ControlFlowGuard, cfg,
                  [](CfgPolicy& p) { p.controlFlowGuard = (p.controlFlowGuard & ~stateMask) | stateOff; },
                  [](const CfgPolicy& p) { return stateOf(p.controlFlowGuard) == stateOff; });

    DepPolicy dep{};
    disablePolicy(PolicyId::Dep, dep,
                  [](DepPolicy& p) { p.dep = (p.dep & ~stateMask) | stateOff; },
                  [](const DepPolicy& p) { return stateOf(p.dep) == stateOff; });

    AslrPolicy aslr{};
    disablePolicy(PolicyId::Aslr, aslr,
                  [](AslrPolicy& p) {
                      p.forceRelocateImages = (p.forceRelocateImages & ~stateMask) | stateOff;
                      p.bottomUpRandomization = (p.bottomUpRandomization & ~stateMask) | stateOff;
                      p.highEntropyRandomization = (p.highEntropyRandomization & ~stateMask) | stateOff;
                  },
                  [](const AslrPolicy& p) {
                      return stateOf(p.forceRelocateImages) == stateOff &&
                             stateOf(p.bottomUpRandomization) == stateOff &&
                             stateOf(p.highEntropyRandomization) == stateOff;
                  });

    SehopPolicy sehop{};
    disablePolicy(PolicyId::Sehop, sehop,
                  [](SehopPolicy& p) { p.sehop = (p.sehop & ~stateMask) | stateOff; },
                  [](const SehopPolicy& p) { return stateOf(p.sehop) == stateOff; });

    HeapPolicy heap{};
    disablePolicy(PolicyId::Heap, heap,
                  [](HeapPolicy& p) { p.terminateOnHeapErrors = (p.terminateOnHeapErrors & ~stateMask) | stateOff; },
                  [](const HeapPolicy& p) { return stateOf(p.terminateOnHeapErrors) == stateOff; });

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

} // namespace shadows::mitigations
