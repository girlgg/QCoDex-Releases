#include "transaction.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <qcodex/crypto/sha256.hpp>
#include <format>
#include <thread>

namespace qcodex::exporting::detail {
    namespace fs = std::filesystem;

    bool Transaction::begin_blocks(std::string_view source, diagnostics::Failure &failure) {
        std::string scope;
        if (!crypto::sha256(std::as_bytes(std::span(source)), scope, failure, stop)) {
            return false;
        }
        const auto directory = parent / L".qcodex-blocks-v2" / scope;
        fs::path checked;
        if (!resolve(directory, checked, failure)) {
            return false;
        }
        std::error_code ec;
        fs::create_directories(directory, ec);
        if (ec) {
            return true;
        }
        if (!resolve(directory, cache_directory, failure)) {
            return false;
        }
        for (fs::directory_iterator it(cache_directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            const auto name = it->path().filename().wstring();
            if (name.size() != 129 || name[64] != L'-' ||
                name.substr(0, 64).find_first_not_of(L"0123456789abcdef") != std::wstring::npos ||
                name.substr(65).find_first_not_of(L"0123456789abcdef") != std::wstring::npos) {
                continue;
            }
            diagnostics::Failure ignored;
            if (reject_link(it->path(), ignored) && it->is_regular_file(ec)) {
                cached.emplace(std::string(name.begin(), name.begin() + 64), it->path());
            }
        }
        return true;
    }

    bool Transaction::block(
        const fs::path &path, std::string key, fs::path &absolute, bool &reused, diagnostics::Failure &failure) {
        reused = false;
        if (!reserve(path, absolute, failure)) {
            return false;
        }
        if (!connected || cache_directory.empty()) {
            return true;
        }
        block_keys.emplace(path, key);
        const auto found = cached.find(key);
        if (found == cached.end()) {
            return true;
        }
        std::error_code ec;
        fs::create_hard_link(found->second, absolute, ec);
        if (ec) {
            return true;
        }
        ArtifactRecord observed;
        if (!observe_artifact(root, path, "", {}, observed, failure, stop)) {
            return false;
        }
        if (found->second.filename() == fs::path(key + "-" + observed.sha256)) {
            reused_paths.insert(path);
            reused = true;
            return true;
        }
        // 缓存内容损坏时只移除本事务的链接，重新编码。
        observations.erase(absolute);
        if (!fs::remove(absolute, ec)) {
            failure = {"live_cache", "Cannot discard corrupt staged block"};
            return false;
        }
        return true;
    }

    void Transaction::retain_blocks(ProjectReceipt &receipt) {
        // 已收到工程回执，不将缓存维护失败伪装为工程回滚。只保留该来源最后一次成功使用的块。
        observations.clear();
        std::error_code ec;
        for (const auto &entry : artifacts) {
            if (entry.role == "primary") {
                continue;
            }
            fs::path path;
            diagnostics::Failure ignored;
            if (!io::decode_path(entry.path, path, ignored)) {
                continue;
            }
            if (reused_paths.contains(path)) {
                ++receipt.reused_blocks;
                receipt.reused_bytes += entry.bytes;
            } else {
                ++receipt.written_blocks;
                receipt.written_bytes += entry.bytes;
            }
            const auto key = block_keys.find(path);
            if (key == block_keys.end()) {
                continue;
            }
            const auto target = cache_directory / (key->second + "-" + entry.sha256);
            auto old = cached.find(key->second);
            if (old != cached.end() && old->second == target) {
                if (reused_paths.contains(path)) {
                    cached.erase(old);
                    continue;
                }
                fs::remove(target, ec);
                cached.erase(old);
            }
            fs::create_hard_link(root / path, target, ec);
        }
        for (const auto &[key, path] : cached) {
            fs::remove(path, ec);
        }
    }

    bool Transaction::deliver_live(std::string_view format,
        ProjectReceipt &receipt,
        diagnostics::Failure &failure,
        const std::function<bool()> &recheck) {
        using namespace std::chrono_literals;
        const auto file = std::ranges::find(artifacts, "primary", &ArtifactRecord::role);
        std::string id, stage;
        if (file == artifacts.end() || !random_id(id, failure) || !io::encode_path(root.filename(), stage, failure)) {
            return false;
        }
        // 目录身份让盘符大小写与路径别名不影响会话。两种接收器可监视同一目录。
        BY_HANDLE_FILE_INFORMATION info{};
        HANDLE directory = CreateFileW(parent.c_str(),
            FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS,
            nullptr);
        const bool found = directory != INVALID_HANDLE_VALUE && GetFileInformationByHandle(directory, &info);
        if (directory != INVALID_HANDLE_VALUE) {
            CloseHandle(directory);
        }
        if (!found) {
            failure = {"live_folder", "Cannot identify Live Connect directory"};
            return false;
        }
        auto endpoint = std::format(LR"(\\.\pipe\QCoDex.v1.{}.{}.{}.{})",
            format == "blend" ? L"blend" : L"qcue",
            info.dwVolumeSerialNumber,
            info.nFileIndexHigh,
            info.nFileIndexLow);
        HANDLE pipe = INVALID_HANDLE_VALUE;
        // 上一项的回执已读，接收器可能仍在等待下一次主线程轮询才能释放管道实例。
        const auto retry = std::chrono::steady_clock::now() + 2s;
        do {
            pipe = CreateFileW(endpoint.c_str(),
                GENERIC_READ | GENERIC_WRITE,
                0,
                nullptr,
                OPEN_EXISTING,
                SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                nullptr);
            if (pipe != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY) {
                break;
            }
            std::this_thread::sleep_for(25ms);
        } while (!stop.stop_requested() && std::chrono::steady_clock::now() < retry);
        if (pipe == INVALID_HANDLE_VALUE) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            failure = {"live_disconnected", "Start Live Connect in the target project for this output folder"};
            return false;
        }
        const std::unique_ptr<void, decltype(&CloseHandle)> connection(pipe, CloseHandle);
        for (bool apply : {false, true}) {
            std::string text;
            if (!encode_json_record(glz::obj{"action",
                                        apply ? "apply" : "offer",
                                        "id",
                                        id,
                                        "file",
                                        stage + "/" + file->path,
                                        "revision",
                                        file->sha256},
                    text,
                    failure)) {
                return false;
            }
            if (apply && !recheck()) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            DWORD written = 0;
            if (text.size() > 16384 ||
                !WriteFile(pipe, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) ||
                written != text.size()) {
                failure = {"live_disconnected", "Cannot send Live Connect request"};
                return false;
            }
            const auto deadline = std::chrono::steady_clock::now() + (apply ? 300s : 10s);
            DWORD available = 0;
            while (PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) && available == 0 &&
                std::chrono::steady_clock::now() < deadline) {
                if (!apply && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::this_thread::sleep_for(25ms);
            }
            receipt = {};
            text.resize(std::min<DWORD>(available, 16384));
            DWORD count = 0;
            if (available != 0 && available == text.size() && ReadFile(pipe, text.data(), available, &count, nullptr) &&
                count == available && !glz::read_json(receipt, text) && receipt.id == id &&
                receipt.revision == file->sha256) {
                if (!apply && receipt.state == "ready") {
                    continue;
                }
                if (apply &&
                    (receipt.state == "created" || receipt.state == "updated" || receipt.state == "unchanged")) {
                    retain_blocks(receipt);
                    return true;
                }
                if (receipt.state == "conflict" || receipt.state == "error") {
                    failure = {receipt.state == "conflict" ? "live_conflict" : "live_failed", receipt.message};
                    return false;
                }
            }
            failure = apply ? diagnostics::Failure{"live_outcome_unknown",
                                  "Missing commit receipt. Check the project before retrying"}
                            : diagnostics::Failure{"live_disconnected", "Invalid or missing Live Connect handshake"};
            return false;
        }
        return false;
    }
}
