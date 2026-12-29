#include <qcodex/application/releases.hpp>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/http/http.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/update/portable.hpp>
#include <algorithm>
#include <format>

namespace qcodex::application {
    namespace {
        constexpr std::string_view repository = "https://github.com/girlgg/QCoDex-Releases/releases";
        constexpr std::string_view api = "https://api.github.com/repos/girlgg/QCoDex-Releases/releases";

        struct Asset {
            std::string name, state, browser_download_url;
            std::optional<std::string> digest;
            std::uint64_t size = 0;
            struct glaze {
                using T = Asset;
                static constexpr auto value = glz::object("name",
                    &T::name,
                    "state",
                    &T::state,
                    "browser_download_url",
                    &T::browser_download_url,
                    "digest",
                    &T::digest,
                    "size",
                    &T::size);
            };
        };
        struct Release {
            std::string tag_name;
            bool draft = false, prerelease = false;
            std::vector<Asset> assets;
            struct glaze {
                using T = Release;
                static constexpr auto value = glz::object(
                    "tag_name", &T::tag_name, "draft", &T::draft, "prerelease", &T::prerelease, "assets", &T::assets);
            };
        };

        bool check_status(const http::ResponsePtr &response, diagnostics::Failure &failure) {
            if (response && response->status_code == 200) {
                return true;
            }
            const int status = response ? response->status_code : 0;
            const auto retry = response ? response->GetHeader("Retry-After") : "";
            const auto remaining = response ? response->GetHeader("X-RateLimit-Remaining") : "";
            const bool rate_limited = status == 429 || remaining == "0" || !retry.empty();
            failure = {"update_http",
                rate_limited ? localization::message("message.update.github_rate_limited", {status})
                             : localization::message("message.update.github_http_error", {status})};
            return false;
        }

        bool download_host(std::string_view url) {
            return url.starts_with("https://release-assets.githubusercontent.com/") ||
                url.starts_with("https://objects.githubusercontent.com/");
        }

        bool valid_digest(std::string_view value) {
            return value.size() == 71 && value.starts_with("sha256:") &&
                std::ranges::all_of(value.substr(7), [](char ch) {
                return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
            });
        }
    }

    bool newer_releases(std::string_view current,
        std::vector<ReleasePackage> &output,
        bool &missing_package,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        update::Version local;
        if (!update::parse_version(current, local)) {
            failure = {"update_version", localization::message("message.update.invalid_version")};
            return false;
        }
        std::vector<std::pair<update::Version, ReleasePackage>> candidates;
        bool missing = false;
        for (unsigned page = 1;; ++page) {
            auto request = http::HttpModule::Get().CreateRequest();
            request->SetURL(std::format("{}?per_page=100&page={}", api, page));
            request->SetHeader("Accept", "application/vnd.github+json");
            request->SetResponseSizeLimit(4 * 1024 * 1024);
            http::ResponsePtr response;
            if (!request->ProcessRequestSync(response, failure, stop) || !check_status(response, failure)) {
                return false;
            }
            std::vector<Release> releases;
            constexpr serialization::JsonReadOptions options{};
            if (glz::read<options>(releases,
                    std::string_view(
                        reinterpret_cast<const char *>(response->content.data()), response->content.size()))) {
                failure = {"update_metadata", localization::message("message.update.invalid_release_list")};
                return false;
            }
            for (const auto &release : releases) {
                update::Version ordinal;
                if (release.draft || !release.tag_name.starts_with('v') ||
                    !update::parse_version(std::string_view(release.tag_name).substr(1), ordinal) || ordinal <= local) {
                    continue;
                }
                const auto version = release.tag_name.substr(1);
                const auto filename = "QCoDex-" + version + "-windows-x64.zip";
                const auto url = std::format("{}/download/{}/{}", repository, release.tag_name, filename);
                const auto asset = std::ranges::find_if(release.assets, [&](const Asset &item) {
                    return item.name == filename && item.state == "uploaded" && item.size && item.digest &&
                        valid_digest(*item.digest) && item.browser_download_url == url;
                });
                if (asset == release.assets.end()) {
                    missing = true;
                    continue;
                }
                candidates.emplace_back(ordinal,
                    ReleasePackage{version,
                        std::format("{}/tag/{}", repository, release.tag_name),
                        url,
                        asset->digest->substr(7),
                        asset->size,
                        release.prerelease});
            }
            if (response->GetHeader("Link").find("rel=\"next\"") == std::string::npos) {
                break;
            }
        }
        std::ranges::sort(candidates, std::greater{}, &decltype(candidates)::value_type::first);
        output.clear();
        for (auto &entry : candidates) {
            output.push_back(std::move(entry.second));
        }
        missing_package = missing;
        return true;
    }

