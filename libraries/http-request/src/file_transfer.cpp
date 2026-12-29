#include <atomic>
#include "internal.hpp"
#include <qcodex/io/writable_file.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/file.hpp>
#include <format>
#include <algorithm>
#include <thread>

namespace qcodex::http::detail::storage {
    /// @brief 同一强 ETag 下已落盘并 flush 的字节区间；起止位置均包含，单位为字节。
    struct Region {
        std::uint64_t start = 0, end = 0, received = 0;
    };
    /// @brief qcodex.http-part/1 元数据；恢复时先验证完整候选再采用区间声明。
    struct PartState {
        std::string schema, url, etag;
        std::uint64_t length = 0;
        std::vector<Region> regions;
    };
}
template<> struct glz::meta<qcodex::http::detail::storage::Region> {
    using T = qcodex::http::detail::storage::Region;
    static constexpr auto value = glz::array(qcodex::serialization::IntegerField<&T::start>::value,
        qcodex::serialization::IntegerField<&T::end>::value,
        qcodex::serialization::IntegerField<&T::received>::value);
};
template<> struct glz::meta<qcodex::http::detail::storage::PartState> {
    using T = qcodex::http::detail::storage::PartState;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "url",
        &T::url,
        "etag",
        &T::etag,
        "length",
        qcodex::serialization::IntegerField<&T::length>::value,
        "regions",
        &T::regions);
};
namespace qcodex::http::detail {

    namespace {
        using storage::PartState;
        using storage::Region;

        bool disk_failure(diagnostics::Failure &failure, const char *api) {
            failure = {"http_receive_file", std::string(api) + " failed for HTTP receive file"};
            return false;
        }

