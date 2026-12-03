#include "storage.hpp"

namespace qcodex::database {
    struct TemporarySet::Impl {
        std::filesystem::path path;
        storage::ConnectionOwner db;
        std::optional<storage::Query> insert;
        ~Impl() {
            insert.reset();
            db.reset();
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    };
    TemporarySet::TemporarySet() = default;
    TemporarySet::TemporarySet(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}
    TemporarySet::~TemporarySet() = default;
    TemporarySet::TemporarySet(TemporarySet &&) noexcept = default;
    TemporarySet &TemporarySet::operator=(TemporarySet &&) noexcept = default;
    bool TemporarySet::open(const std::filesystem::path &path,
        std::shared_ptr<memory::Budget> budget,
        TemporarySet &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        auto impl = std::make_unique<Impl>();
        impl->path = path;
        if (!storage::open_connection(
                path, true, budget, budget->policy().connection, impl->db, operation_failure, stop)) {
            return false;
        }
        if (!impl->db->execute("CREATE TABLE seen(id TEXT PRIMARY KEY) WITHOUT ROWID;BEGIN;", operation_failure)) {
            return false;
        }

        storage::Query query;
        if (!query.prepare(*impl->db, "INSERT OR IGNORE INTO seen VALUES(?)", operation_failure)) {
            return false;
        }
        impl->insert.emplace(std::move(query));
        operation_output = std::move(TemporarySet(std::move(impl)));
        return true;
    }
    bool TemporarySet::add(std::string_view value, bool &operation_output, diagnostics::Failure &operation_failure) {
        if (!impl->insert->reset(operation_failure)) {
            return false;
        }

        if (!impl->insert->bind(1, value, operation_failure)) {
            return false;
        }

        diagnostics::Failure query_value_failure;
        if (impl->insert->step(query_value_failure) == sqlite::Step::failed) {
            operation_failure = query_value_failure;
            return false;
        }
        operation_output = sqlite3_changes(impl->db->handle()) != 0;
        return true;
    }
    bool TemporarySet::finish(diagnostics::Failure &operation_failure) {
        return impl->db->execute("COMMIT", operation_failure);
    }
} // namespace qcodex::database