    bool match_release_archive(const std::filesystem::path &path,
        const std::vector<ReleasePackage> &releases,
        ReleasePackage &selected,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        io::ReadOnlyFile file;
        if (!io::ReadOnlyFile::open(path, file, failure)) {
            return false;
        }
        const auto size = file.opened_observation().size;
        if (std::ranges::find(releases, size, &ReleasePackage::size) != releases.end()) {
            std::string digest;
            if (!crypto::sha256_file(file, digest, failure, stop)) {
                return false;
            }
            const auto match = std::ranges::find_if(releases, [&](const ReleasePackage &release) {
                return release.size == size && release.sha256 == digest;
            });
            if (match != releases.end()) {
                selected = *match;
                return true;
            }
        }
        failure = {"update_digest", localization::message("message.update.unmatched_archive")};
        return false;
    }

    bool download_release(const ReleasePackage &release,
        const std::filesystem::path &destination,
        const std::function<void(std::uint64_t, std::uint64_t)> &progress,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::error_code error;
        if (std::filesystem::file_size(destination, error) == release.size && !error) {
            io::ReadOnlyFile cached;
            std::string digest;
            if (!io::ReadOnlyFile::open(destination, cached, failure) ||
                !crypto::sha256_file(cached, digest, failure, stop)) {
                return false;
            }
            if (digest == release.sha256) {
                return true;
            }
        }
        auto resolve = http::HttpModule::Get().CreateRequest();
        resolve->SetURL(release.download_url);
        resolve->SetResponseSizeLimit(64 * 1024);
        http::ResponsePtr redirect;
        if (!resolve->ProcessRequestSync(redirect, failure, stop)) {
            return false;
        }
        auto url = redirect->GetHeader("Location");
        if (redirect->status_code < 300 || redirect->status_code >= 400 || !download_host(url)) {
            failure = {"update_redirect",
                localization::message("message.update.invalid_download_address", {redirect->status_code})};
            return false;
        }
        auto request = http::HttpModule::Get().CreateRequest();
        request->SetURL(std::move(url));
        request->SetResponseSizeLimit(release.size);
        request->SetResponseFile(destination);
        request->SetFileValidation(release.sha256,
            [expected = release.sha256, length = release.size](
                const auto &path, diagnostics::Failure &failure, std::stop_token stop) {
            io::ReadOnlyFile input;
            std::string digest;
            if (!io::ReadOnlyFile::open(path, input, failure) || !crypto::sha256_file(input, digest, failure, stop) ||
                !input.verify(failure)) {
                return false;
            }
            if (input.opened_observation().size != length || digest != expected) {
                failure = {"http_content_mismatch", "Release archive size or SHA-256 differs from metadata"};
                return false;
            }
            return true;
        });
        request->SetResumeEnabled(true);
        request->SetParallelTransferEnabled(true);
        if (progress) {
            request->OnRequestProgress().BindLambda(
                [progress](http::RequestPtr, std::uint64_t received, std::uint64_t total) {
                progress(received, total);
            });
        }
        http::ResponsePtr response;
        return request->ProcessRequestSync(response, failure, stop) && check_status(response, failure);
    }
}
