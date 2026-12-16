#include "injector_types.hpp"

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// 0x140001b20 / 0x140002340: Convert UTF-8/ACP narrow string to UTF-16 std::wstring
void utf8_to_wide_string(std::wstring* out_wide, const std::string& narrow) {
    if (!out_wide) return;
    out_wide->clear();
    if (narrow.empty()) return;
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, narrow.data(), static_cast<int>(narrow.size()), nullptr, 0);
    if (needed <= 0) {
        throw std::runtime_error("MultiByteToWideChar failed");
    }
    out_wide->resize(static_cast<size_t>(needed));
    MultiByteToWideChar(
        CP_UTF8, 0, narrow.data(), static_cast<int>(narrow.size()), out_wide->data(), needed);
}

// 0x140003fe0: Read an entire binary file at `path` into `out_buf`
void read_binary_file_all(std::vector<uint8_t>* out_buf, const std::wstring& path) {
    if (!out_buf) return;
    std::ifstream file(std::filesystem::path(path), std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw std::runtime_error("failed to open target PE file");
    }
    const std::streamsize sz = file.tellg();
    if (sz < 0) {
        throw std::runtime_error("failed to determine target PE file size");
    }
    file.seekg(0, std::ios::beg);
    out_buf->assign(static_cast<size_t>(sz), 0);
    if (sz > 0) {
        file.read(reinterpret_cast<char*>(out_buf->data()), sz);
    }
}

// 0x140009bb0: Resolve `%TEMP%` directory and append a generated driver filename
std::wstring get_temp_driver_path(const std::wstring& driver_name) {
    wchar_t temp_buf[MAX_PATH + 1]{};
    const DWORD len = GetTempPathW(MAX_PATH + 1, temp_buf);
    if (len == 0 || len > MAX_PATH) {
        return {};
    }
    std::wstring dir(temp_buf, len);
    while (!dir.empty() && dir.back() == L'\\') {
        dir.pop_back();
    }
    return dir + L"\\" + driver_name;
}
