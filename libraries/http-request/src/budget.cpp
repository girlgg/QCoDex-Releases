#include <qcodex/io/file_lock.hpp>
#include "internal.hpp"
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <format>

namespace qcodex::http::detail::storage {
    /// @brief 持久下载账本；未知扩展按原始 JSON 保留，不参与预算计算。
    struct Budget {
        std::string schema = "qcodex.download-budget/1";
        std::uint64_t limit_bytes = 20ull << 30, received_bytes = 0;
        std::map<std::string, std::uint64_t, std::less<>> reservations;
        std::map<std::string, glz::raw_json, std::less<>> extra;
    };
    struct Attempt {
        std::string url;
        std::uint64_t received_bytes;
        bool success;
    };
}
template<> struct glz::meta<qcodex::http::detail::storage::Budget> {
    using T = qcodex::http::detail::storage::Budget;
    static constexpr auto read_reservations =
        [](T &document, const std::map<std::string, glz::raw_json_view, std::less<>> &tokens, glz::context &context) {
        std::map<std::string, std::uint64_t, std::less<>> reservations;
        for (const auto &[id, token] : tokens) {
            std::uint64_t amount;
            if (!qcodex::serialization::read_integer(token, amount, context)) {
                return;
            }
            reservations.emplace(id, amount);
        }
        document.reservations = std::move(reservations);
    };
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "limit_bytes",
        qcodex::serialization::IntegerField<&T::limit_bytes>::value,
        "received_bytes",
        qcodex::serialization::IntegerField<&T::received_bytes>::value,
        "reservations",
        glz::custom<read_reservations, &T::reservations>);
    static constexpr auto unknown_read = &T::extra;
    static constexpr auto unknown_write = &T::extra;
};
namespace qcodex::http::detail {

    namespace {
        using storage::Budget;

        bool load_budget(
            const std::filesystem::path &path, Budget &operation_output, diagnostics::Failure &operation_failure) {
            std::filesystem::file_status status;
            if (!io::query_status(path, status, operation_failure)) {
                return false;
            }
            if (!std::filesystem::exists(status)) {
                operation_output = Budget{};
                return true;
            }
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            if (file.opened_observation().size > 4 * 1024 * 1024) {
                operation_failure = diagnostics::Failure{
                    "invalid_download_budget", localization::message("message.service.download_ledger_is_too_large")};
                return false;
            }
            std::vector<std::byte> bytes;
            if (!file.read_bytes(
                    0, static_cast<std::size_t>(file.opened_observation().size), bytes, operation_failure)) {
                return false;
            }
            Budget result;
            const auto input = std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            constexpr serialization::JsonReadOptions options{};
            if (const auto error = glz::read<options>(result, input)) {
                operation_failure = {"invalid_download_budget", glz::format_error(error, input)};
                return false;
            }
            if (result.schema != "qcodex.download-budget/1") {
                operation_failure = {
                    "invalid_download_budget", localization::message("message.service.unknown_download_ledger")};
                return false;
            }
            if (!file.verify(operation_failure)) {
                return false;
            }
            operation_output = std::move(result);
            return true;
        }

        bool save_budget(
            const std::filesystem::path &path, const Budget &value, diagnostics::Failure &operation_failure) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
                operation_failure = {"invalid_download_budget", glz::format_error(error, text)};
                return false;
            }
            return io::publish_atomically(path, std::as_bytes(std::span(text)), operation_failure);
        }
    }

    Reservation::Reservation(const std::filesystem::path &root, std::string_view url) : root(root), url(url) {}

    bool Reservation::Open(const std::filesystem::path &root,
        std::string_view url,
        std::uint64_t expected,
        std::unique_ptr<Reservation> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::error_code error;
        std::filesystem::create_directories(root, error);
        if (error) {
            operation_failure =
                diagnostics::Failure{"system_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(root / L"budget.lock", lock, operation_failure, cancel)) {
            return false;
        }
        Budget budget;
        if (!load_budget(root / L"budget.json", budget, operation_failure)) {
            return false;
        }
        const auto limit = budget.limit_bytes;
        auto occupied = budget.received_bytes;
        for (const auto &[id, amount] : budget.reservations) {
            if (amount > limit || occupied > limit - amount) {
                operation_failure = diagnostics::Failure{"download_budget_exhausted",
                    localization::message("message.service.download_budget_is_exhausted_or_reserved")};
                return false;
            }
            occupied += amount;
        }
        const auto reserve = static_cast<std::uint64_t>(expected) + 1;
        if (reserve > limit || occupied > limit - reserve) {
            operation_failure = diagnostics::Failure{"download_budget_exhausted",
                localization::message("message.service.download_budget_is_insufficient_for_this_object")};
            return false;
        }
        auto result = std::make_unique<Reservation>(root, url);
        static std::atomic<std::uint64_t> sequence = 0;
        result->id = std::format("{}-{}-{}", GetCurrentProcessId(), GetTickCount64(), ++sequence);
        budget.reservations[result->id] = reserve;
        if (!save_budget(root / L"budget.json", budget, operation_failure)) {
            return false;
        }

        result->active = true;
        operation_output = std::move(result);
        return true;
    }

    bool Reservation::Settle(bool success, diagnostics::Failure &operation_failure) {
        if (!active) {
            return true;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(root / L"budget.lock", lock, operation_failure)) {
            return false;
        }
        Budget budget;
        if (!load_budget(root / L"budget.json", budget, operation_failure)) {
            return false;
        }
        budget.received_bytes = budget.received_bytes + received;
        budget.reservations.erase(id);
        const storage::Attempt attempt{url, received, success};
        std::string attempt_text;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(attempt, attempt_text)) {
            operation_failure = {"invalid_download_budget", glz::format_error(error, attempt_text)};
            return false;
        }
        budget.extra["last_attempt"].str = std::move(attempt_text);
        if (!save_budget(root / L"budget.json", budget, operation_failure)) {
            return false;
        }

        active = false;
        return true;
    }
}
