#include <qcodex/sqlite/connection.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <exception>
#include <thread>
#include <format>
#include <process.h>

namespace qcodex::sqlite {
    namespace {
        void finalize_query(sqlite3_stmt *statement) {
            QCODEX_MEASURE_COUNT(Sqlite::StatementExecutions, sqlite3_stmt_status(statement, SQLITE_STMTSTATUS_RUN, 0));
            sqlite3_finalize(statement);
        }
    }

    namespace {
        /** @brief SQLite 原生码类别；低八位为主码，完整值保留扩展码。 */
        class SQLiteCategory final : public std::error_category {
        public:
            const char *name() const noexcept override {
                return "sqlite";
            }
            std::string message(int code) const override {
                return sqlite3_errstr(code);
            }
            std::error_condition default_error_condition(int code) const noexcept override {
                return {code & 0xff, *this};
            }
        };
        const SQLiteCategory sqlite_category;
    }

    /** @brief 与 statement 和事务共享原生寿命，callback 的上下文在最后一个借用者清理后才释放。 */
    struct Connection::State {
        std::vector<std::shared_ptr<const void>> lifetimes;
        sqlite3 *handle = nullptr;
        std::stop_token cancel;
        BusyOptions busy;
        std::chrono::steady_clock::time_point deadline;
        ~State() {
            if (handle) {
                // 未受 RAII 管理的原生借用须先释放；违反此契约不可丢弃仍打开的句柄。
                if (sqlite3_close(handle) != SQLITE_OK) {
                    std::terminate();
                }
            }
        }
    };

