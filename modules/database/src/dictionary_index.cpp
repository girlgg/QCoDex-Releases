#include "dictionary_index.hpp"
#include <algorithm>
#include <qcodex/io/atomic_file.hpp>
#include <queue>

#include <set>
#include <format>
#include <qcodex/diagnostics/cancellation.hpp>
#include <windows.h>

namespace qcodex::database::storage {
    namespace {
        /// @brief Windows x64 小端格式。偏移相对本段字符串池，文件只在清单事务提交后可见。
        struct Entry {
            std::uint64_t key;
            std::uint32_t offset, length;
        };
        struct Header {
            std::uint64_t signature = 0x015844494e4351ULL, count = 0;
        };
        static_assert(sizeof(Entry) == 16 && sizeof(Header) == 16);

        std::filesystem::path directory(Connection &db) {
            return std::filesystem::path(reinterpret_cast<const char8_t *>(sqlite3_db_filename(db.handle(), "main")))
                .concat(L".names");
        }
        bool invalid(diagnostics::Failure &failure) {
            failure = {"name_index_io", "Cannot publish or map the binary name index"};
            return false;
        }
        /// @brief 段大小封顶，避免把整库字符串池复制到工作内存。
        bool write_segment(Connection &db,
            std::string_view domain,
            std::span<const Entry> rows,
            std::string_view pool,
            diagnostics::Failure &failure) {
            std::uint64_t random[2];
            sqlite3_randomness(sizeof(random), random);
            const auto token = std::format("{:016x}{:016x}", random[0], random[1]);
            const auto root = directory(db);
            std::error_code error;
            std::filesystem::create_directories(root, error);
            if (error) {
                return invalid(failure);
            }
            const auto file = root / (token + ".qni");
            const Header header{.count = rows.size()};
            if (!io::publish_new_atomically(file, [&](const io::StreamWriter &write, diagnostics::Failure &issue) {
                return write(std::as_bytes(std::span(&header, 1)), issue) && write(std::as_bytes(rows), issue) &&
                    write(std::as_bytes(std::span(pool)), issue);
            }, failure)) {
                return false;
            }
            Query insert;
            return insert.prepare(db, "INSERT INTO dictionary_segments VALUES(?,?,?,?)", failure) &&
                insert.bind(1, token, failure) && insert.bind(2, domain, failure) &&
                insert.bind(3, Id(rows.size()), failure) &&
                insert.bind(4, Id(sizeof(header) + rows.size_bytes() + pool.size()), failure) &&
                insert.step(failure) != sqlite::Step::failed;
        }
    }

    struct NameIndex::Segment {
        const Header *header = nullptr;
        std::span<const Entry> rows;
        std::string_view pool;
        ~Segment() {
            if (header) {
                UnmapViewOfFile(header);
            }
        }
        bool load(const std::filesystem::path &path, Id count, Id length) {
            const auto file = CreateFileW(path.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                return false;
            }
            LARGE_INTEGER size{};
            const auto valid = GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
                static_cast<Id>(size.QuadPart) == length && length >= sizeof(Header) &&
                count <= (length - sizeof(Header)) / sizeof(Entry);
            const auto mapping = valid ? CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
            CloseHandle(file);
            if (!mapping) {
                return false;
            }
            header = static_cast<const Header *>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
            CloseHandle(mapping);
            if (!header || header->signature != Header{}.signature || header->count != count) {
                return false;
            }
            rows = {reinterpret_cast<const Entry *>(header + 1), static_cast<size_t>(count)};
            pool = {
                reinterpret_cast<const char *>(rows.data() + rows.size()), length - sizeof(Header) - rows.size_bytes()};
            return true;
        }
    };

