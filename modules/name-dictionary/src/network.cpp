#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/http/http.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/serialization/json.hpp>
#include "input.hpp"
#include "files.hpp"
#include "remote.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <thread>
#include <charconv>
#include <map>
#include <set>
#include <iomanip>
#include <sstream>
#include <qcodex/diagnostics/log.hpp>

namespace qcodex::names::detail::metadata {
    /// @brief GitHub 错误正文只提取可呈现的消息，忽略其他服务字段。
    struct ErrorMessage {
        std::string message;
    };
    struct Repository {
        glz::raw_json default_branch;
    };
    struct Commit {
        std::string sha;
    };
    /// @brief GitHub 树条目；仅选中的 CSV blob 才要求 sha 和 size 的业务类型。
    struct Entry {
        std::string path, type;
        glz::raw_json sha, size;
    };
    struct Tree {
        bool truncated = false;
        std::vector<Entry> tree;
    };
    struct ReleaseAsset {
        std::string name, state;
        std::optional<std::string> digest;
        std::uint64_t id = 0, size = 0;
        struct glaze {
            using T = ReleaseAsset;
            static constexpr auto value = glz::object("id", &T::id, "name", &T::name, "state", &T::state,
                "size", &T::size, "digest", &T::digest);
            static constexpr bool requires_key(std::string_view key, bool) {
                return key != "digest";
            }
        };
    };
    struct Release {
        std::string tag_name;
        std::vector<ReleaseAsset> assets;
    };
    struct GitObject {
        std::string type, sha;
    };
    struct GitReference {
        GitObject object;
    };
}
template<> struct glz::meta<qcodex::names::detail::metadata::Repository> {
    using T = qcodex::names::detail::metadata::Repository;
    static constexpr auto value = glz::object("default_branch", &T::default_branch);
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
template<> struct glz::meta<qcodex::names::detail::metadata::Entry> {
    using T = qcodex::names::detail::metadata::Entry;
    static constexpr auto value = glz::object("path", &T::path, "type", &T::type, "sha", &T::sha, "size", &T::size);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "path" || key == "type";
    }
};
namespace qcodex::names {
    namespace {
        using detail::Blob;
        /// @brief 按服务域名记录限流冷却；不阻塞线程，不自动切换代理或重试权限错误。
        std::mutex cooldown_mutex;
        std::map<std::string, std::chrono::system_clock::time_point> cooldowns;
        std::string service_host(std::string_view url) {
            const auto begin = url.find("://");
            const auto host = url.substr(begin == std::string_view::npos ? 0 : begin + 3);
            return std::string(host.substr(0, host.find('/')));
        }
        std::int64_t integer_header(std::string_view text) {
            std::int64_t value = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
            return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && value > 0 ? value : 0;
        }
        std::string retry_time(std::chrono::system_clock::time_point until) {
            return std::format("{:%Y-%m-%d %H:%M:%S} UTC", std::chrono::floor<std::chrono::seconds>(until));
        }
        bool admitted(const std::string &url, diagnostics::Failure &failure) {
            const auto host = service_host(url);
            const std::lock_guard lock(cooldown_mutex);
            const auto found = cooldowns.find(host);
            if (found != cooldowns.end() && found->second > std::chrono::system_clock::now()) {
                failure = {"github_rate_limited", host + "：限流冷却中，请于 " + retry_time(found->second) + " 后重试"};
                return false;
            }
            return true;
        }
        bool github_failure(const std::string &url, const http::ResponsePtr &response, diagnostics::Failure &failure) {
            if (!response || response->status_code == 200) {
                return false;
            }
            const auto host = service_host(url);
            std::string message;
            if (!response->content.empty()) {
                detail::metadata::ErrorMessage document;
                const std::string_view body(
                    reinterpret_cast<const char *>(response->content.data()), response->content.size());
                constexpr serialization::JsonReadOptions options{};
                if (!glz::read<options>(document, body)) {
                    message = document.message.substr(0, 512);
                    std::replace_if(message.begin(), message.end(), [](unsigned char c) {
                        return c < 32;
                    }, ' ');
                }
            }
            const auto retry_after = response->GetHeader("Retry-After");
            const auto remaining = response->GetHeader("X-RateLimit-Remaining");
            const auto reset = response->GetHeader("X-RateLimit-Reset");
            const bool rate_limited = response->status_code == 429 ||
                (response->status_code == 403 &&
                    (!retry_after.empty() || remaining == "0" || message.find("rate limit") != std::string::npos ||
                        message.find("secondary rate") != std::string::npos));
            std::string detail;
            std::string code = "github_http_error";
            if (rate_limited) {
                const auto now = std::chrono::system_clock::now();
                auto until = now + std::chrono::seconds(60);
                if (const auto seconds = integer_header(retry_after)) {
                    until = now + std::chrono::seconds(std::min<std::int64_t>(seconds, 86400 * 365));
                } else if (!retry_after.empty()) {
                    std::tm date{};
                    std::istringstream input(retry_after);
                    input.imbue(std::locale::classic());
                    input >> std::get_time(&date, "%a, %d %b %Y %H:%M:%S GMT");
                    if (!input.fail()) {
                        const auto timestamp = _mkgmtime(&date);
                        if (timestamp > 0) {
                            until = std::max(until, std::chrono::system_clock::from_time_t(timestamp));
                        }
                    }
                }
                if (remaining == "0") {
                    if (const auto seconds = integer_header(reset)) {
                        until = std::max(until, std::chrono::system_clock::time_point(std::chrono::seconds(seconds)));
                    }
                }
                {
                    const std::lock_guard lock(cooldown_mutex);
                    cooldowns[host] = std::max(cooldowns[host], until);
                    until = cooldowns[host];
                }
                code = "github_rate_limited";
                detail = "限流；请于 " + retry_time(until) + " 后重试";
            } else if (response->status_code == 401 || response->status_code == 403) {
                detail = "访问被拒绝，请检查访问权限或服务策略；不会自动重试或切换代理";
            } else if (response->status_code == 407) {
                detail = "代理要求身份验证，请检查代理配置";
            } else if (response->status_code == 404) {
                detail = "资源不存在或不可访问，请检查仓库、分支及权限";
            } else {
                detail = "服务返回错误，未获得可用内容";
            }
            if (!message.empty()) {
                detail += "；" + message;
            }
            for (const auto &name : {"Retry-After", "X-RateLimit-Remaining", "X-RateLimit-Reset"}) {
                auto value = response->GetHeader(name).substr(0, 128);
                std::replace_if(value.begin(), value.end(), [](unsigned char c) {
                    return c < 32;
                }, ' ');
                if (!value.empty()) {
                    detail += std::format("; {}={}", name, value);
                }
            }
            failure = {code, std::format("{} HTTP {}：{}", host, response->status_code, detail)};
            QCODEX_LOG_WARNING(
                "Names.Network", failure, "service={} stage=response status={}", host, response->status_code);
            return true;
        }
        template<class T>
        bool get_json(const std::string &url,
            T &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            int *status = nullptr) {
            if (!admitted(url, operation_failure)) {
                return false;
            }
            diagnostics::Failure bytes_failure;
            auto request = http::HttpModule::Get().CreateRequest();
            request->SetURL(url);
            request->SetHeader("Accept", "application/vnd.github+json");
            request->SetResponseSizeLimit(8 * 1024 * 1024);
            http::ResponsePtr response;
            const bool bytes_input = request->ProcessRequestSync(response, bytes_failure, cancel);
            if (status && response) {
                *status = response->status_code;
            }
            if (!bytes_input) {
                operation_failure = bytes_failure;
                if (!github_failure(url, response, operation_failure)) {
                    operation_failure.message += " [service=" + service_host(url) + "]";
                }
                return false;
            }
            if (github_failure(url, response, operation_failure)) {
                return false;
            }
            const auto &bytes = response->content;
            T decoded_value;
            const auto input = std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            constexpr serialization::JsonReadOptions options{};
            if (const auto error = glz::read<options>(decoded_value, input)) {
                operation_failure = {"name_sync_metadata", url + ": " + glz::format_error(error, input)};
                return false;
            }
            operation_output = std::move(decoded_value);
            return true;
        }

