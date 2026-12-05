#include "../src/windows_services.hpp"
#include <iostream>

int main() {
    using namespace eye::win;
    wchar_t configured[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"EBR_TEST_ROOT", configured, DWORD(std::size(configured)));
    if (!length || length >= std::size(configured)) return 2;
    const auto root = std::filesystem::path(configured);
    if (!root.is_absolute() || root.filename().empty()) return 2;
    std::error_code pathError;
    const auto workspace = std::filesystem::weakly_canonical(std::filesystem::current_path(), pathError);
    if (pathError) return 2;
    const auto parent = std::filesystem::weakly_canonical(root.parent_path(), pathError);
    if (pathError) return 2;
    const auto relativeParent = parent.lexically_relative(workspace);
    if (relativeParent.empty()) return 2;
    for (const auto& part : relativeParent) if (part == L"..") return 2;
    const DWORD parentAttributes = GetFileAttributesW(parent.c_str());
    // Canonical containment above rejects a junction that escapes the checkout while allowing
    // workspace directories managed by cloud-sync providers to carry their own reparse tag.
    if (parentAttributes == INVALID_FILE_ATTRIBUTES || !(parentAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        !CreateDirectoryW(root.c_str(), nullptr)) return 2;

    unsigned checks = 0, failures = 0;
    const auto check = [&](bool passed, const char* description) {
        ++checks;
        if (!passed) {
            ++failures;
            std::cerr << "FAIL: " << description << '\n';
        }
    };
    const auto settings = (root / L"settings.ini").wstring();
    const std::string original = "work=30\n";
    const auto decode = [&](const std::string& bytes) { return bytes == original; };
    const auto contains = [](const std::wstring& path, const std::string& expected) {
        std::string contents;
        return read(path, contents) && contents == expected;
    };
    check(loadRecoverable(settings, 64, decode) == SavedFile::Ready, "missing settings allow first save");
    check(writeAtomic(settings, original), "create synthetic settings");
    HANDLE lock = CreateFileW(settings.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    check(lock != INVALID_HANDLE_VALUE, "obtain an exclusive sharing lock");
    if (lock != INVALID_HANDLE_VALUE) {
        check(loadRecoverable(settings, 64, decode) == SavedFile::Unavailable, "sharing violation blocks recovery writes");
        check(!writeAtomic(settings, "replacement"), "sharing violation makes the atomic save fail");
        CloseHandle(lock);
    }
    check(contains(settings, original), "failed atomic save preserves original bytes");
    check(loadRecoverable(settings, 64, decode) == SavedFile::Ready, "restart after lock release reads valid settings");
    check(writeAtomic(settings, "first damaged copy"), "write first corrupt version");
    check(loadRecoverable(settings, 64, decode) == SavedFile::Recovered, "preserve first corrupt version");
    check(writeAtomic(settings, "second damaged copy"), "write second corrupt version");
    check(loadRecoverable(settings, 64, decode) == SavedFile::Recovered, "preserve second corrupt version");
    check(contains(settings + L".corrupt", "first damaged copy"), "first recovery copy survives subsequent corruption");
    check(contains(settings + L".corrupt.1", "second damaged copy"), "numbered backup retains second copy");

    check(writeAtomic(settings, "locked damaged copy"), "prepare corrupt source for the rename failure");
    lock = CreateFileW(settings.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    check(lock != INVALID_HANDLE_VALUE, "obtain lock permitting reads but denying rename");
    if (lock != INVALID_HANDLE_VALUE) {
        check(loadRecoverable(settings, 64, decode) == SavedFile::Unavailable, "failed quarantine blocks replacement");
        CloseHandle(lock);
    }
    check(contains(settings, "locked damaged copy"), "failed quarantine preserves file at its original path");
    check(loadRecoverable(settings, 4, decode) == SavedFile::Recovered, "oversized file is preserved without decoding");
    check(contains(settings + L".corrupt.2", "locked damaged copy"), "oversized recovery copy retains all bytes");
    check(writeAtomic(settings, original), "successful save after recovery");
    std::error_code error;
    std::filesystem::remove_all(root, error);
    check(!error, "clean up disposable fixture directory");
    std::cout << checks << " Windows data-recovery assertions, " << failures << " failures.\n";
    return failures ? 1 : 0;
}
