#pragma once

#include <windows.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <cstdint>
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

Row first(const wchar_t* localNamespace, const wchar_t* query);
Row tpmReadiness();

} // namespace shadows::wmi
