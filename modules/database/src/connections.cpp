#include "storage.hpp"
#include "dictionary_index.hpp"
#include <chrono>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database {
    namespace storage {
        std::uint64_t ConnectionCharge::sample(sqlite3 *db) {
            int current = 0, peak = 0;
            std::uint64_t bytes = 0;
            for (const auto counter :
                {SQLITE_DBSTATUS_CACHE_USED, SQLITE_DBSTATUS_SCHEMA_USED, SQLITE_DBSTATUS_STMT_USED}) {
                if (sqlite3_db_status(db, counter, &current, &peak, 0) == SQLITE_OK) {
                    bytes += std::max(0, current);
                }
            }
            pages.observe(bytes);
            QCODEX_MEASURE_QUEUE(Database::ConnectionUsedBytes, bytes);
            QCODEX_MEASURE_QUEUE(Database::ConnectionReservedBytes, pages.bytes());
            return bytes;
        }
        bool open_connection(const std::filesystem::path &path,
            bool write,
            std::shared_ptr<memory::Budget> budget,
            std::uint64_t quota,
            ConnectionOwner &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            auto charge = std::make_shared<ConnectionCharge>();
            charge->budget = std::move(budget);
            if (!charge->budget->reserve(quota, charge->pages, failure)) {
                return false;
            }
            ConnectionOwner connection(new Connection, CloseConnection{charge});
            if (!connection->open(path, write, failure, stop, {sqlite::BusyMode::wait})) {
                return false;
            }
            // main 与 temp 共用此连接额度；cache_size 为目标，脏页和 SQLite 元数据可超出。
            const auto kib = std::max<std::uint64_t>(1, quota / 2048);
            const auto sql = "PRAGMA main.cache_size=-" + std::to_string(kib) + ";PRAGMA temp.cache_size=-" +
                std::to_string(kib) + ";PRAGMA mmap_size=0;PRAGMA temp_store=FILE;";
            if (!register_name_segments(*connection, failure) || !connection->execute(sql.c_str(), failure)) {
                return false;
            }
            charge->sample(*connection);
            connection->keep_alive(charge);
            sqlite3_trace_v2(
                connection->handle(), SQLITE_TRACE_PROFILE, [](unsigned, void *user, void *statement, void *) {
                auto &charge = *static_cast<ConnectionCharge *>(user);
                auto *query = static_cast<sqlite3_stmt *>(statement);
                auto *db = sqlite3_db_handle(query);
                const auto interval = std::max<std::uint64_t>(1, charge.budget->policy().batch / 1024);
                const auto runs = sqlite3_stmt_status(query, SQLITE_STMTSTATUS_RUN, 0);
                // 新语句及事务边界立即观察；逐行复用的 INSERT 按有界批次采样。
                if (runs == 1 || runs % interval == 0 || sqlite3_get_autocommit(db)) {
                    charge.sample(db);
                }
                return 0;
            }, charge.get());
            output = std::move(connection);
            return true;
        }
        void Lease::release() {
            if (!db) {
                return;
            }
            db->set_stop_token({});
            if (isolated || !sqlite3_get_autocommit(db->handle()) || sqlite3_next_stmt(db->handle(), nullptr)) {
                db.reset();
                return;
            }
            sqlite3_db_release_memory(db->handle());
            const auto used = db.get_deleter().charge->sample(*db);
            db.get_deleter().charge->pages.shrink(used);
            {
                const std::lock_guard lock(state->pool_mutex);
                if (state->pool.size() < state->memory->policy().idle_connections) {
                    state->pool.push_back(std::move(db));
                }
            }
            db.reset();
        }

        bool Lease::acquire(std::shared_ptr<State> state, diagnostics::Failure &failure, std::stop_token stop) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto quota = state->memory->policy().connection;
            ConnectionOwner connection;
            if (!isolated) {
                const std::lock_guard lock(state->pool_mutex);
                if (!state->pool.empty()) {
                    connection = std::move(state->pool.back());
                    state->pool.pop_back();
                }
            }
            if (connection) {
                memory::Lease active;
                if (!state->memory->reserve(quota, active, failure)) {
                    return false;
                }
                connection.get_deleter().charge->pages = std::move(active);
                connection.get_deleter().charge->sample(*connection);
            }
            if (!connection) {
                ConnectionOwner opened;
                if (!open_connection(state->path, true, state->memory, quota, opened, failure, stop)) {
                    return false;
                }
                if (!opened->execute(
                        "PRAGMA foreign_keys=ON;PRAGMA synchronous=FULL;PRAGMA wal_autocheckpoint=16384;", failure)) {
                    return false;
                }
                connection = std::move(opened);
            }
            connection->set_stop_token(stop);
            this->state = std::move(state);
            db = std::move(connection);
            return true;
        }
        bool pin_schema(Connection &db, diagnostics::Failure &failure) {
            // BEGIN IMMEDIATE 仅取得写权限。SELECT 1 和 PRAGMA schema_version 均不会校验缓存的结构。
            return db.execute("SELECT rootpage FROM main.sqlite_schema LIMIT 1", failure);
        }

        bool Write::begin(std::shared_ptr<State> state, diagnostics::Failure &failure, std::stop_token stop) {
            if (!lease.acquire(state, failure, stop)) {
                return false;
            }
            lock = std::unique_lock(state->writer, std::defer_lock);
            {
                QCODEX_MEASURE_WAIT(Database::WriterWait);
                while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
            }
            if (!tx.begin(*lease.db, true, failure)) {
                lease.release();
                lock.unlock();
                return false;
            }
            return pin_schema(*lease.db, failure);
        }

        std::string like(std::string_view text) {
            std::string result = "%";
            for (char c : text) {
                if (c == '%' || c == '_' || c == '\\') {
                    result += '\\';
                }
                result += c;
            }
            return result + '%';
        }
    } // namespace storage
} // namespace qcodex::database