        std::string url_segment(std::string_view segment) {
            std::string result;
            for (const unsigned char byte : segment) {
                if ((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                    (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.' || byte == '~') {
                    result.push_back(static_cast<char>(byte));
                } else {
                    result += std::format("%{:02X}", byte);
                }
            }
            return result;
        }

        bool release_target(const std::string &repository,
            SyncTarget &target,
            std::uint64_t &size,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr auto unavailable = "name_release_unavailable";
            const auto api = "https://api.github.com/repos/" + repository;
            detail::metadata::Release release;
            int status = 0;
            if (!get_json(api + "/releases/latest", release, failure, stop, &status)) {
                if (status == 404) {
                    failure = {unavailable, "No published GitHub Release was found"};
                }
                return false;
            }
            const auto asset = std::ranges::find(release.assets, "hash_pkg.zip", &detail::metadata::ReleaseAsset::name);
            if (asset == release.assets.end() || asset->state != "uploaded" || !asset->id || !asset->size ||
                asset->size > 256ull * 1024 * 1024 || !asset->digest || !asset->digest->starts_with("sha256:") ||
                asset->digest->size() != 71 || !std::ranges::all_of(std::string_view(*asset->digest).substr(7), [](char c) {
                    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
                })) {
                failure = {unavailable, "Release has no verifiable hash_pkg.zip"};
                return false;
            }
            if (release.tag_name.empty() || release.tag_name.size() > 255 || release.tag_name.find(':') != std::string::npos) {
                failure = {unavailable, "Release does not identify a usable Git tag"};
                return false;
            }
            detail::metadata::GitReference reference;
            if (!get_json(api + "/git/ref/tags/" + url_segment(release.tag_name), reference, failure, stop, &status)) {
                if (status == 404) {
                    failure = {unavailable, "Release tag was not found"};
                }
                return false;
            }
            for (unsigned depth = 0; depth < 8 && reference.object.type == "tag"; ++depth) {
                if (!detail::is_sha(reference.object.sha)) {
                    break;
                }
                const auto url = api + "/git/tags/" + reference.object.sha;
                if (!get_json(url, reference, failure, stop)) {
                    return false;
                }
            }
            if (reference.object.type != "commit" || !detail::is_sha(reference.object.sha)) {
                failure = {unavailable, "Release tag does not resolve to a Git commit"};
                return false;
            }
            target.commit = std::move(reference.object.sha);
            target.tag = std::move(release.tag_name);
            target.digest = asset->digest->substr(7);
            target.asset_id = asset->id;
            size = asset->size;
            return true;
        }

        bool download_release(const std::filesystem::path &cache,
            const SyncTarget &target,
            std::uint64_t size,
            io::ReadOnlyFile &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const ProgressSink &progress) {
            const auto cached_path = cache / (target.digest + ".zip");
            bool present = false;
            if (!detail::exists(cached_path, present, failure)) {
                return false;
            }
            if (present) {
                io::ReadOnlyFile cached;
                std::string digest;
                if (!io::ReadOnlyFile::open(cached_path, cached, failure) ||
                    !crypto::sha256_file(cached, digest, failure, stop)) {
                    return false;
                }
                if (cached.opened_observation().size == size && digest == target.digest && cached.verify(failure)) {
                    output = std::move(cached);
                    return true;
                }
            }
            const auto url = "https://github.com/" + target.current.source.repository + "/releases/download/" +
                url_segment(target.tag) + "/hash_pkg.zip";
            if (!admitted(url, failure)) {
                return false;
            }
            auto resolve = http::HttpModule::Get().CreateRequest();
            resolve->SetURL(url);
            resolve->SetResponseSizeLimit(64 * 1024);
            http::ResponsePtr redirect;
            if (!resolve->ProcessRequestSync(redirect, failure, stop)) {
                github_failure(url, redirect, failure);
                return false;
            }
            const auto location = redirect->GetHeader("Location");
            if (redirect->status_code == 404) {
                failure = {"name_release_unavailable", "Release CDB archive is no longer available"};
                return false;
            }
            if (redirect->status_code < 300 || redirect->status_code >= 400) {
                if (!github_failure(url, redirect, failure)) {
                    failure = {"name_release_unavailable", "Release did not provide a download redirect"};
                }
                return false;
            }
            if (!location.starts_with("https://release-assets.githubusercontent.com/") &&
                !location.starts_with("https://objects.githubusercontent.com/")) {
                failure = {"name_release_unavailable", "Release package download address is unavailable"};
                return false;
            }
            auto request = http::HttpModule::Get().CreateRequest();
            request->SetURL(location);
            request->SetResponseSizeLimit(size);
            request->SetResponseFile(cached_path);
            request->SetFileValidation(target.digest,
                [expected = target.digest, length = size](
                    const auto &path, diagnostics::Failure &failure, std::stop_token stop) {
                io::ReadOnlyFile input;
                std::string digest;
                if (!io::ReadOnlyFile::open(path, input, failure) ||
                    !crypto::sha256_file(input, digest, failure, stop) || !input.verify(failure)) {
                    return false;
                }
                if (input.opened_observation().size != length || digest != expected) {
                    failure = {"http_content_mismatch", "Release archive size or SHA-256 differs from metadata"};
                    return false;
                }
                return true;
            });
            request->SetParallelTransferEnabled(true);
            if (progress) {
                request->OnRequestProgress().BindLambda([progress](http::RequestPtr, std::uint64_t done, std::uint64_t total) {
                    progress({"download_release", "hash_pkg.zip", done, total});
                });
            }
            http::ResponsePtr response;
            if (!request->ProcessRequestSync(response, failure, stop) || github_failure(location, response, failure)) {
                return false;
            }
            io::ReadOnlyFile archive;
            if (!io::ReadOnlyFile::open(response->completed_file, archive, failure)) {
                return false;
            }
            output = std::move(archive);
            return true;
        }
        bool download(const std::filesystem::path &cache,
            const Source &source,
            std::string_view commit,
            const Blob &blob,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            const auto path = cache / (blob.sha + ".csv");
            bool present;
            if (!detail::exists(path, present, operation_failure)) {
                return false;
            }
            if (present) {
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                    return false;
                }
                if (file.opened_observation().size == blob.size) {
                    std::string hash;
                    if (!detail::fingerprint(file, hash, operation_failure, cancel)) {
                        return false;
                    }
                    if (hash == blob.sha) {
                        operation_output = std::move(path);
                        return true;
                    }
                }
            }
            const auto url =
                "https://raw.githubusercontent.com/" + source.repository + "/" + std::string(commit) + "/" + blob.path;
            if (!admitted(url, operation_failure)) {
                return false;
            }
            diagnostics::Failure bytes_failure;
            auto request = http::HttpModule::Get().CreateRequest();
            request->SetURL(url);
            request->SetResponseSizeLimit((std::max)(blob.size, std::size_t(1)));
            request->SetResponseFile(path);
            request->SetFileValidation(blob.sha,
                [size = blob.size, expected = blob.sha](
                    const auto &file, diagnostics::Failure &failure, std::stop_token stop) {
                io::ReadOnlyFile input;
                std::string hash;
                if (!io::ReadOnlyFile::open(file, input, failure) || !detail::fingerprint(input, hash, failure, stop) ||
                    !input.verify(failure)) {
                    return false;
                }
                if (input.opened_observation().size != size || hash != expected) {
                    failure = {"http_content_mismatch", "CSV size or Git blob identity differs from pinned commit"};
                    return false;
                }
                return true;
            });
            request->SetParallelTransferEnabled(true);
            http::Timeouts timeouts;
            timeouts.read = std::chrono::seconds(600);
            request->SetTimeouts(timeouts);
            http::ResponsePtr response;
            if (!request->ProcessRequestSync(response, bytes_failure, cancel)) {
                operation_failure = bytes_failure;
                if (!github_failure(url, response, operation_failure)) {
                    operation_failure.message += " [service=" + service_host(url) + "]";
                }
                return false;
            }
            if (github_failure(url, response, operation_failure)) {
                return false;
            }
            operation_output = std::move(path);
            return true;
        }
    } // namespace
    bool detail::resolve_source(
        Source source, Source &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel) {
        metadata::Repository repository;
        if (!get_json("https://api.github.com/repos/" + source.repository, repository, operation_failure, cancel)) {
            return false;
        }
        if (source.branch.empty()) {
            std::string branch;
            if (const auto error = glz::read_json(branch, repository.default_branch.str)) {
                operation_failure = {"name_sync_metadata",
                    "Invalid GitHub default_branch: " + glz::format_error(error, repository.default_branch.str)};
                return false;
            }
            source.branch = std::move(branch);
        }
        if (!validate_source(source, operation_failure)) {
            return false;
        }

        operation_output = std::move(source);
        return true;
    }
    bool detail::remote_tree(const Source &source,
        detail::RemoteTree &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (!validate_source(source, operation_failure)) {
            return false;
        }

        std::string branch;
        for (char c : source.branch) {
            branch += c == '/' ? "%2F" : std::string(1, c);
        }
        const auto base = "https://api.github.com/repos/" + source.repository;
        metadata::Commit commit_document;
        if (!get_json(base + "/commits/" + branch, commit_document, operation_failure, cancel)) {
            return false;
        }
        RemoteTree result;
        result.commit = std::move(commit_document.sha);
        if (!is_sha(result.commit)) {
            operation_failure = diagnostics::Failure{
                "name_sync_metadata", localization::message("message.network.github_returned_an_invalid_commit")};
            return false;
        }
        metadata::Tree tree;
        if (!get_json(base + "/git/trees/" + result.commit + "?recursive=1", tree, operation_failure, cancel)) {
            return false;
        }
        if (tree.truncated) {
            operation_failure = diagnostics::Failure{
                "name_sync_metadata", localization::message("message.network.github_tree_is_truncated")};
            return false;
        }
        std::uint64_t total = 0;
        for (const auto &item : tree.tree) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (item.type != "blob" || !item.path.starts_with("csv/") || !item.path.ends_with(".csv")) {
                continue;
            }
            std::string sha;
            if (const auto error = glz::read_json(sha, item.sha.str)) {
                operation_failure = {
                    "name_sync_metadata", item.path + ".sha: " + glz::format_error(error, item.sha.str)};
                return false;
            }
            std::size_t size = 0;
            if (!item.size.str.empty()) {
                glz::context context;
                if (!serialization::read_integer(glz::raw_json_view{item.size.str}, size, context)) {
                    operation_failure = {"name_sync_metadata", "Invalid GitHub blob size: " + item.path};
                    return false;
                }
            }
            Blob blob{item.path, std::move(sha), size};
            if (result.files.size() >= 1024 || !is_sha(blob.sha) || blob.size > 256ull * 1024 * 1024 ||
                total + blob.size > 2ull * 1024 * 1024 * 1024) {
                operation_failure = diagnostics::Failure{"name_dictionary_limit",
                    localization::message("message.network.github_vocabulary_exceeds_the_original_file_count_limits")};
                return false;
            }
            total += blob.size;
            result.files.push_back(std::move(blob));
        }
        if (result.files.empty()) {
            operation_failure = diagnostics::Failure{
                "name_sync_metadata", localization::message("message.network.repository_contains_no_csv_vocabulary")};
            return false;
        }
        std::ranges::sort(result.files, {}, &Blob::path);
        operation_output = std::move(result);
        return true;
    }
    ImportReport DictionaryService::sync(
        std::stop_token cancel, const ProgressSink &progress, const SyncOptions &options) const {
        ImportReport settlement;
        diagnostics::Failure prepare_failure;
        const auto prepare = [&]() -> bool {
            database::DictionarySource source;
            if (!selected(source, prepare_failure, cancel)) {
                return false;
            }
            if (progress) {
                progress({"check", {}, 0, 0});
            }
            SyncTarget target{{source.source, source.generation, source.id}};
            const auto check_approval = [&]() {
                if (options.approval && options.approval->target != target) {
                    prepare_failure = {"name_source_changed", "The dictionary or sync target changed before confirmation"};
                    return false;
                }
                return true;
            };
            const auto *review = options.review_choices && !options.approval ? &target : nullptr;
            if (options.mode == SyncMode::release_cdb) {
                std::uint64_t size = 0;
                if (!detail::validate_source(source.source, prepare_failure) ||
                    !release_target(source.source.repository, target, size, prepare_failure, cancel) || !check_approval()) {
                    return false;
                }
                const auto cache = root / std::to_string(source.id) / L"downloads";
                io::ReadOnlyFile archive;
                if (!detail::prepare_directory(cache, prepare_failure) ||
                    !download_release(cache, target, size, archive, prepare_failure, cancel, progress)) {
                    return false;
                }
                std::vector<compression::ZipEntry> entries;
                if (!compression::read_zip_directory(archive, entries, prepare_failure, cancel)) {
                    return false;
                }
                auto file = std::make_shared<const io::ReadOnlyFile>(std::move(archive));
                const auto blob = std::format("github-release-cdb/1:{}:{}:{}", target.tag, target.asset_id, target.digest);
                std::vector<Input> inputs;
                std::vector<std::string> unknown;
                std::set<std::string> seen;
                std::uint64_t total = 0;
                for (const auto &entry : entries) {
                    if (!entry.name.ends_with(".cdb") || entry.name.find_first_of("/\\") != std::string::npos) {
                        continue;
                    }
                    const auto path = "csv/" + entry.name.substr(0, entry.name.size() - 3) + "csv";
                    const auto first = inputs.size();
                    for (const auto &spec : files) {
                        if (spec.path == path) {
                            inputs.push_back({spec, file->path(), blob, file, true, entry});
                        }
                    }
                    if (inputs.size() == first) {
                        unknown.push_back(entry.name);
                        continue;
                    }
                    total += entry.size;
                    if (!seen.insert(entry.name).second || entry.compressed_size > 256u * 1024 * 1024 ||
                        entry.size > 256u * 1024 * 1024 || total > 2ull * 1024 * 1024 * 1024) {
                        prepare_failure = {"invalid_name_release", "Release contains duplicate or oversized CDB files"};
                        return false;
                    }
                }
                if (inputs.empty()) {
                    prepare_failure = {"name_release_unavailable", "Release has no configured CDB vocabulary"};
                    return false;
                }
                settlement = merge(source, std::move(inputs), target.commit, std::move(unknown), cancel, progress, {}, review);
                if (!settlement.failure && !settlement.review) {
                    settlement.status.release_tag = target.tag;
                }
                return true;
            }
            detail::RemoteTree remote;
            if (!detail::remote_tree(source.source, remote, prepare_failure, cancel)) {
                return false;
            }
            target.commit = remote.commit;
            if (!check_approval()) {
                return false;
            }
            std::vector<Input> inputs;
            std::vector<std::string> unknown;
            std::vector<const detail::Blob *> configured_blobs;
            for (const auto &blob : remote.files) {
                const auto first = inputs.size();
                for (const auto &configured : files) {
                    if (configured.path == blob.path) {
                        inputs.push_back({configured, {}, blob.sha});
                    }
                }
                if (inputs.size() == first) {
                    unknown.push_back(blob.path);
                } else {
                    configured_blobs.push_back(&blob);
                }
            }
            if (inputs.empty()) {
                prepare_failure = diagnostics::Failure{"name_sync_metadata", "Repository has no configured vocabulary"};
                return false;
            }
            const auto prepare_inputs = [&](std::vector<Input> &configured, diagnostics::Failure &failure) -> bool {
                std::erase_if(configured_blobs, [&](const auto *blob) {
                    return std::ranges::none_of(configured, [&](const auto &input) {
                        return input.spec.path == blob->path;
                    });
                });
                if (progress) {
                    progress({"download", {}, 0, configured_blobs.size()});
                }
                const auto cache = root / std::to_string(source.id) / L"downloads";
                if (!detail::prepare_directory(cache, failure)) {
                    return false;
                }
                std::uint64_t completed = 0;
                for (const auto *blob : configured_blobs) {
                    std::filesystem::path path;
                    if (!download(cache, source.source, remote.commit, *blob, path, failure, cancel)) {
                        return false;
                    }
                    for (auto &input : configured) {
                        if (input.spec.path == blob->path) {
                            input.path = path;
                        }
                    }
                    if (progress) {
                        progress({"download", blob->path, ++completed, configured_blobs.size()});
                    }
                }
                return true;
            };
            settlement =
                merge(source, std::move(inputs), remote.commit, std::move(unknown), cancel, progress, prepare_inputs, review);
            return true;
        };
        if (!prepare()) {
            settlement.failure = std::move(prepare_failure);
        }
        return settlement;
    }
} // namespace qcodex::names