    namespace {
        using Segment = NameIndex::Segment;
        std::shared_ptr<const Segment> mapped_segment(
            const std::filesystem::path &root, const std::string &token, Id count, Id length) {

            if (token.size() != 32 || token.find_first_not_of("0123456789abcdef") != std::string::npos) {
                return {};
            }
            const auto file = root / (token + ".qni");
            // 只复用不可变文件映射。具体可见段由当前读取事务决定。
            static std::mutex mutex;
            static std::map<std::filesystem::path, std::shared_ptr<const Segment>> cache;
            const std::lock_guard lock(mutex);
            auto &mapped = cache[file];
            if (!mapped) {
                auto segment = std::make_shared<Segment>();
                if (!segment->load(file, count, length)) {
                    return {};
                }
                if (cache.size() > 128) {
                    std::erase_if(cache, [](const auto &entry) {
                        return entry.second.use_count() == 1;
                    });
                }
                std::uint64_t last = 0;
                for (const auto &entry : segment->rows) {
                    if (entry.key < last || entry.offset > segment->pool.size() || !entry.length ||
                        entry.length > segment->pool.size() - entry.offset) {
                        return {};
                    }
                    last = entry.key;
                }
                mapped = std::move(segment);
            }

            if (mapped->rows.size() != count ||
                sizeof(Header) + mapped->rows.size_bytes() + mapped->pool.size() != length) {
                return {};
            }
            return mapped;
        }
        /// @brief 不拥有业务数据。SQLite 用清单固定文件版本，键查询直接二分，枚举按行引用映射字符串。
        struct SegmentCursor : sqlite3_vtab_cursor {
            std::shared_ptr<const Segment> part;
            std::string token;
            std::size_t at = 0, end = 0;
        };
        struct SegmentTable : sqlite3_vtab {
            std::filesystem::path root;
            // manifest 仍由 SQL 逐事务选择，只复用连接已打开的不可变段。
            std::map<std::string, std::weak_ptr<const Segment>, std::less<>> loaded;
        };
        int connect_segment(sqlite3 *db, void *, int, const char *const *, sqlite3_vtab **out, char **) {
            const auto rc = sqlite3_declare_vtab(db,
                "CREATE TABLE x(name_key INTEGER,name TEXT,position INTEGER,token TEXT HIDDEN,records INTEGER HIDDEN,bytes INTEGER HIDDEN)");
            if (rc != SQLITE_OK) {
                return rc;
            }
            sqlite3_vtab_config(db, SQLITE_VTAB_INNOCUOUS);
            auto table = new SegmentTable{};
            table->root = std::filesystem::path(reinterpret_cast<const char8_t *>(sqlite3_db_filename(db, "main")))
                              .concat(L".names");
            *out = table;
            return SQLITE_OK;
        }
        int plan_segment(sqlite3_vtab *, sqlite3_index_info *info) {
            int args = 0;
            for (int column : {3, 4, 5, 0, 2}) {
                bool found = false;
                for (int i = 0; i < info->nConstraint; ++i) {
                    const auto &c = info->aConstraint[i];
                    if (c.iColumn != column || c.op != SQLITE_INDEX_CONSTRAINT_EQ || !c.usable) {
                        continue;
                    }
                    info->aConstraintUsage[i].argvIndex = ++args;
                    info->aConstraintUsage[i].omit = column >= 3;
                    found = true;
                    break;
                }
                if (column >= 3 && !found) {
                    return SQLITE_CONSTRAINT;
                }
                if (found && column < 3) {
                    info->idxNum = column == 0 ? 1 : 2;
                    break;
                }
            }
            info->estimatedCost = info->idxNum ? 5 : 500000;
            info->estimatedRows = info->idxNum ? 2 : 500000;
            return SQLITE_OK;
        }
        int filter_segment(sqlite3_vtab_cursor *raw, int mode, const char *, int, sqlite3_value **args) {
            auto &cursor = *static_cast<SegmentCursor *>(raw);
            const auto token = reinterpret_cast<const char *>(sqlite3_value_text(args[0]));
            if (!token) {
                return SQLITE_CORRUPT;
            }
            if (!cursor.part || cursor.token != token) {
                cursor.token = token;
                auto &table = *static_cast<SegmentTable *>(raw->pVtab);
                auto &loaded = table.loaded[cursor.token];
                cursor.part = loaded.lock();
                if (!cursor.part) {
                    cursor.part = mapped_segment(
                        table.root, cursor.token, sqlite3_value_int64(args[1]), sqlite3_value_int64(args[2]));
                    loaded = cursor.part;
                }
                if (!cursor.part) {
                    return SQLITE_IOERR_READ;
                }
            }
            const auto rows = cursor.part->rows;
            cursor.at = 0;
            cursor.end = rows.size();
            if (mode) {
                const auto key = static_cast<std::uint64_t>(sqlite3_value_int64(args[3]));
                if (mode == 2) {
                    cursor.at = key;
                    if (key < rows.size()) {
                        cursor.end = key + 1;
                    }
                } else {
                    const auto matches = std::ranges::equal_range(rows, key, {}, &Entry::key);
                    cursor.at = matches.begin() - rows.begin();
                    cursor.end = matches.end() - rows.begin();
                }
            }
            return SQLITE_OK;
        }
        int segment_column(sqlite3_vtab_cursor *raw, sqlite3_context *ctx, int column) {
            const auto &cursor = *static_cast<SegmentCursor *>(raw);
            const auto &row = cursor.part->rows[cursor.at];
            if (column == 0) {
                sqlite3_result_int64(ctx, row.key);
            }
            if (column == 1) {
                sqlite3_result_text(ctx, cursor.part->pool.data() + row.offset, row.length, SQLITE_TRANSIENT);
            }
            if (column == 2) {
                sqlite3_result_int64(ctx, cursor.at);
            }
            return SQLITE_OK;
        }
    }
    bool register_name_segments(Connection &db, diagnostics::Failure &failure) {
        static const sqlite3_module module = [] {
            sqlite3_module m{};
            m.iVersion = 1;
            m.xConnect = connect_segment;
            m.xBestIndex = plan_segment;
            m.xDisconnect = [](sqlite3_vtab *t) {
                delete static_cast<SegmentTable *>(t);
                return SQLITE_OK;
            };
            m.xOpen = [](sqlite3_vtab *, sqlite3_vtab_cursor **p) {
                *p = new SegmentCursor{};
                return SQLITE_OK;
            };
            m.xClose = [](sqlite3_vtab_cursor *p) {
                delete static_cast<SegmentCursor *>(p);
                return SQLITE_OK;
            };
            m.xFilter = filter_segment;
            m.xNext = [](sqlite3_vtab_cursor *p) {
                ++static_cast<SegmentCursor *>(p)->at;
                return SQLITE_OK;
            };
            m.xEof = [](sqlite3_vtab_cursor *p) -> int {
                auto &c = *static_cast<SegmentCursor *>(p);
                return c.at >= c.end;
            };
            m.xColumn = segment_column;
            m.xRowid = [](sqlite3_vtab_cursor *p, sqlite3_int64 *id) {
                *id = static_cast<SegmentCursor *>(p)->at;
                return SQLITE_OK;
            };
            return m;
        }();
        if (sqlite3_create_module(db.handle(), "qni_rows", &module, nullptr) != SQLITE_OK) {
            return invalid(failure);
        }
        return true;
    }
    bool NameIndex::open(Connection &db, std::string_view domain, diagnostics::Failure &failure) {
        fallback = domain == "ff";
        Query segments;
        if (!segments.prepare(db,
                "SELECT token,records,bytes FROM dictionary_segments WHERE domain=?1 OR (?1='ff' AND domain IN ('asset','asset:25','native:24:asset')) OR (domain='asset' AND ?1='native:24:asset') OR (domain='asset:25' AND ?1='asset')",
                failure) ||
            !segments.bind(1, domain, failure)) {
            return false;
        }
        const auto root = directory(db);
        for (;;) {
            const auto row = segments.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            auto mapped = mapped_segment(root, segments.text(0), segments.number(1), segments.number(2));
            if (!mapped) {
                return invalid(failure);
            }
            parts.push_back(mapped);
        }
        Query special;
        if (!special.prepare(db,
                R"sql(
 SELECT name_key FROM dictionary_choices
 UNION ALL SELECT name_key FROM dictionary_evidence
 UNION ALL SELECT name_key FROM dictionary_derivations WHERE key_domain=?1
)sql",
                failure) ||
            !special.bind(1, domain, failure)) {
            return false;
        }
        for (;;) {
            const auto row = special.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                return true;
            }
            exceptions.insert(special.number(0));
        }
    }
    std::optional<std::string_view> NameIndex::unique(names::Key key) const {
        if (fallback || exceptions.contains(key)) {
            return {};
        }
        std::optional<std::string_view> value;
        for (const auto &part : parts) {
            if (part->rows.empty() || key < part->rows.front().key || key > part->rows.back().key) {
                continue;
            }
            const auto row = std::ranges::lower_bound(part->rows, key, {}, &Entry::key);
            if (row == part->rows.end() || row->key != key) {
                continue;
            }
            if (value || (row + 1 != part->rows.end() && (row + 1)->key == key) || row->offset > part->pool.size() ||
                row->length > part->pool.size() - row->offset) {
                return {};
            }
            value = part->pool.substr(row->offset, row->length);
        }
        return value.value_or(std::string_view{});
    }

    bool NameIndex::browse(Connection &db,
        std::string_view domain,
        const names::Query &request,
        std::uint64_t offset,
        std::vector<names::Row> &output,
        diagnostics::Failure &failure) const {
        if (!request.filter.empty() && request.filter != "all" && request.filter != "local" &&
            request.filter != "conflicts" && request.filter != "manual") {
            failure = {"invalid_query", "Unknown dictionary filter"};
            return false;
        }
        // 只读取稀疏的选择和发现证据。普通候选直接使用映射文本，不构造全库临时排序表。
        struct Overrides {
            std::string selected;
            std::set<std::string, std::less<>> local_only;
            bool discovered = false;
        };
        std::map<names::Key, Overrides> overrides;
        Query special;
        if (!special.prepare(db,
                R"sql(
          SELECT m.name_key,b.name,m.manual,m.upstream FROM (
            SELECT key_domain,name_key,token,position,1 manual,1 upstream FROM dictionary_choices
            UNION ALL SELECT key_domain,name_key,token,position,0,upstream FROM dictionary_evidence
          ) m CROSS JOIN dictionary_binary b ON b.token=m.token AND b.position=m.position
          WHERE m.key_domain=?1 OR (?1='ff' AND m.key_domain IN ('asset','asset:25','native:24:asset'))
             OR (?1='asset' AND m.key_domain='asset:25') OR (?1='native:24:asset' AND m.key_domain='asset')
        )sql",
                failure) ||
            !special.bind(1, domain, failure)) {
            return false;
        }
        for (;;) {
            const auto row = special.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            auto &item = overrides[special.number(0)];
            if (special.number(2)) {
                item.selected = std::max(item.selected, special.text(1));
            } else {
                item.discovered = true;
                if (!special.number(3)) {
                    item.local_only.insert(special.text(1));
                }
            }
        }
        struct Head {
            const Segment *part;
            std::size_t at;
            names::Key key() const {
                return part->rows[at].key;
            }
            bool operator<(const Head &other) const {
                return key() > other.key();
            }
        };
        std::priority_queue<Head> heap;
        for (const auto &part : parts) {
            if (!part->rows.empty()) {
                heap.push({part.get(), 0});
            }
        }

        const auto match = [&](std::string_view text) {
            return request.text.size() <= text.size() &&
                std::ranges::search(text, request.text, [](unsigned char a, unsigned char b) {
                const auto fold = [](unsigned char c) {
                    return c >= 'A' && c <= 'Z' ? c + 32 : c;
                };
                return fold(a) == fold(b);
            }).begin() != text.end();
        };
        const auto stop = db.stop_token();
        while (!heap.empty()) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto key = heap.top().key();
            const auto it = overrides.find(key);
            const auto *meta = it == overrides.end() ? nullptr : &it->second;
            std::size_t count = 0;
            std::string_view first, preferred;
            bool matches = request.text.empty();
            do {
                auto head = heap.top();
                heap.pop();
                const auto &row = head.part->rows[head.at++];
                const auto name = head.part->pool.substr(row.offset, row.length);
                ++count;
                if (first.empty() || name < first) {
                    first = name;
                }
                if ((!meta || !meta->local_only.contains(name)) && (preferred.empty() || name < preferred)) {
                    preferred = name;
                }
                matches = matches || match(name);
                if (head.at < head.part->rows.size()) {
                    heap.push(head);
                }
            } while (!heap.empty() && heap.top().key() == key);
            const bool manual = meta && !meta->selected.empty();
            if ((request.filter == "manual" && !manual) ||
                (request.filter == "local" && (!meta || !meta->discovered)) ||
                (request.filter == "conflicts" && count < 2)) {
                continue;
            }
            if (!matches && (request.text.size() > 16 || !match(std::format("{:016x}", key)))) {
                continue;
            }
            if (offset > 0) {
                --offset;
                continue;
            }
            if (count == 1) {
                preferred = first;
            }
            output.push_back(
                {key, {manual ? meta->selected : std::string(preferred), std::string(preferred), count, manual}});
            if (output.size() > request.limit) {
                break;
            }
        }
        return true;
    }
    bool update_name_totals(Connection &db, diagnostics::Failure &failure) {
        return db.execute(
            "INSERT OR REPLACE INTO dictionary_totals SELECT 0,count(*),coalesce(sum(n),0),coalesce(sum(n>1),0) FROM (SELECT count(*) n FROM dictionary_entries WHERE source_id=0 GROUP BY key_domain,name_key)",
            failure);
    }

    bool append_name_index(Connection &db, bool full, diagnostics::Failure &failure, std::stop_token stop) {
        if (full && !db.execute("DELETE FROM dictionary_segments", failure)) {
            return false;
        }
        Query input;
        if (!input.prepare(db,
                full
                    ? "SELECT key_domain,name_key,name FROM dictionary_entries WHERE source_id=0 ORDER BY key_domain,name_key,name"
                    : "SELECT key_domain,name_key,name FROM temp.dictionary_added ORDER BY key_domain,name_key,name",
                failure)) {
            return false;
        }
        std::vector<Entry> rows;
        std::string pool, domain;
        for (;;) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = input.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            const bool done = row == sqlite::Step::done;
            if (!rows.empty() &&
                (done || pool.size() >= 32 * 1024 * 1024 || rows.size() >= 524288 || domain != input.text(0))) {
                if (!write_segment(db, domain, rows, pool, failure)) {
                    return false;
                }
                rows.clear();
                pool.clear();
            }
            if (done) {
                return true;
            }
            domain = input.text(0);
            const auto name = input.text(2);
            rows.push_back(
                {input.number(1), static_cast<std::uint32_t>(pool.size()), static_cast<std::uint32_t>(name.size())});
            pool += name;
        }
    }

    bool inspect_name_segments(
        Connection &db, bool cleanup, bool &current, diagnostics::Failure &failure, std::stop_token stop) {
        current = false;
        Query files;
        if (!files.prepare(db, "SELECT token,bytes FROM dictionary_segments", failure)) {
            return false;
        }
        const auto root = directory(db);
        std::set<std::filesystem::path> active;
        for (;;) {
            const auto row = files.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            std::error_code ec;
            const auto token = files.text(0);
            if (token.size() != 32 || token.find_first_not_of("0123456789abcdef") != std::string::npos ||
                std::filesystem::file_size(root / (token + ".qni"), ec) != files.number(1) || ec) {
                std::int64_t legacy;
                if (!sqlite::read_scalar(db,
                        "SELECT count(*) FROM sqlite_schema WHERE name='dictionary_entries' AND type='table'",
                        legacy,
                        failure)) {
                    return false;
                }
                if (!legacy) {
                    return invalid(failure);
                }
                return !cleanup || append_name_index(db, true, failure, stop);
            }
            active.insert(root / (token + ".qni"));
        }
        // 读快照只识别遗留段，取得写事务后重新读取清单才允许清理。
        std::error_code error;
        for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
            const auto path = it->path();
            const auto token = path.stem().wstring();
            if (path.extension() == L".qni" && token.size() == 32 &&
                token.find_first_not_of(L"0123456789abcdef") == std::wstring::npos && !active.contains(path) &&
                it->is_regular_file(error)) {
                if (!cleanup) {
                    return true;
                }
                std::error_code ignored;
                std::filesystem::remove(path, ignored);
            }
        }
        current = true;
        return true;
    }

    bool prepare_name_index(Connection &db,
        std::span<const names::DictionaryFile> rules,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::int64_t ready;
        if (!sqlite::read_scalar(db, "SELECT EXISTS(SELECT 1 FROM dictionary_totals)", ready, failure)) {
            return false;
        }
        if (ready) {
            bool current;
            return inspect_name_segments(db, true, current, failure, stop);
        }
        // id 0 在迁移期间暂存共享候选。旧来源的清单仍用于同步，不再拥有候选的生命周期。
        if (!db.execute(R"sql(
 INSERT OR IGNORE INTO dictionary_sources(id,repository,branch,content_revision) VALUES(0,'','','internal');
 CREATE TEMP TABLE migrated_variants AS SELECT * FROM dictionary_variants;
 DELETE FROM dictionary_variants;
 DROP INDEX IF EXISTS dictionary_text_lookup;
 )sql",
                failure)) {
            return false;
        }
        Query old, insert;
        if (!old.prepare(db,
                "SELECT key_domain,name_key,name,selected FROM dictionary_entries WHERE source_id<>0 ORDER BY source_id,key_domain,name_key,name",
                failure) ||
            !insert.prepare(db, "INSERT OR IGNORE INTO dictionary_entries VALUES(0,?,?,?,0)", failure)) {
            return false;
        }
        const auto rule24 = std::ranges::find(rules, "native:24:asset", &names::DictionaryFile::domain);
        const auto rule25 = std::ranges::find(rules, "asset", &names::DictionaryFile::domain);
        for (;;) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = old.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            auto domain = old.text(0);
            const auto key = old.number(1);
            const auto name = old.text(2);
            const auto rule = std::ranges::find(rules, domain, &names::DictionaryFile::domain);
            if (rule != rules.end() && rule->hash_name && rule->hash_name(name) != key) {
                failure = {"invalid_name_key", "Existing name does not match the registered hash rule"};
                return false;
            }
            if (domain == "native:24:asset" && rule25 != rules.end() && rule25->hash_name(name) == key) {
                domain = "asset";
            }
            if (domain == "asset" && rule24 != rules.end() && rule24->hash_name(name) != key) {
                domain = "asset:25";
            }
            if (!insert.bind(1, domain, failure) || !insert.bind(2, key, failure) || !insert.bind(3, name, failure) ||
                insert.step(failure) == sqlite::Step::failed || !insert.reset(failure)) {
                return false;
            }
            if (old.number(3)) {
                Query choice;
                if (!choice.prepare(db,
                        "UPDATE OR IGNORE dictionary_entries SET selected=1 WHERE source_id=0 AND key_domain=? AND name_key=? AND name=?",
                        failure) ||
                    !choice.bind(1, domain, failure) || !choice.bind(2, key, failure) ||
                    !choice.bind(3, name, failure) || choice.step(failure) == sqlite::Step::failed) {
                    return false;
                }
            }
        }
        return db.execute(R"sql(
 INSERT OR IGNORE INTO dictionary_discoveries
 SELECT 0,m.key_domain,d.name_key,d.name,d.upstream,d.method,d.asset_id,d.revision
 FROM dictionary_discoveries d JOIN dictionary_entries m ON m.source_id=0 AND m.name_key=d.name_key AND m.name=d.name
 AND (m.key_domain=d.key_domain OR (m.key_domain='asset' AND d.key_domain='native:24:asset') OR (m.key_domain='asset:25' AND d.key_domain='asset'))
 WHERE d.source_id<>0;
 DELETE FROM dictionary_entries WHERE source_id<>0;
 INSERT OR IGNORE INTO dictionary_variants
 SELECT 0,v.key_domain,v.name_key,v.name,v.parent_domain,v.parent_key,v.parent_name FROM temp.migrated_variants v
 WHERE EXISTS(SELECT 1 FROM dictionary_entries e WHERE e.source_id=0 AND (e.key_domain,e.name_key,e.name)=(v.parent_domain,v.parent_key,v.parent_name));
 DROP TABLE temp.migrated_variants;
 INSERT OR IGNORE INTO dictionary_variant_states
 SELECT 0,'internal',v.rules FROM dictionary_variant_states v JOIN dictionary_sources s ON v.source_id=s.id
 WHERE v.content_revision=s.content_revision AND (SELECT count(*) FROM dictionary_sources WHERE id<>0)=1;
 DELETE FROM dictionary_variant_states WHERE source_id<>0;
 UPDATE dictionary_sources SET generation=generation+1;
 )sql",
                   failure) &&
            update_name_totals(db, failure) && append_name_index(db, true, failure, stop);
    }

    bool publish_name_views(Connection &db, diagnostics::Failure &failure) {
        std::int64_t legacy;
        if (!sqlite::read_scalar(db,
                "SELECT count(*) FROM sqlite_schema WHERE name='dictionary_entries' AND type='table'",
                legacy,
                failure)) {
            return false;
        }
        if (!legacy) {
            return true;
        }
        // 对照全部旧行，校验通过才在同一事务内将三个表换成只读视图。
        std::int64_t mismatch;
        if (!sqlite::read_scalar(db,
                R"sql(
            SELECT (SELECT count(*) FROM dictionary_entries)<>(SELECT coalesce(sum(records),0) FROM dictionary_segments)
            OR EXISTS(SELECT 1 FROM dictionary_binary b WHERE NOT EXISTS(
                SELECT 1 FROM dictionary_entries e WHERE e.source_id=0 AND e.key_domain=b.key_domain AND e.name_key=b.name_key AND e.name=b.name))
        )sql",
                mismatch,
                failure)) {
            return false;
        }
        if (mismatch) {
            return invalid(failure);
        }
        return db.execute(R"sql(
 INSERT INTO dictionary_choices SELECT e.key_domain,e.name_key,b.token,b.position FROM dictionary_entries e
 CROSS JOIN dictionary_binary b ON b.key_domain=e.key_domain AND b.name_key=e.name_key AND b.name=e.name WHERE e.selected=1;
 INSERT INTO dictionary_evidence SELECT e.key_domain,e.name_key,b.token,b.position,e.upstream,e.method,e.asset_id,e.revision
 FROM dictionary_discoveries e CROSS JOIN dictionary_binary b ON b.key_domain=e.key_domain AND b.name_key=e.name_key AND b.name=e.name;
 DELETE FROM dictionary_variant_states;
 DROP TABLE dictionary_variants;
 DROP TABLE dictionary_discoveries;
 DROP TABLE dictionary_entries;
 CREATE VIEW dictionary_entries AS SELECT 0 source_id,b.key_domain,b.name_key,b.name,c.token IS NOT NULL AS selected
 FROM dictionary_binary b LEFT JOIN dictionary_choices c ON c.key_domain=b.key_domain AND c.name_key=b.name_key AND c.token=b.token AND c.position=b.position;
 CREATE VIEW dictionary_discoveries AS SELECT 0 source_id,e.key_domain,e.name_key,b.name,e.upstream,e.method,e.asset_id,e.revision
 FROM dictionary_evidence e CROSS JOIN dictionary_binary b ON b.token=e.token AND b.position=e.position;
 CREATE VIEW dictionary_variants AS SELECT 0 source_id,v.key_domain,v.name_key,
 substr(b.name,1,length(b.name)-v.trim_length)||v.suffix AS name,b.key_domain parent_domain,b.name_key parent_key,b.name parent_name
 FROM dictionary_derivations v CROSS JOIN dictionary_binary b ON b.token=v.token AND b.position=v.position;
 )sql",
            failure);
    }
}