        bool save(const std::filesystem::path &path, const PartState &value, diagnostics::Failure &failure) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
                failure = {"http_receive_file", glz::format_error(error, text)};
                return false;
            }
            return io::publish_atomically(path, std::as_bytes(std::span(text)), failure);
        }

        bool strong_etag(std::string_view tag) {
            if (tag.size() < 2 || tag.front() != '"' || tag.back() != '"') {
                return false;
            }
            tag.remove_prefix(1);
            tag.remove_suffix(1);
            return std::ranges::all_of(tag, [](unsigned char c) {
                return c == 0x21 || (c >= 0x23 && c != 0x7f);
            });
        }

        bool content_range(std::string_view value, std::uint64_t start, std::uint64_t end, std::uint64_t total) {
            if (!value.starts_with("bytes ")) {
                return false;
            }
            value.remove_prefix(6);
            auto dash = value.find('-'), slash = value.find('/');
            if (dash == value.npos || slash == value.npos || dash > slash) {
                return false;
            }
            std::uint64_t a, b, n;
            return number(value.substr(0, dash), a) && number(value.substr(dash + 1, slash - dash - 1), b) &&
                number(value.substr(slash + 1), n) && a == start && b == end && n == total;
        }

        void set_header(Parameters &p, std::string name, std::string value) {
            for (auto &[n, v] : p.headers) {
                if (lower(n) == lower(name)) {
                    v = std::move(value);
                    return;
                }
            }
            p.headers.emplace_back(std::move(name), std::move(value));
        }
    }

    /// @brief 任务私有的同卷临时文件或续传目录。只在明确允许恢复且网络中断时整体交还续传目录。
    struct Staging {
        std::filesystem::path root, resume;
        bool directory = false;
        ~Staging() {
            if (root.empty()) {
                return;
            }
            std::error_code ec;
            if (directory) {
                std::filesystem::remove(root / L"body.part", ec);
                std::filesystem::remove(root / L"state", ec);
            }
            std::filesystem::remove(root, ec);
        }
    };
    /// @brief 仅回收本模块命名且所属进程已退出的临时文件或续传目录。无法核实所有者时保留。
    static void collect_abandoned(const std::filesystem::path &target) {
        WIN32_FIND_DATAW data{};
        const auto search = FindFirstFileW((target.wstring() + L".qcd-*.part").c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) {
            return;
        }
        const auto prefix = target.filename().wstring() + L".qcd-";
        do {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                continue;
            }
            const std::wstring_view name(data.cFileName);
            if (!name.starts_with(prefix)) {
                continue;
            }
            unsigned long pid = 0;
            unsigned long long tick = 0, sequence = 0;
            if (swscanf_s(data.cFileName + prefix.size(), L"%lu-%llu-%llu.part", &pid, &tick, &sequence) != 3 || !pid ||
                pid == GetCurrentProcessId() || name != prefix + std::format(L"{}-{}-{}.part", pid, tick, sequence)) {
                continue;
            }
            const auto process = OpenProcess(SYNCHRONIZE, FALSE, pid);
            const bool gone =
                process ? WaitForSingleObject(process, 0) == WAIT_OBJECT_0 : GetLastError() == ERROR_INVALID_PARAMETER;
            if (process) {
                CloseHandle(process);
            }
            if (gone) {
                Staging abandoned;
                abandoned.root = target.parent_path() / data.cFileName;
                abandoned.directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            }
        } while (FindNextFileW(search, &data));
        FindClose(search);
    }
    static bool receive(Shared &shared,
        const Parameters &p,
        std::shared_ptr<HttpResponse> &output,
        std::stop_token stop,
        const TransferProgress &progress,
        diagnostics::Failure &failure) {
        std::error_code ec;
        if (!p.file.parent_path().empty()) {
            std::filesystem::create_directories(p.file.parent_path(), ec);
        }
        if (ec) {
            return disk_failure(failure, "create_directories");
        }
        collect_abandoned(p.file);
        static std::atomic_uint64_t serial{};
        Staging stage;
        stage.resume = p.file.wstring() + L".resume";
        const std::filesystem::path candidate =
            p.file.wstring() + std::format(L".qcd-{}-{}-{}.part", GetCurrentProcessId(), GetTickCount64(), ++serial);
        if (p.resume) {
            if (!MoveFileW(stage.resume.c_str(), candidate.c_str()) &&
                !std::filesystem::create_directory(candidate, ec)) {
                return disk_failure(failure, "create staging");
            }
            stage.directory = true;
        } else {
            io::WritableFile temporary;
            if (!io::WritableFile::open(candidate, io::FileCreation::create_new, temporary, failure)) {
                return false;
            }
            if (!temporary.close(failure)) {
                stage.root = candidate;
                return false;
            }
        }
        stage.root = candidate;
        const auto part = p.resume ? stage.root / L"body.part" : stage.root;
        const auto meta = stage.root / L"state";
        bool manual_range = false;
        for (const auto &[name, value] : p.headers) {
            if (lower(name) == "range") {
                manual_range = true;
            }
        }
        Parameters head = p;
        head.file.clear();
        head.verb = "HEAD";
        head.body.clear();
        head.parallel = head.resume = false;
        std::shared_ptr<HttpResponse> probe;
        std::uint64_t total = 0;
        std::string etag;
        bool ranges = false;
        if (p.verb == "GET" && !manual_range && (p.resume || p.parallel)) {
            if (!Transfer(shared, head, probe, stop, {}, failure)) {
                return false;
            }
            etag = probe->GetHeader("ETag");
            auto encoding = probe->GetHeader("Content-Encoding");
            ranges = probe->status_code == 200 && probe->GetHeader("Accept-Ranges") == "bytes" && strong_etag(etag) &&
                number(probe->GetHeader("Content-Length"), total) && total > 0 && total <= p.limit &&
                (encoding.empty() || lower(encoding) == "identity");
        }
        std::vector<Region> regions;
        PartState state;
        if (ranges && p.resume) {
            std::string text;
            diagnostics::Failure metadata_failure;
            if (io::load_text_utf8(meta, text, metadata_failure)) {
                PartState parsed;
                constexpr serialization::JsonReadOptions options{};
                if (!glz::read<options>(parsed, text) && parsed.schema == "qcodex.http-part/1" && parsed.url == p.url &&
                    parsed.etag == etag && parsed.length == total && !parsed.regions.empty() &&
                    parsed.regions.size() <= 32) {
                    std::uint64_t next = 0;
                    for (const auto &region : parsed.regions) {
                        if (region.start != next || region.end < region.start || region.end >= total ||
                            region.received > region.end - region.start + 1) {
                            break;
                        }
                        regions.push_back(region);
                        next = region.end + 1;
                    }
                    if (next != total) {
                        regions.clear();
                    }
                }
            }
            const auto size = std::filesystem::file_size(part, ec);
            if (ec || size != total) {
                regions.clear();
            }
            ec.clear();
        }
        if (ranges && regions.empty()) {
            // Invalidate the old interval claims before replacing their data. A
            // failed new metadata commit must never resurrect claims over zeros.
            if (p.resume) {
                std::filesystem::remove(meta, ec);
            }
            if (ec) {
                return disk_failure(failure, "invalidate interval metadata");
            }
            unsigned count = p.parallel ? 4u : 1u;
            count = static_cast<unsigned>((std::min)(std::uint64_t(count), total));
            for (unsigned i = 0; i < count; ++i) {
                regions.push_back({total * i / count, total * (i + 1) / count - 1, 0});
            }
            io::WritableFile create;
            if (!io::WritableFile::open(part, io::FileCreation::create_always, create, failure) ||
                !create.close(failure)) {
                return false;
            }
            std::filesystem::resize_file(part, total, ec);
            if (ec) {
                return disk_failure(failure, "resize_file");
            }
        }
        auto persist = [&] {
            if (!p.resume) {
                return true;
            }
            state = {"qcodex.http-part/1", p.url, etag, total, regions};
            return save(meta, state, failure);
        };
        bool fallback = !ranges;
        if (ranges) {
            if (!persist()) {
                return false;
            }
            auto file = std::make_unique<io::WritableFile>();
            if (!io::WritableFile::open(
                    part, io::FileCreation::open_existing, *file, failure, io::WriteSharing::allow_readers)) {
                return false;
            }
            unsigned retries = 0;
            for (;;) {
                std::vector<std::size_t> pending;
                for (std::size_t i = 0; i < regions.size(); ++i) {
                    if (regions[i].received < regions[i].end - regions[i].start + 1) {
                        pending.push_back(i);
                    }
                }
                if (pending.empty()) {
                    break;
                }
                unsigned granted = shared.Admit(static_cast<unsigned>(pending.size()), stop, failure);
                if (!granted) {
                    return false;
                }
                struct Permit {
                    Shared &s;
                    unsigned n;
                    ~Permit() {
                        s.Release(n);
                    }
                } permit{shared, granted};
                pending.resize(granted);
                std::vector<Parameters> requests;
                std::vector<std::uint64_t> offsets;
                for (auto i : pending) {
                    auto r = regions[i];
                    auto q = p;
                    q.file.clear();
                    q.parallel = q.resume = false;
                    q.limit = r.end - r.start + 1 - r.received;
                    set_header(q, "Range", std::format("bytes={}-{}", r.start + r.received, r.end));
                    set_header(q, "If-Range", etag);
                    requests.push_back(std::move(q));
                    offsets.push_back(r.start + r.received);
                }
                std::vector<std::shared_ptr<HttpResponse>> responses;
                bool ok =
                    Exchange(shared, requests, responses, [&](std::size_t i, auto bytes, diagnostics::Failure &f) {
                    auto &r = regions[pending[i]];
                    if (!file->write_at(r.start + r.received, std::as_bytes(bytes), f, stop) ||
                        (p.resume && !file->flush(f))) {
                        return false;
                    }
                    r.received += bytes.size();
                    if (!persist()) {
                        f = failure;
                        return false;
                    }
                    if (progress) {
                        std::uint64_t sum = 0;
                        for (auto rr : regions) {
                            sum += rr.received;
                        }
                        progress(sum, total);
                    }
                    return true;
                }, [&](std::size_t i, const HttpResponse &response, diagnostics::Failure &f) {
                    auto r = regions[pending[i]];
                    auto encoding = response.GetHeader("Content-Encoding");
                    std::uint64_t length;
                    if (response.status_code != 206 || response.GetHeader("ETag") != etag ||
                        !content_range(response.GetHeader("Content-Range"), offsets[i], r.end, total) ||
                        !number(response.GetHeader("Content-Length"), length) || length != r.end - offsets[i] + 1 ||
                        (!encoding.empty() && lower(encoding) != "identity")) {
                        fallback = true;
                        f = {"http_range_fallback",
                            std::format("HTTP {} cannot satisfy the frozen byte range", response.status_code)};
                        return false;
                    }
                    return true;
                }, stop, failure);
                if (fallback) {
                    // A protocol fallback cannot hide a failed budget settlement.
                    if (failure.code != "http_range_fallback") {
                        return false;
                    }
                    break;
                }
                if (!ok) {
                    if (stop.stop_requested() || failure.code != "http_transport_failed" || retries++ >= 2) {
                        if (p.resume && !stop.stop_requested() && failure.code == "http_transport_failed") {
                            file.reset();
                            if (MoveFileW(stage.root.c_str(), stage.resume.c_str())) {
                                stage.root.clear();
                            }
                        }
                        return false;
                    }
                    for (unsigned pause = 0; pause < 10 && !stop.stop_requested(); ++pause) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(25));
                    }
                    continue; // only committed interval bytes are resumed under If-Range
                }
            }
            if (!fallback) {
                if (!file->close(failure)) {
                    return false;
                }
                file.reset();
                output = std::make_shared<HttpResponse>(*probe);
                output->status_code = 200;
            }
        }
        if (fallback) {
            // Range ignored, invalid 206/416, or no strong validator: start fresh.
            // Never append a 200 response to old interval data.
            if (p.resume) {
                std::filesystem::remove(meta, ec);
            }
            if (ec) {
                return disk_failure(failure, "invalidate interval metadata");
            }
            auto granted = shared.Admit(1, stop, failure);
            if (!granted) {
                return false;
            }
            struct Permit {
                Shared &s;
                ~Permit() {
                    s.Release(1);
                }
            } permit{shared};
            for (unsigned attempt = 0;; ++attempt) {
                io::WritableFile file;
                if (!io::WritableFile::open(part, io::FileCreation::create_always, file, failure)) {
                    return false;
                }
                auto q = p;
                q.file.clear();
                q.parallel = q.resume = false;
                std::vector<std::shared_ptr<HttpResponse>> responses;
                std::uint64_t count = 0, expected = 0;
                bool ok = Exchange(shared, {q}, responses, [&](std::size_t, auto bytes, diagnostics::Failure &f) {
                    if (!file.write_at(count, std::as_bytes(bytes), f, stop)) {
                        return false;
                    }
                    count += bytes.size();
                    if (progress) {
                        progress(count, expected);
                    }
                    return true;
                }, [&](std::size_t, const HttpResponse &response, diagnostics::Failure &) {
                    number(response.GetHeader("Content-Length"), expected);
                    return true;
                }, stop, failure);
                if (!file.flush(failure) || !file.close(failure)) {
                    return false;
                }
                if (!responses.empty()) {
                    output = responses.front();
                }
                if (ok && expected && count != expected) {
                    failure = {"http_transport_failed", "Incomplete HTTP response"};
                    ok = false;
                }
                if (ok) {
                    break;
                }
                if ((p.verb != "GET" && p.verb != "HEAD") || attempt >= 2 || stop.stop_requested() ||
                    failure.code != "http_transport_failed") {
                    return false;
                }
                for (unsigned pause = 0; pause < 10 && !stop.stop_requested(); ++pause) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                }
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!output) {
            return disk_failure(failure, "missing response");
        }
        if (output->status_code < 200 || output->status_code >= 300) {
            return true;
        }
        if (p.validate && !p.validate(part, failure, stop)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!MoveFileExW(
                part.c_str(), p.file.c_str(), MOVEFILE_WRITE_THROUGH | (p.validate ? 0 : MOVEFILE_REPLACE_EXISTING))) {
            if (!p.validate) {
                return disk_failure(failure, "MoveFileExW");
            }
            // 同一内容可能已由其他进程发布。仅在原有副本确定损坏时修复。
            diagnostics::Failure existing;
            if (!p.validate(p.file, existing, stop)) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (existing.code != "http_content_mismatch" ||
                    !MoveFileExW(part.c_str(), p.file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                    return disk_failure(failure, "publish verified file");
                }
            }
        }
        output->completed_file = p.file;
        failure = {};
        return true;
    }

    /// @brief 仅合并内容固定的 GET。每个订阅者在自身线程报告进度，最后一个取消才中断传输。
    struct Shared::Download {
        Parameters request;
        std::stop_source cancel;
        std::condition_variable changed;
        unsigned subscribers = 0;
        std::uint64_t received = 0, total = 0;
        bool done = false, ok = false;
        diagnostics::Failure failure;
        std::shared_ptr<HttpResponse> response;
    };
    bool FileTransfer(Shared &shared,
        const Parameters &p,
        std::shared_ptr<HttpResponse> &output,
        std::stop_token stop,
        const TransferProgress &progress,
        diagnostics::Failure &failure) {
        if (!p.validate || p.identity.empty() || p.verb != "GET" || !p.body.empty()) {
            return receive(shared, p, output, stop, progress, failure);
        }
        std::unique_lock lock(shared.mutex);
        auto it = std::ranges::find_if(shared.downloads, [&](const auto &item) {
            const auto &q = item->request;
            return item->subscribers && q.file == p.file && q.identity == p.identity && q.limit == p.limit &&
                q.headers == p.headers && q.url == p.url;
        });
        const bool owner = it == shared.downloads.end();
        auto job = owner ? std::make_shared<Shared::Download>() : *it;
        if (owner) {
            job->request = p;
            shared.downloads.push_back(job);
        }
        ++job->subscribers;
        lock.unlock();
        std::stop_callback cancel(stop, [&] {
            bool last;
            {
                std::lock_guard guard(shared.mutex);
                last = --job->subscribers == 0;
            }
            job->changed.notify_all();
            if (last) {
                job->cancel.request_stop();
            }
        });
        if (owner) {
            auto report = [&](std::uint64_t n, std::uint64_t total) {
                {
                    std::lock_guard guard(shared.mutex);
                    job->received = n;
                    job->total = total;
                }
                job->changed.notify_all();
                if (progress && !stop.stop_requested()) {
                    progress(n, total);
                }
            };
            try {
                job->ok = receive(shared, p, job->response, job->cancel.get_token(), report, job->failure);
            } catch (...) {
                lock.lock();
                job->done = true;
                job->failure.code = "http_transfer_aborted";
                std::erase(shared.downloads, job);
                lock.unlock();
                job->changed.notify_all();
                throw;
            }
            lock.lock();
            job->done = true;
            std::erase(shared.downloads, job);
            job->changed.notify_all();
        } else {
            lock.lock();
            std::uint64_t previous = 0;
            while (!stop.stop_requested()) {
                if (previous != job->received) {
                    previous = job->received;
                    const auto total = job->total;
                    lock.unlock();
                    if (progress) {
                        progress(previous, total);
                    }
                    lock.lock();
                } else if (job->done) {
                    break;
                } else {
                    job->changed.wait(lock);
                }
            }
        }
        lock.unlock();
        if (stop.stop_requested() && (!owner || !job->ok || !job->response || job->response->completed_file.empty())) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = job->response;
        failure = job->failure;
        return job->ok;
    }
}
