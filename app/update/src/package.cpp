#include <qcodex/update/portable.hpp>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/serialization/json.hpp>
#include <fstream>
#include <map>

namespace qcodex::update {
    namespace {
        struct Manifest {
            unsigned format = 0;
            std::string version;
            std::map<std::string, std::string> files;
            struct glaze {
                using T = Manifest;
                static constexpr auto value =
                    glz::object("format", &T::format, "version", &T::version, "files", &T::files);
            };
        };

        bool regular_entry(const std::filesystem::path &path, bool directory) {
            const auto attributes = GetFileAttributesW(path.c_str());
            return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                bool(attributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
        }

        bool extract(const std::filesystem::path &archive,
            const std::filesystem::path &destination,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::wstring system(MAX_PATH, L'\0');
            const auto size = GetSystemDirectoryW(system.data(), static_cast<UINT>(system.size()));
            if (!size || size >= system.size()) {
                failure = windows_failure("update_tar_location", GetLastError());
                return false;
            }
            system.resize(size);
            const std::array<std::wstring, 5> arguments{
                L"-xf", archive.native(), L"-C", destination.native(), L"--safe-writes"};
            Handle process;
            if (!start_process(std::filesystem::path(system) / L"tar.exe",
                    arguments,
                    {},
                    false,
                    CREATE_NO_WINDOW,
                    process,
                    failure)) {
                return false;
            }
            DWORD status;
            while ((status = WaitForSingleObject(process.get(), 100)) == WAIT_TIMEOUT) {
                if (stop.stop_requested()) {
                    TerminateProcess(process.get(), ERROR_CANCELLED);
                    WaitForSingleObject(process.get(), INFINITE);
                    failure = {"cancelled", "已取消解压更新"};
                    return false;
                }
            }
            DWORD code = 0;
            if (status != WAIT_OBJECT_0 || !GetExitCodeProcess(process.get(), &code) || code) {
                failure = {"update_extract", "无法完整解压便携更新包"};
                return false;
            }
            return true;
        }
    }

    bool remove_managed_tree(
        const std::filesystem::path &path, const std::filesystem::path &owner, diagnostics::Failure &failure) {
        std::error_code error;
        const auto base = std::filesystem::canonical(owner, error);
        if (error) {
            failure = {"update_cleanup", error.message()};
            return false;
        }
        const auto target = std::filesystem::weakly_canonical(path, error);
        const auto relative = target.lexically_relative(base);
        if (error || relative.empty() || relative == L"." || relative.is_absolute() || *relative.begin() == L"..") {
            failure = {"update_cleanup", "更新暂存目录超出所属路径"};
            return false;
        }
        std::filesystem::remove_all(path, error);
        if (error) {
            failure = {"update_cleanup", error.message()};
            return false;
        }
        return true;
    }

