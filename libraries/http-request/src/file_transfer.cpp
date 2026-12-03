#include <qcodex/io/file_lock.hpp>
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

    bool FileTransfer(Shared &shared,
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
        const auto part = std::filesystem::path(p.file.wstring() + L".http-part");
        const auto meta = std::filesystem::path(p.file.wstring() + L".http-state");
        io::FileLock file_lock;
        if (!io::FileLock::acquire(p.file.wstring() + L".http-lock", file_lock, failure, stop)) {
            return false;
        }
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
            std::filesystem::remove(meta, ec);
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
                    if (!file->write_at(r.start + r.received, std::as_bytes(bytes), f, stop) || !file->flush(f)) {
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
            std::filesystem::remove(meta, ec);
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
        // The destination becomes visible only after every region/body is complete.
        std::filesystem::remove(meta, ec);
        if (ec) {
            return disk_failure(failure, "remove completed interval metadata");
        }
        if (!MoveFileExW(part.c_str(), p.file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return disk_failure(failure, "MoveFileExW");
        }
        output->completed_file = p.file;
        failure = {};
        return true;
    }
}
