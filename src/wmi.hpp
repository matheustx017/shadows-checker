#pragma once

#include <windows.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace shadows::wmi {

// Borrow the caller's COM apartment. Keep results on the worker thread.
struct Row {
    HRESULT status = S_FALSE; // S_OK for one row, S_FALSE only for an empty query.
    Microsoft::WRL::ComPtr<IWbemClassObject> object;

    std::optional<uint32_t> number(const wchar_t* property) const;
    std::optional<bool> boolean(const wchar_t* property) const;
    std::optional<std::wstring> text(const wchar_t* property) const;
    std::optional<std::vector<uint32_t>> numbers(const wchar_t* property) const;
    std::string reason() const;
};

struct MethodParam {
    const wchar_t* name = nullptr;
    enum class Kind { Bool, Uint8 } kind = Kind::Bool;
    bool boolValue = false;
    uint8_t uint8Value = 0;

    static MethodParam boolean(const wchar_t* paramName, bool value) {
        return {paramName, Kind::Bool, value, 0};
    }
    static MethodParam uint8(const wchar_t* paramName, uint8_t value) {
        return {paramName, Kind::Uint8, false, value};
    }
};

struct MethodResult {
    HRESULT status = E_FAIL;
    std::optional<uint32_t> returnValue;
};

Row first(const wchar_t* localNamespace, const wchar_t* query);
Row tpmReadiness();
MethodResult execStaticMethod(const wchar_t* localNamespace, const wchar_t* className,
                              const wchar_t* methodName, std::initializer_list<MethodParam> params = {},
                              LONG timeoutMs = 15000);

} // namespace shadows::wmi