    Connection::Connection() = default;
    Connection::~Connection() = default;
    sqlite3 *Connection::handle() const noexcept {
        return state ? state->handle : nullptr;
    }
    std::stop_token Connection::stop_token() const noexcept {
        return state->cancel;
    }
    void Connection::keep_alive(std::shared_ptr<const void> owner) {
        state->lifetimes.push_back(std::move(owner));
    }
    void Connection::set_stop_token(std::stop_token stop) {
        state->cancel = stop;
        arm(*state);
    }
    void Connection::arm(State &state) {
        sqlite3_progress_handler(state.handle, 1000, [](void *context) {
            return static_cast<State *>(context)->cancel.stop_requested() ? 1 : 0;
        }, &state);
        if (state.busy.mode == BusyMode::immediate) {
            sqlite3_busy_timeout(state.handle, 0);
        } else if (state.busy.mode == BusyMode::timeout && !state.cancel.stop_possible()) {
            sqlite3_busy_timeout(state.handle, static_cast<int>(state.busy.timeout.count()));
        } else {
            sqlite3_busy_handler(state.handle, [](void *context, int prior) {
                auto &waiting = *static_cast<State *>(context);
                const auto now = std::chrono::steady_clock::now();
                if (prior == 0) {
                    waiting.deadline = now + waiting.busy.timeout;
                }
                if (waiting.cancel.stop_requested() ||
                    (waiting.busy.mode == BusyMode::timeout && now >= waiting.deadline)) {
                    return 0;
                }
                auto delay = std::chrono::steady_clock::duration(std::chrono::milliseconds(10));
                if (waiting.busy.mode == BusyMode::timeout) {
                    delay = std::min(delay, waiting.deadline - now);
                }
                std::this_thread::sleep_for(delay);
                return waiting.cancel.stop_requested() ? 0 : 1;
            }, &state);
        }
    }
    diagnostics::Failure Connection::failure(const State &state, int status, std::string_view operation) {
        // VFS 等直接返回码可能与连接最近一次错误不同，不能用旧的扩展码替换它。
        const int recent = sqlite3_extended_errcode(state.handle);
        const int code = (status == (recent & 0xff)) ? recent : status;
        const auto primary = code & 0xff;
        const bool cancelled = primary == SQLITE_INTERRUPT ||
            ((code == SQLITE_BUSY || code == SQLITE_LOCKED) && state.cancel.stop_requested());
        auto result = cancelled ? diagnostics::cancellation_failure() : diagnostics::Failure{"sqlite_error", {}};
        result.message =
            std::string(operation) + ": " + (recent == code ? sqlite3_errmsg(state.handle) : sqlite3_errstr(code));
        result.system_error = {code, sqlite_category};
        return result;
    }
    diagnostics::Failure Connection::failure(int status, std::string_view operation) const {
        return failure(*state, status, operation);
    }
    bool Connection::open(const std::filesystem::path &path,
        bool write,
        diagnostics::Failure &failure,
        std::stop_token stop,
        BusyOptions busy) {
        if (state &&
            (state.use_count() != 1 || !sqlite3_get_autocommit(state->handle) ||
                sqlite3_next_stmt(state->handle, nullptr))) {
            failure = {"sqlite_connection_in_use", "Cannot reopen a borrowed SQLite connection"};
            return false;
        }
        if (busy.timeout.count() < 0 || busy.timeout.count() > (std::numeric_limits<int>::max)()) {
            failure = {"sqlite_busy_timeout_range", "SQLite busy timeout is outside the millisecond API range"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::string name;
        if (!io::encode_path(path, name, failure)) {
            return false;
        }
        auto opened = std::make_shared<State>();
        opened->cancel = stop;
        opened->busy = busy;
        const auto status = sqlite3_open_v2(name.c_str(),
            &opened->handle,
            (write ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY) | SQLITE_OPEN_FULLMUTEX,
            nullptr);
        if (status != SQLITE_OK) {
            if (opened->handle) {
                failure = Connection::failure(*opened, status, "open");
            } else {
                failure = {"sqlite_error",
                    "open: Cannot allocate SQLite connection",
                    diagnostics::FailureKind::error,
                    {status, sqlite_category}};
            }
            return false;
        }
        sqlite3_extended_result_codes(opened->handle, 1);
        arm(*opened);
        state = std::move(opened);
        return true;
    }
    bool Connection::execute(State &state, const char *sql, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Sqlite::ExecuteScript);
        QCODEX_MEASURE_COUNT(Sqlite::ScriptExecutions, 1);
        if (state.cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto status = sqlite3_exec(state.handle, sql, nullptr, nullptr, nullptr);
        if (status != SQLITE_OK) {
            failure = Connection::failure(state, status, "execute");
            return false;
        }
        return true;
    }
    bool Connection::execute(const char *sql, diagnostics::Failure &failure) {
        return execute(*state, sql, failure);
    }

    Query::~Query() {
        if (statement) {
            finalize_query(statement);
        }
    }
    bool Query::checked(int status, diagnostics::Failure &failure) const {
        if (status != SQLITE_OK) {
            failure = Connection::failure(*owner, status, "statement binding");
            return false;
        }
        return true;
    }
    bool Query::prepare(Connection &connection, std::string_view sql, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Sqlite::Prepare);
        QCODEX_MEASURE_COUNT(Sqlite::Prepares, 1);
        if (connection.stop_token().stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (sql.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
            failure = {"sqlite_query_limit", "SQLite query exceeds the API length range"};
            return false;
        }
        // 按显式字节数准备；嵌入 NUL 不得使 SQLite 静默忽略后续输入。
        if (sql.find('\0') != std::string_view::npos) {
            failure = {"sqlite_query_nul", "SQLite query contains an embedded NUL"};
            return false;
        }
        const char *input = sql.empty() ? "" : sql.data();
        const char *tail = nullptr;
        sqlite3_stmt *prepared = nullptr;
        const auto status =
            sqlite3_prepare_v2(connection.handle(), input, static_cast<int>(sql.size()), &prepared, &tail);
        if (status != SQLITE_OK) {
            failure = connection.failure(status, "prepare");
            if (failure.kind != diagnostics::FailureKind::cancelled) {
                auto *db = connection.handle();
                const auto *file = sqlite3_db_filename(db, "main");
                const std::hash<std::string_view> fingerprint;
                failure.message += std::format(
                    " [pid={} thread={} connection={:x} db={:x} statement={:x} code={} extended={} autocommit={} txn={}]",
                    _getpid(),
                    std::hash<std::thread::id>{}(std::this_thread::get_id()),
                    reinterpret_cast<std::uintptr_t>(db),
                    fingerprint(file ? file : ""),
                    fingerprint(sql),
                    status & 0xff,
                    failure.system_error.value(),
                    sqlite3_get_autocommit(db),
                    sqlite3_txn_state(db, "main"));
            }
            sqlite3_finalize(prepared);
            return false;
        }
        if (!prepared) {
            failure = {"sqlite_query_empty", "SQLite query contains no executable statement"};
            return false;
        }
        const auto *end = input + sql.size();
        while (tail < end) {
            sqlite3_stmt *extra = nullptr;
            const char *next = nullptr;
            const auto remaining =
                sqlite3_prepare_v2(connection.handle(), tail, static_cast<int>(end - tail), &extra, &next);
            if (remaining != SQLITE_OK || extra) {
                failure = remaining != SQLITE_OK
                    ? connection.failure(remaining, "prepare trailing SQL")
                    : diagnostics::Failure{"sqlite_query_multiple", "SQLite query must contain one statement"};
                sqlite3_finalize(extra);
                sqlite3_finalize(prepared);
                return false;
            }
            tail = next;
        }
        if (statement) {
            finalize_query(statement);
        }
        owner = connection.state;
        statement = prepared;
        return true;
    }
    Step Query::step(diagnostics::Failure &failure) {
        if (owner->cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return Step::failed;
        }
        const auto status = sqlite3_step(statement);
        if (status == SQLITE_ROW) {
            return Step::row;
        }
        if (status == SQLITE_DONE) {
            return Step::done;
        }
        failure = Connection::failure(*owner, status, "step");
        return Step::failed;
    }
    bool Query::reset(diagnostics::Failure &failure) {
        const auto status = sqlite3_reset(statement);
        if (status != SQLITE_OK) {
            failure = Connection::failure(*owner, status, "reset");
            sqlite3_clear_bindings(statement);
            return false;
        }
        return checked(sqlite3_clear_bindings(statement), failure);
    }

    TransactionScope::TransactionScope() = default;
    TransactionScope::TransactionScope(TransactionScope &&from) noexcept : owner(std::move(from.owner)) {}
    TransactionScope::~TransactionScope() {
        if (owner && !sqlite3_get_autocommit(owner->handle)) {
            // 清理不使用停止令牌，也不安装可取消 busy handler。
            sqlite3_progress_handler(owner->handle, 0, nullptr, nullptr);
            sqlite3_busy_timeout(owner->handle, 0);
            sqlite3_exec(owner->handle, "ROLLBACK", nullptr, nullptr, nullptr);
            Connection::arm(*owner);
        }
    }
    bool TransactionScope::begin(Connection &connection, bool write, diagnostics::Failure &failure) {
        if (owner) {
            failure = {"sqlite_transaction_active", "Transaction scope already owns a transaction"};
            return false;
        }
        if (!connection.execute(write ? "BEGIN IMMEDIATE" : "BEGIN", failure)) {
            return false;
        }
        owner = connection.state;
        return true;
    }
    bool TransactionScope::commit(diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Sqlite::Commit);
        if (!owner) {
            failure = {"sqlite_transaction_inactive", "Transaction scope has no active transaction"};
            return false;
        }
        if (!Connection::execute(*owner, "COMMIT", failure)) {
            if (sqlite3_get_autocommit(owner->handle)) {
                owner.reset();
            }
            return false;
        }
        owner.reset();
        return true;
    }
}
