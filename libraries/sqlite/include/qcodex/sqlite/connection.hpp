#pragma once
#include <qcodex/diagnostics/cancellation.hpp>
#include <sqlite3.h>
#include <filesystem>
#include <chrono>
#include <limits>
#include <stop_token>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcodex::sqlite {
    /** @brief 锁冲突等待方式；SQLite 可为避免死锁直接返回 BUSY，持续等待也不重试业务操作。 */
    enum class BusyMode {
        immediate,
        timeout,
        wait
    };
    /** @brief 等待配置，timeout 按真实经过时间计算；无取消令牌的限时等待复用原生 busy_timeout。 */
    struct BusyOptions {
        /// @brief 立即、限时或显式持续等待。
        BusyMode mode = BusyMode::timeout;
        /// @brief 限时等待预算（毫秒），其他模式忽略。
        std::chrono::milliseconds timeout{3000};
    };
    /**
     * @brief 地址稳定的 SQLite 连接所有者，不拥有业务 schema。
     * @note 连接、Query、事务及原生 handle 的操作须由调用方独占；FULLMUTEX 不保护 C++ 状态。
     * Query 和事务保留原生状态直到完成清理；连接析构不使其失效，但不允许并发析构或操作。
     */
    class Connection final {
        struct State;
        std::shared_ptr<State> state;
        static diagnostics::Failure failure(const State &, int, std::string_view);
        static bool execute(State &, const char *, diagnostics::Failure &);
        static void arm(State &);
        friend class Query;
        friend class TransactionScope;

    public:
        Connection();
        ~Connection();
        Connection(Connection &&) = delete;
        Connection &operator=(Connection &&) = delete;
        Connection(const Connection &) = delete;
        Connection &operator=(const Connection &) = delete;
        /**
         * @brief 打开连接，成功才替换旧连接；有 Query、事务或原生活动事务时拒绝重开。
         * @param[in] path 本地路径。
         * @param[in] write 允许写入和创建。
         * @param[out] failure 仅失败时有效。
         * @param[in] stop 后续执行和锁等待的取消令牌。
         * @param[in] busy 等待方式与毫秒时长，限时值须在原生 int 范围内且非负。
         */
        bool open(const std::filesystem::path &path,
            bool write,
            diagnostics::Failure &failure,
            std::stop_token stop = {},
            BusyOptions busy = {});
        /** @brief 借用原生连接；未打开时为空。原生 statement/blob/backup 必须在连接所有者销毁前释放。 */
        sqlite3 *handle() const noexcept;
        /** @brief 返回当前令牌；连接须已打开。 */
        std::stop_token stop_token() const noexcept;
        /** @brief 独占借用期间更新令牌和内部回调；连接须已打开，不得从 SQLite 回调重入。 */
        void set_stop_token(std::stop_token stop);
        /** @brief 保持调用方通用资源所有者至原生连接真正关闭，涵盖 Query / 事务的延长寿命。
         * @note 在独占装配边界调用；不解释所有者类型，不改变关闭与事务约定。
         */
        void keep_alive(std::shared_ptr<const void>);
        /** @brief 保存原生主/扩展码及操作上下文；须在其他 SQLite 调用改写错误前调用。 */
        diagnostics::Failure failure(int status, std::string_view operation = "SQLite native call") const;
        /** @brief 执行允许多语句的 NUL 结尾脚本；sql 须非空指针，成功后的迟到取消不改变成功。 */
        bool execute(const char *sql, diagnostics::Failure &failure);
    };

    /**
     * @brief 单次 sqlite3_step 的行、结束或失败状态。
     */
    enum class Step {
        row,
        done,
        failed
    };
    /**
     * @brief 独占 statement，保留连接原生状态，析构 finalize。
     * @note 默认或移走后的 Query 仅允许 prepare、移动构造和析构；列读取须位于 row 状态。
     */
    class Query final {
        std::shared_ptr<Connection::State> owner;
        sqlite3_stmt *statement = nullptr;
        bool checked(int status, diagnostics::Failure &failure) const;

    public:
        Query() = default;
        ~Query();
        Query(Query &&from) noexcept
            : owner(std::move(from.owner)), statement(std::exchange(from.statement, nullptr)) {}
        Query(const Query &) = delete;
        /** @brief 成功时替换为一条有效语句；空输入、注释及多条可执行语句失败，保留旧语句。 */
        bool prepare(Connection &owner, std::string_view sql, diagnostics::Failure &failure);
        /** @brief 复制文本，空 view 绑定为零长 TEXT。 */
        bool bind(int at, std::string_view text, diagnostics::Failure &failure) {
            return checked(
                sqlite3_bind_text64(
                    statement, at, text.empty() ? "" : text.data(), text.size(), SQLITE_TRANSIENT, SQLITE_UTF8),
                failure);
        }
        /** @brief 复制拥有型文本。 */
        bool bind(int at, const std::string &text, diagnostics::Failure &failure) {
            return bind(at, std::string_view(text), failure);
        }
        /** @brief 复制 NUL 结尾文本，text 必须非空；SQL NULL 使用空 optional。 */
        bool bind(int at, const char *text, diagnostics::Failure &failure) {
            return bind(at, std::string_view(text), failure);
        }
        /** @brief 绑定整数；超出有符号 64 位范围时失败。 */
        template<class T>
            requires std::is_integral_v<T>
        bool bind(int at, T value, diagnostics::Failure &failure) {
            if constexpr (std::is_unsigned_v<T>) {
                if (value > INT64_MAX) {
                    failure = {"sqlite_integer_range", "SQLite integer exceeds signed 64-bit range"};
                    return false;
                }
            }
            return checked(sqlite3_bind_int64(statement, at, static_cast<sqlite3_int64>(value)), failure);
        }
        /** @brief 绑定浮点值。 */
        bool bind(int at, double value, diagnostics::Failure &failure) {
            return checked(sqlite3_bind_double(statement, at, value), failure);
        }
        /** @brief 复制字节，空输入绑定为零长 BLOB。 */
        bool blob(int at, std::span<const std::uint8_t> bytes, diagnostics::Failure &failure) {
            return checked(sqlite3_bind_blob64(statement,
                               at,
                               bytes.empty() ? "" : reinterpret_cast<const char *>(bytes.data()),
                               bytes.size(),
                               SQLITE_TRANSIENT),
                failure);
        }
        /** @brief 借用文本；空文本仍为 TEXT。
         * @note 存储须存活至该参数重新绑定、reset 清除绑定、成功 prepare 替换或析构 finalize；step 不释放绑定。
         */
        bool view(int at, std::string_view text, diagnostics::Failure &failure) {
            return checked(sqlite3_bind_text64(
                               statement, at, text.empty() ? "" : text.data(), text.size(), SQLITE_STATIC, SQLITE_UTF8),
                failure);
        }
        /** @brief 借用拥有型文本，寿命与 view(string_view) 相同。 */
        bool view(int at, const std::string &text, diagnostics::Failure &failure) {
            return view(at, std::string_view(text), failure);
        }
        /** @brief 借用可选文本，缺省值明确绑定 NULL；寿命与 view(string_view) 相同。 */
        bool view(int at, const std::optional<std::string> &text, diagnostics::Failure &failure) {
            return text ? view(at, *text, failure) : checked(sqlite3_bind_null(statement, at), failure);
        }
        /** @brief 借用 blob，空输入为零长 BLOB；寿命与 view 相同。 */
        bool blob_view(int at, std::span<const std::uint8_t> bytes, diagnostics::Failure &failure) {
            return checked(sqlite3_bind_blob64(statement,
                               at,
                               bytes.empty() ? "" : reinterpret_cast<const char *>(bytes.data()),
                               bytes.size(),
                               SQLITE_STATIC),
                failure);
        }
        /** @brief 绑定可选值；仅缺省值绑定 NULL。 */
        template<class T> bool bind(int at, const std::optional<T> &value, diagnostics::Failure &failure) {
            return value ? bind(at, *value, failure) : checked(sqlite3_bind_null(statement, at), failure);
        }
        /** @brief 单步执行，失败时输出诊断，成功不因迟到取消改写 row/done。 */
        Step step(diagnostics::Failure &failure);
        /** @brief 重置执行位置并清除全部绑定；前次执行错误仍返回失败，但清除绑定照常完成。 */
        bool reset(diagnostics::Failure &failure);
        /** @brief 借用 statement，禁止调用方 finalize；随本 Query 的成功 prepare 或析构失效。 */
        sqlite3_stmt *handle() const noexcept {
            return this->statement;
        }
        /** @brief 读取当前行的 NULL 标志，at 为从零开始的列序号。 */
        bool null(int at) const {
            return sqlite3_column_type(this->statement, at) == SQLITE_NULL;
        }
        /** @brief 复制当前行 UTF-8 文本，保留嵌入 NUL；NULL 返回空串。 */
        std::string text(int at) const {
            const auto *value = sqlite3_column_text(this->statement, at);
            return value ? std::string(reinterpret_cast<const char *>(value), sqlite3_column_bytes(this->statement, at))
                         : std::string{};
        }
        /** @brief 复制可选文本，保留 NULL 与空文本区别。 */
        std::optional<std::string> optional(int at) const {
            if (null(at)) {
                return {};
            }
            return text(at);
        }
        /** @brief 按 SQLite 规则读取有符号 64 位整数。 */
        std::int64_t integer(int at) const {
            return sqlite3_column_int64(this->statement, at);
        }
        /** @brief 读取非负领域整数，调用方须保证值非负。 */
        std::uint64_t number(int at) const {
            return static_cast<std::uint64_t>(integer(at));
        }
        /** @brief 读取当前行浮点值。 */
        double real(int at) const {
            return sqlite3_column_double(this->statement, at);
        }
        /** @brief 复制当前行字节，NULL 和零长 BLOB 均返回空容器。 */
        std::vector<std::uint8_t> bytes(int at) const {
            const auto *value = static_cast<const std::uint8_t *>(sqlite3_column_blob(this->statement, at));
            return value ? std::vector<std::uint8_t>(value, value + sqlite3_column_bytes(this->statement, at))
                         : std::vector<std::uint8_t>{};
        }
    };

    /**
     * @brief 独占一个显式事务，未提交时析构回滚；可在完成后再次 begin。
     * @note 活动时拒绝重复 begin，不覆盖连接；移动转移清理责任。不得在其外部结束或启动事务。
     * 回滚清理忽略停止令牌；提交失败后按 SQLite autocommit 判断是否仍有事务。
     */
    class TransactionScope final {
        std::shared_ptr<Connection::State> owner;

    public:
        TransactionScope();
        TransactionScope(TransactionScope &&from) noexcept;
        TransactionScope(const TransactionScope &) = delete;
        ~TransactionScope();
        /** @brief 开始读事务或立即写事务，失败不改变现有事务所有权。 */
        bool begin(Connection &connection, bool write, diagnostics::Failure &failure);
        /** @brief 提交活动事务，成功不因迟到取消改写结果；空状态返回失败。 */
        bool commit(diagnostics::Failure &failure);
    };
    /** @brief 读取首行首列整数，成功后 output 才有效。 */
    inline bool read_scalar(
        Connection &owner, std::string_view sql, std::int64_t &output, diagnostics::Failure &failure) {
        Query row;
        if (!row.prepare(owner, sql, failure)) {
            return false;
        }
        const auto state = row.step(failure);
        if (state == Step::failed) {
            return false;
        }
        if (state == Step::done) {
            failure = {"sqlite_metadata_missing", "SQLite metadata missing"};
            return false;
        }
        output = row.integer(0);
        return true;
    }
} // namespace qcodex::sqlite
