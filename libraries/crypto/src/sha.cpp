#include <qcodex/crypto/sha1.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdio>

namespace qcodex::crypto {
    namespace {
        std::string status_hex(int status) {
            char text[11];
            std::snprintf(text, sizeof(text), "0x%08X", static_cast<unsigned int>(status));
            return text;
        }

        class NtStatusCategory final : public std::error_category {
        public:
            const char *name() const noexcept override {
                return "NTSTATUS";
            }
            std::string message(int value) const override {
                return status_hex(value);
            }
        };
        const NtStatusCategory ntstatus_category;

        bool check(NTSTATUS status, bool sha1, const char *api, diagnostics::Failure &failure) {
            if (status >= 0) {
                return true;
            }
            failure = {sha1 ? "sha1_failed" : "sha256_failed",
                localization::message(sha1 ? "message.sha1.windows_sha_1_provider_failed"
                                           : "message.sha256.windows_sha_256_provider_failed",
                    {std::string(api) + ": NTSTATUS " + status_hex(status)}),
                diagnostics::FailureKind::error,
                {static_cast<int>(status), ntstatus_category}};
            return false;
        }

        std::string hex_digest(std::span<const UCHAR> bytes) {
            constexpr char hex[] = "0123456789abcdef";
            std::string output;
            output.reserve(bytes.size() * 2);
            for (const auto byte : bytes) {
                output += hex[byte >> 4];
                output += hex[byte & 15];
            }
            return output;
        }
    }

    namespace detail {
        // Windows 10+ pseudo-handles are borrowed and must not be closed.
        // CNG owns the object buffer (nullptr/0); DestroyHash releases it.
        class CngHash final {
        public:
            explicit CngHash(bool sha1) : sha1(sha1) {}
            ~CngHash() {
                if (hash) {
                    BCryptDestroyHash(hash);
                }
            }
            CngHash(const CngHash &) = delete;
            CngHash &operator=(const CngHash &) = delete;

            bool open(diagnostics::Failure &failure) {
                return check(
                    BCryptCreateHash(
                        sha1 ? BCRYPT_SHA1_ALG_HANDLE : BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0),
                    sha1,
                    "BCryptCreateHash",
                    failure);
            }
            bool append(std::span<const std::byte> bytes, diagnostics::Failure &failure, std::stop_token cancel) {
                require_active();
                while (!bytes.empty()) {
                    if (cancelled(cancel, failure)) {
                        return false;
                    }
                    const auto count = (std::min)(bytes.size(), std::size_t{65536});
                    if (!check(BCryptHashData(hash,
                                   reinterpret_cast<PUCHAR>(const_cast<std::byte *>(bytes.data())),
                                   static_cast<ULONG>(count),
                                   0),
                            sha1,
                            "BCryptHashData",
                            failure)) {
                        active = false;
                        return false;
                    }
                    bytes = bytes.subspan(count);
                }
                return !cancelled(cancel, failure);
            }
            bool finish(std::string &output, diagnostics::Failure &failure, std::stop_token cancel) {
                require_active();
                if (cancelled(cancel, failure)) {
                    return false;
                }
                // Non-reusable CNG hashes cannot be used after FinishHash is called.
                active = false;
                std::array<UCHAR, 32> digest{};
                const auto size = sha1 ? 20ul : 32ul;
                if (!check(BCryptFinishHash(hash, digest.data(), size, 0), sha1, "BCryptFinishHash", failure)) {
                    return false;
                }
                if (cancelled(cancel, failure)) {
                    return false;
                }
                output = hex_digest(std::span(digest).first(size));
                return true;
            }

        private:
            void require_active() const {
                if (!active || !hash) {
                    diagnostics::fatal("Hash requires successful open after finish, cancellation or failure");
                }
            }
            bool cancelled(std::stop_token cancel, diagnostics::Failure &failure) {
                if (!cancel.stop_requested()) {
                    return false;
                }
                active = false;
                failure = diagnostics::cancellation_failure();
                return true;
            }
            BCRYPT_HASH_HANDLE hash = nullptr;
            bool sha1;
            bool active = true;
        };

        CngHash &require_hash(const std::unique_ptr<CngHash> &hash) {
            if (!hash) {
                diagnostics::fatal("Hash requires successful open before use (including after move)");
            }
            return *hash;
        }
    }

    Sha1::Sha1() = default;
    Sha1::Sha1(Sha1 &&) noexcept = default;
    Sha1 &Sha1::operator=(Sha1 &&) noexcept = default;
    Sha1::~Sha1() = default;
    bool Sha1::open(Sha1 &output, diagnostics::Failure &failure) {
        auto state = std::make_unique<detail::CngHash>(true);
        if (!state->open(failure)) {
            return false;
        }
        output.impl = std::move(state);
        return true;
    }
    bool Sha1::append(std::span<const std::byte> bytes, diagnostics::Failure &failure, std::stop_token cancel) {
        return detail::require_hash(impl).append(bytes, failure, cancel);
    }
    bool Sha1::finish(std::string &output, diagnostics::Failure &failure, std::stop_token cancel) {
        return detail::require_hash(impl).finish(output, failure, cancel);
    }

    Sha256::Sha256() = default;
    Sha256::Sha256(Sha256 &&) noexcept = default;
    Sha256 &Sha256::operator=(Sha256 &&) noexcept = default;
    Sha256::~Sha256() = default;
    bool Sha256::open(Sha256 &output, diagnostics::Failure &failure) {
        auto state = std::make_unique<detail::CngHash>(false);
        if (!state->open(failure)) {
            return false;
        }
        output.impl = std::move(state);
        return true;
    }
    bool Sha256::append(std::span<const std::byte> bytes, diagnostics::Failure &failure, std::stop_token cancel) {
        return detail::require_hash(impl).append(bytes, failure, cancel);
    }
    bool Sha256::finish(std::string &output, diagnostics::Failure &failure, std::stop_token cancel) {
        return detail::require_hash(impl).finish(output, failure, cancel);
    }

    bool sha256(
        std::span<const std::byte> bytes, std::string &output, diagnostics::Failure &failure, std::stop_token cancel) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (bytes.size() <= 65536) {
            std::array<UCHAR, 32> digest{};
            if (!check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,
                           nullptr,
                           0,
                           reinterpret_cast<PUCHAR>(const_cast<std::byte *>(bytes.data())),
                           static_cast<ULONG>(bytes.size()),
                           digest.data(),
                           static_cast<ULONG>(digest.size())),
                    false,
                    "BCryptHash",
                    failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            output = hex_digest(digest);
            return true;
        }
        Sha256 hash;
        return Sha256::open(hash, failure) && hash.append(bytes, failure, cancel) &&
            hash.finish(output, failure, cancel);
    }
} // namespace qcodex::crypto
