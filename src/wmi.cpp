#include "wmi.hpp"

#include <cstdio>
#include <memory>

namespace shadows::wmi {
namespace {
using Microsoft::WRL::ComPtr;
using BStr = std::unique_ptr<OLECHAR, decltype(&SysFreeString)>;
constexpr LONG timeoutMs = 3500;

struct Property {
    VARIANT data{};

    Property(const Row& row, const wchar_t* name) {
        if (row.status == S_OK && row.object &&
            FAILED(row.object->Get(name, 0, &data, nullptr, nullptr)))
            VariantClear(&data);
    }
    Property(const Property&) = delete;
    Property& operator=(const Property&) = delete;
    ~Property() { VariantClear(&data); }
};

HRESULT connect(const wchar_t* path, ComPtr<IWbemServices>& services) {
    ComPtr<IWbemLocator> locator;
    HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(locator.GetAddressOf()));
    if (FAILED(hr)) return hr;

    BStr ns(SysAllocString(path), SysFreeString);
    if (!ns) return E_OUTOFMEMORY;
    hr = locator->ConnectServer(ns.get(), nullptr, nullptr, nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT,
                                nullptr, nullptr, services.GetAddressOf());
    if (FAILED(hr)) return hr;
    // A private connection is required by the Windows volume encryption provider.
    return CoSetProxyBlanket(services.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                             RPC_C_AUTHN_LEVEL_PKT_PRIVACY, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
}

Row queryFirst(IWbemServices* services, const wchar_t* query) {
    BStr language(SysAllocString(L"WQL"), SysFreeString);
    BStr statement(SysAllocString(query), SysFreeString);
    if (!language || !statement) return {E_OUTOFMEMORY, {}};

    ComPtr<IEnumWbemClassObject> rows;
    HRESULT hr = services->ExecQuery(language.get(), statement.get(),
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY | WBEM_FLAG_ENSURE_LOCATABLE,
        nullptr, rows.GetAddressOf());
    if (FAILED(hr)) return {hr, {}};

    Row result;
    ULONG count = 0;
    hr = rows->Next(timeoutMs, 1, result.object.GetAddressOf(), &count);
    if (hr == WBEM_S_TIMEDOUT) return {HRESULT_FROM_WIN32(ERROR_TIMEOUT), {}};
    if (FAILED(hr)) return {hr, {}};
    if (count == 1 && result.object) result.status = S_OK;
    else if (hr != WBEM_S_FALSE) result.status = E_UNEXPECTED;
    return result;
}
} // namespace

Row first(const wchar_t* localNamespace, const wchar_t* query) {
    ComPtr<IWbemServices> services;
    const HRESULT hr = connect(localNamespace, services);
    if (FAILED(hr)) return {hr, {}};
    return queryFirst(services.Get(), query);
}

Row tpmReadiness() {
    ComPtr<IWbemServices> services;
    HRESULT hr = connect(L"ROOT\\CIMV2\\Security\\MicrosoftTpm", services);
    if (FAILED(hr)) return {hr, {}};
    const Row tpm = queryFirst(services.Get(), L"SELECT SpecVersion FROM Win32_Tpm");
    if (tpm.status != S_OK) return tpm;

    const auto path = tpm.text(L"__RELPATH");
    if (!path || path->empty()) return {E_UNEXPECTED, {}};
    BStr target(SysAllocString(path->c_str()), SysFreeString);
    BStr method(SysAllocString(L"IsReady"), SysFreeString);
    if (!target || !method) return {E_OUTOFMEMORY, {}};

    ComPtr<IWbemCallResult> pending;
    hr = services->ExecMethod(target.get(), method.get(), WBEM_FLAG_RETURN_IMMEDIATELY,
                              nullptr, nullptr, nullptr, pending.GetAddressOf());
    if (FAILED(hr)) return {hr, {}};
    Row output;
    hr = pending->GetResultObject(timeoutMs, output.object.GetAddressOf());
    if (hr == WBEM_S_TIMEDOUT) return {HRESULT_FROM_WIN32(ERROR_TIMEOUT), {}};
    if (FAILED(hr)) return {hr, {}};
    output.status = S_OK;
    const auto code = output.number(L"ReturnValue");
    if (!code) return {E_UNEXPECTED, {}};
    if (*code != 0) return {HRESULT_FROM_WIN32(*code), {}};
    return output;
}

MethodResult execStaticMethod(const wchar_t* localNamespace, const wchar_t* className,
                              const wchar_t* methodName, std::initializer_list<MethodParam> params,
                              LONG callTimeoutMs) {
    ComPtr<IWbemServices> services;
    HRESULT hr = connect(localNamespace, services);
    if (FAILED(hr)) return {hr, std::nullopt};

    BStr clsName(SysAllocString(className), SysFreeString);
    BStr mthName(SysAllocString(methodName), SysFreeString);
    if (!clsName || !mthName) return {E_OUTOFMEMORY, std::nullopt};

    ComPtr<IWbemClassObject> inParams;
    if (params.size() > 0) {
        ComPtr<IWbemClassObject> cls;
        hr = services->GetObject(clsName.get(), 0, nullptr, cls.GetAddressOf(), nullptr);
        if (FAILED(hr) || !cls) return {FAILED(hr) ? hr : E_UNEXPECTED, std::nullopt};

        ComPtr<IWbemClassObject> inSignature;
        hr = cls->GetMethod(mthName.get(), 0, inSignature.GetAddressOf(), nullptr);
        if (FAILED(hr) || !inSignature) return {FAILED(hr) ? hr : E_UNEXPECTED, std::nullopt};

        hr = inSignature->SpawnInstance(0, inParams.GetAddressOf());
        if (FAILED(hr) || !inParams) return {FAILED(hr) ? hr : E_UNEXPECTED, std::nullopt};

        for (const auto& param : params) {
            VARIANT v{};
            VariantInit(&v);
            if (param.kind == MethodParam::Kind::Bool) {
                v.vt = VT_BOOL;
                v.boolVal = param.boolValue ? VARIANT_TRUE : VARIANT_FALSE;
            } else {
                v.vt = VT_UI1;
                v.bVal = param.uint8Value;
            }
            hr = inParams->Put(param.name, 0, &v, 0);
            VariantClear(&v);
            if (FAILED(hr)) return {hr, std::nullopt};
        }
    }

    ComPtr<IWbemCallResult> pending;
    hr = services->ExecMethod(clsName.get(), mthName.get(), WBEM_FLAG_RETURN_IMMEDIATELY,
                              nullptr, inParams.Get(), nullptr, pending.GetAddressOf());
    if (FAILED(hr) || !pending) return {FAILED(hr) ? hr : E_UNEXPECTED, std::nullopt};

    Row output;
    hr = pending->GetResultObject(callTimeoutMs, output.object.GetAddressOf());
    if (hr == WBEM_S_TIMEDOUT) return {HRESULT_FROM_WIN32(ERROR_TIMEOUT), std::nullopt};
    if (FAILED(hr)) return {hr, std::nullopt};
    output.status = S_OK;
    return {S_OK, output.number(L"ReturnValue")};
}

std::optional<uint32_t> Row::number(const wchar_t* property) const {
    const Property p(*this, property);
    const auto& v = p.data;
    switch (v.vt) {
    case VT_UI1: return v.bVal;
    case VT_UI2: return v.uiVal;
    case VT_UI4: return v.ulVal;
    case VT_I2: if (v.iVal >= 0) return v.iVal; break;
    case VT_I4: return static_cast<uint32_t>(v.lVal); // WMI also maps CIM_UINT32 to VT_I4.
    }
    return std::nullopt;
}

std::optional<bool> Row::boolean(const wchar_t* property) const {
    const Property p(*this, property);
    if (p.data.vt != VT_BOOL) return std::nullopt;
    return p.data.boolVal != VARIANT_FALSE;
}

std::optional<std::wstring> Row::text(const wchar_t* property) const {
    const Property p(*this, property);
    if (p.data.vt != VT_BSTR || !p.data.bstrVal) return std::nullopt;
    return std::wstring(p.data.bstrVal, SysStringLen(p.data.bstrVal));
}

std::optional<std::vector<uint32_t>> Row::numbers(const wchar_t* property) const {
    const Property p(*this, property);
    if (p.data.vt != (VT_ARRAY | VT_I4) && p.data.vt != (VT_ARRAY | VT_UI4)) return std::nullopt;
    SAFEARRAY* values = p.data.parray;
    if (!values || SafeArrayGetDim(values) != 1) return std::nullopt;

    LONG low = 0, high = 0;
    if (FAILED(SafeArrayGetLBound(values, 1, &low)) || FAILED(SafeArrayGetUBound(values, 1, &high)))
        return std::nullopt;
    std::vector<uint32_t> result;
    for (LONG i = low; i <= high; ++i) {
        uint32_t item = 0;
        if (FAILED(SafeArrayGetElement(values, &i, &item))) return std::nullopt;
        result.push_back(item);
        if (i == high) break;
    }
    return result;
}

std::string Row::reason() const {
    switch (status) {
    case S_OK: return "Windows did not report this property.";
    case S_FALSE: return "Windows returned no matching record.";
    case E_ACCESSDENIED:
    case static_cast<HRESULT>(WBEM_E_ACCESS_DENIED): return "Windows denied access to this information.";
    case static_cast<HRESULT>(WBEM_E_INVALID_NAMESPACE):
    case static_cast<HRESULT>(WBEM_E_INVALID_CLASS): return "This Windows installation lacks the required WMI provider.";
    case HRESULT_FROM_WIN32(ERROR_TIMEOUT): return "The Windows provider did not respond in time.";
    default:
        char message[80];
        std::snprintf(message, sizeof message, "Windows could not read this setting (0x%08lX).",
                      static_cast<unsigned long>(status));
        return message;
    }
}
} // namespace shadows::wmi