    bool verify_payload(const std::filesystem::path &directory,
        std::string_view version,
        const Progress &progress,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto manifest_path = directory / L"package-manifest.json";
        std::error_code error;
        if (!regular_entry(directory, true) || !regular_entry(manifest_path, false) ||
            std::filesystem::file_size(manifest_path, error) > 2 * 1024 * 1024 || error) {
            failure = {"update_manifest", "便携包缺少有效的文件清单"};
            return false;
        }
        Manifest manifest;
        std::ifstream input(manifest_path, std::ios::binary);
        const std::string json{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        constexpr serialization::JsonReadOptions options{};
        if (glz::read<options>(manifest, json) || manifest.format != 1 || manifest.version != version ||
            !manifest.files.contains("QCoDex.exe") || !manifest.files.contains("QCoDex-Cmd.exe") ||
            !manifest.files.contains("QCoDex-Updater.exe")) {
            failure = {"update_manifest", "便携包格式、版本或程序入口与更新不符"};
            return false;
        }
        const auto total = manifest.files.size();
        for (auto entry = std::filesystem::recursive_directory_iterator(directory, error);
            !error && entry != std::filesystem::recursive_directory_iterator();
            entry.increment(error)) {
            if (stop.stop_requested()) {
                failure = {"cancelled", "已取消核验便携包"};
                return false;
            }
            const auto &path = entry->path();
            if (regular_entry(path, true)) {
                continue;
            }
            if (path == manifest_path) {
                continue;
            }
            const auto relative = path.lexically_relative(directory).generic_u8string();
            const std::string key(relative.begin(), relative.end());
            const auto expected = manifest.files.find(key);
            if (expected == manifest.files.end() || !regular_entry(path, false)) {
                failure = {"update_manifest", "便携包包含清单之外的文件或重解析点：" + key};
                return false;
            }
            io::ReadOnlyFile file;
            std::string actual;
            if (!io::ReadOnlyFile::open(path, file, failure) || !crypto::sha256_file(file, actual, failure, stop)) {
                return false;
            }
            if (expected->second != actual) {
                failure = {"update_integrity", "便携包中的文件校验失败：" + key};
                return false;
            }
            manifest.files.erase(expected);
            if (progress) {
                progress(total - manifest.files.size(), total);
            }
        }
        if (error || !manifest.files.empty()) {
            failure = {"update_manifest", error ? error.message() : "便携包缺少清单中的文件"};
            return false;
        }
        return true;
    }

    bool package_prepared(const Layout &layout, std::string_view version, std::string_view digest) {
        if (layout.root.empty() || digest.size() != 64) {
            return false;
        }
        std::ifstream receipt(layout.state() / (std::string(version) + ".ready"), std::ios::binary);
        std::array<char, 65> bytes{};
        receipt.read(bytes.data(), bytes.size());
        return receipt.eof() && receipt.gcount() == 64 && std::string_view(bytes.data(), 64) == digest &&
            regular_entry(layout.staged(version) / L"package-manifest.json", false);
    }

    bool prepare_package(const Layout &layout,
        std::string_view version,
        const std::filesystem::path &archive,
        std::uint64_t size,
        std::string_view digest,
        const Progress &progress,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Version target, current;
        if (layout.root.empty() || !parse_version(version, target) || !parse_version(layout.version, current) ||
            target <= current) {
            failure = {"update_version", "便携更新必须是高于当前版本的发布包"};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(layout.state() / L"install.lock", lock, failure, stop, io::LockPolicy::try_once)) {
            return false;
        }
        io::ReadOnlyFile file;
        std::string actual;
        if (!io::ReadOnlyFile::open(archive, file, failure) || !crypto::sha256_file(file, actual, failure, stop)) {
            return false;
        }
        if (file.opened_observation().size != size || actual != digest) {
            failure = {"update_digest", "ZIP 大小或 SHA-256 与官方发布记录不符"};
            return false;
        }
        const auto stage = layout.staged(version);
        const auto scratch = layout.state() / (std::string(version) + ".extracting");
        if (!remove_managed_tree(scratch, layout.state(), failure)) {
            return false;
        }
        std::error_code error;
        std::filesystem::create_directory(scratch, error);
        if (error) {
            failure = {"update_staging", error.message()};
            return false;
        }
        const auto payload = scratch / L"versions" / version;
        const bool verified = extract(std::filesystem::absolute(archive), scratch, failure, stop) &&
            file.verify(failure) && regular_entry(scratch / L"versions", true) &&
            verify_payload(payload, version, progress, failure, stop);
        if (verified && remove_managed_tree(stage, layout.state(), failure)) {
            std::filesystem::rename(payload, stage, error);
            if (error) {
                failure = {"update_staging", error.message()};
            } else {
                write_record(layout.state() / (std::string(version) + ".ready"), digest, failure);
            }
        } else if (failure.code.empty()) {
            failure = {"update_staging", "ZIP 中找不到便携版本目录"};
        }
        diagnostics::Failure ignored;
        remove_managed_tree(scratch, layout.state(), ignored);
        return verified && failure.code.empty();
    }
}
