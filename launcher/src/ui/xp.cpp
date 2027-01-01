#include "xp.hpp"

#include "../util.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <intrin.h>
#include <iterator>
#include <string>

namespace launcher::ui::xp {

namespace {

bool realXp() { return GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "InitOnceExecuteOnce") == nullptr; }

}  // namespace

bool wanted() { return std::getenv("FALCON_XP") != nullptr || realXp(); }

bool loadStandIn(const unsigned char* bytes, std::size_t size, const std::filesystem::path& bin) {
    const std::filesystem::path file = bin / "fxkrnl32.dll";
    std::error_code ec;
    std::filesystem::create_directories(bin, ec);
    writeFileAtomic(file, std::string_view(reinterpret_cast<const char*>(bytes), size));  // (fails only when it is in use: the same file)
    return LoadLibraryW(file.c_str()) != nullptr;
}

std::filesystem::path redirected(const std::filesystem::path& library) {
    std::filesystem::path out = library;
    out.replace_extension(".xp.dll");
    std::error_code ec;
    if (std::filesystem::exists(out, ec)) return out;
    std::ifstream in(library, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // The name stands once, in the import table; the new one is as long as the old, so nothing moves.
    const std::string from = "KERNEL32.dll", to = "fxkrnl32.dll";
    bool found = false;
    for (std::size_t at = bytes.find(from); at != std::string::npos; at = bytes.find(from, at + 1)) {
        bytes.replace(at, from.size(), to);
        found = true;
    }
    if (!found || !writeFileAtomic(out, bytes)) return {};
    return out;
}

void setUpThreadStorage(HMODULE library) {
    if (!realXp()) return;
    auto* base = reinterpret_cast<unsigned char*>(library);
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& entry = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    if (entry.VirtualAddress == 0) return;
    const auto* tls = reinterpret_cast<const IMAGE_TLS_DIRECTORY*>(base + entry.VirtualAddress);
    const std::size_t initial = static_cast<std::size_t>(tls->EndAddressOfRawData - tls->StartAddressOfRawData);
    void* block = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, std::max<std::size_t>(16, initial + tls->SizeOfZeroFill));
    // A longer list of per-thread blocks for this thread: the program's own stays first, the library takes a slot far from it.
    constexpr DWORD kSlots = 64, kSlot = 32;
    auto** list = static_cast<void**>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, kSlots * sizeof(void*)));
    if (block == nullptr || list == nullptr) return;
    std::memcpy(block, reinterpret_cast<const void*>(tls->StartAddressOfRawData), initial);
#ifdef _WIN64
    constexpr unsigned long kThreadStorage = 0x58;  // TEB.ThreadLocalStoragePointer
    auto** old = reinterpret_cast<void**>(__readgsqword(kThreadStorage));
#else
    constexpr unsigned long kThreadStorage = 0x2C;
    auto** old = reinterpret_cast<void**>(__readfsdword(kThreadStorage));
#endif
    if (old != nullptr) list[0] = old[0];
    list[kSlot] = block;
    auto* index = reinterpret_cast<DWORD*>(tls->AddressOfIndex);
    DWORD protection = 0;
    VirtualProtect(index, sizeof(DWORD), PAGE_READWRITE, &protection);
    *index = kSlot;
    VirtualProtect(index, sizeof(DWORD), protection, &protection);
#ifdef _WIN64
    __writegsqword(kThreadStorage, reinterpret_cast<unsigned long long>(list));
#else
    __writefsdword(kThreadStorage, reinterpret_cast<unsigned long>(list));
#endif
}

}  // namespace launcher::ui::xp
