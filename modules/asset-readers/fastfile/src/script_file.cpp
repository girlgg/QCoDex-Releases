#include <cmath>
#include <algorithm>
#include <string_view>
#include <utility>
#include <qcodex/asset_readers/iw_fastfile/script_file.hpp>
#include <qcodex/asset/data.hpp>
#include <qcodex/compression/zlib.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <bit>
namespace qcodex::asset_readers::iw_fastfile {
    std::string rawfile_path(std::uint32_t key) {
        for (const std::string_view extension : {".atr",
                 ".lua",
                 ".luac",
                 ".gsc",
                 ".csv",
                 ".ddl",
                 ".hkt",
                 ".js",
                 ".css",
                 ".html",
                 ".json",
                 ".cfg",
                 ".tif",
                 ".bin",
                 ".png",
                 ".ttf",
                 ".txt",
                 ".news",
                 ".arena",
                 ".recipe",
                 ".vision",
                 ".vdef",
                 ".svg",
                 ".jpg",
                 ".dat",
                 ".graph"}) {
            std::uint32_t hash = 0x811c9dc5;
            for (unsigned char c : extension) {
                hash = (hash ^ c) * 0x1000193;
            }
            if (hash == key) {
                return "rawfile" + std::string(extension);
            }
        }
        return "rawfile.bin";
    }

    namespace {
        using V = asset::DataValue;
        using O = V::Object;
        using A = V::Array;
        using Span = std::span<const std::uint8_t>;
        V num(std::uint64_t n) {
            return V{n};
        }
        std::string hex(Span b) {
            static constexpr char digits[] = "0123456789abcdef";
            std::string s;
            s.reserve(b.size() * 2);
            for (auto c : b) {
                s += digits[c >> 4];
                s += digits[c & 15];
            }
            return s;
        }
        V text(Span bytes) {
            std::string s(bytes.begin(), bytes.end());
            if (s.find('\0') != std::string::npos || !io::valid_utf8(s)) {
                return V{O{{"rawBytesHex", V{hex(bytes)}}}};
            }
            return V{std::move(s)};
        }
        std::uint64_t word(Span s) {
            std::uint64_t n = 0;
            for (auto it = s.rbegin(); it != s.rend(); ++it) {
                n = n * 256 + *it;
            }
            return n;
        }
        V key(Span b) {
            return V{std::format("0x{:016x}", word(b))};
        }
        /// @brief 每个原型只访问自己的长度前缀限定的范围。错误粘滞，外层不发布截断值。
        struct Cursor {
            Span bytes;
            bool old = false;
            bool ok = true;
            Span take(std::size_t n) {
                if (!ok || n > bytes.size()) {
                    ok = false;
                    return {};
                }
                auto part = bytes.first(n);
                bytes = bytes.subspan(n);
                return part;
            }
            std::uint64_t u(std::size_t n = 1) {
                return word(take(n));
            }
            std::uint64_t leb(unsigned bits = 32) {
                std::uint64_t n = 0;
                for (unsigned shift = 0; shift <= 28; shift += 7) {
                    auto b = u();
                    n |= (b & 127) << shift;
                    if (b < 128) {
                        if (n >> bits) {
                            ok = false;
                        }
                        return n;
                    }
                }
                ok = false;
                return 0;
            }
        };
        /// @brief FF24 本地 VM 的 BCDEF 顺序。FF25 在 GSET 后新增两个槽，保留未命名操作数。
        std::string_view opcode(unsigned op, bool newer) {
            static constexpr std::string_view names[] = {"ISLT",
                "ISGE",
                "ISLE",
                "ISGT",
                "ISEQV",
                "ISNEV",
                "ISEQS",
                "ISNES",
                "ISEQN",
                "ISNEN",
                "ISEQP",
                "ISNEP",
                "ISTC",
                "ISFC",
                "IST",
                "ISF",
                "ISTYPE",
                "ISNUM",
                "MOV",
                "NOT",
                "UNM",
                "LEN",
                "ADDVN",
                "SUBVN",
                "MULVN",
                "DIVVN",
                "MODVN",
                "ADDNV",
                "SUBNV",
                "MULNV",
                "DIVNV",
                "MODNV",
                "ADDVV",
                "SUBVV",
                "MULVV",
                "DIVVV",
                "MODVV",
                "POW",
                "CAT",
                "KSTR",
                "KHASH",
                "KCDATA",
                "KSHORT",
                "KNUM",
                "KPRI",
                "KNIL",
                "UGET",
                "USETV",
                "USETS",
                "USETN",
                "USETP",
                "UCLO",
                "FNEW",
                "TNEW",
                "TDUP",
                "GGET",
                "GSET",
                "TGETV",
                "TGETS",
                "TGETB",
                "TGETR",
                "TSETV",
                "TSETS",
                "TSETB",
                "TSETM",
                "TSETR",
                "CALLM",
                "CALL",
                "CALLMT",
                "CALLT",
                "ITERC",
                "ITERN",
                "VARG",
                "ISNEXT",
                "RETM",
                "RET",
                "RET0",
                "RET1",
                "FORI",
                "JFORI",
                "FORL",
                "IFORL",
                "JFORL",
                "ITERL",
                "IITERL",
                "JITERL",
                "LOOP",
                "ILOOP",
                "JLOOP",
                "JMP",
                "BNOT",
                "BAND",
                "BOR",
                "BXOR",
                "BSHL",
                "BSHR",
                "BSAR",
                "FUNCF",
                "IFUNCF",
                "JFUNCF",
                "FUNCV",
                "IFUNCV",
                "JFUNCV",
                "FUNCC",
                "FUNCCW"};
            if (newer && op >= 57) {
                if (op < 59) {
                    return op == 57 ? "OP57" : "OP58";
                }
                op -= 2;
            }
            return op < std::size(names) ? names[op] : "UNKNOWN";
        }
        V numeric(std::uint64_t bits) {
            const auto d = std::bit_cast<double>(bits);
            if (std::isfinite(d)) {
                return V{d};
            }
            return V{std::format("bits:0x{:016x}", bits)};
        }
        /// @brief FF24 06190060 / 0618fb30 分别读高低字及类型。FF25 高位标志省略后续八字节，下一字节属于下一字段。
        V hash_constant(Cursor &r) {
            if (r.old) {
                const auto high = r.leb();
                const auto bits = (high << 32) | r.leb();
                return V{O{{"hash", V{std::format("0x{:016x}", bits)}}, {"hashType", num(r.leb())}}};
            }
            const auto desc = r.u();
            O obj{{"hashType", num(desc & 127)}, {"descriptor", num(desc)}};
            if (!(desc & 128)) {
                obj.push_back({"hash", key(r.take(8))});
            }
            return V{std::move(obj)};
        }
        V table_value(Cursor &r) {
            const auto tag = r.leb();
            switch (tag) {
            case 0:
                return V{};
            case 1:
                return V{false};
            case 2:
                return V{true};
            case 3:
                return V{std::int64_t(std::int32_t(r.leb()))};
            case 4: {
                const auto low = r.leb();
                return numeric(low | (r.leb() << 32));
            }
            case 5:
                return hash_constant(r);
            default:
                return text(r.take(tag - 6));
            }
        }
        /// @brief 解析反向常量池和后序子原型索引。
        bool constants(Cursor &r, std::size_t count, A &gc, std::vector<std::size_t> &stack, std::size_t &budget) {
            while (gc.size() < count && r.ok) {
                const auto tag = r.leb();
                if (tag >= 6) {
                    gc.push_back(text(r.take(tag - 6)));
                } else if (tag == 4) {
                    gc.push_back(hash_constant(r));
                } else if (tag == 0) {
                    if (stack.empty()) {
                        return false;
                    }
                    gc.push_back(V{O{{"child", num(stack.back())}}});
                    stack.pop_back();
                } else if (tag == 1) {
                    const auto n = r.leb(), m = r.leb();
                    if (n + 2 * m > budget) {
                        return false;
                    }
                    budget -= n + 2 * m;
                    A array, entries;
                    for (std::size_t i = 0; i < n && r.ok; ++i) {
                        array.push_back(table_value(r));
                    }
                    for (std::size_t i = 0; i < m && r.ok; ++i) {
                        entries.push_back(V{O{{"key", table_value(r)}, {"item", table_value(r)}}});
                    }
                    gc.push_back(V{O{{"array", V{std::move(array)}}, {"entries", V{std::move(entries)}}}});
                } else {
                    return false;
                }
            }
            return r.ok;
        }
        bool lua(Span b, O &fields, std::string &listing, std::stop_token stop) {
            if (b.size() < 6 || b[0] != 27 || b[1] != 'L' || b[2] != 'J' || (b[3] != 0x83 && b[3] != 0x84)) {
                return false;
            }
            Cursor chunk{b.subspan(4)};
            const auto flags = chunk.leb();
            if (flags & 1) {
                return false;
            }
            fields.push_back({"version", num(b[3])});
            fields.push_back({"flags", num(flags)});
            if (!(flags & 0x12)) {
                fields.push_back({"name", text(chunk.take(chunk.leb()))});
            }
            std::vector<std::size_t> stack;
            A protos;
            std::size_t budget = 1000000;
            while (chunk.ok && !stop.stop_requested()) {
                const auto size = chunk.leb();
                if (!size) {
                    break;
                }
                const auto offset = b.size() - chunk.bytes.size();
                Cursor r{chunk.take(size), b[3] == 0x83};
                const auto pf = r.u(), params = r.u(), frame = r.u(), uv = r.u(), gc = r.leb(), kn = r.leb(),
                           bc = r.leb();
                const auto debug = (flags & 2) ? 0 : r.leb();
                const auto first = debug ? r.leb() : 0, lines = debug ? r.leb() : 0;
                const auto cost = 1 + uv + gc + kn + bc;
                if (!r.ok || cost > budget || bc * 4 > r.bytes.size()) {
                    return false;
                }
                budget -= cost;
                A instructions, upvalues, pool, numbers;
                listing +=
                    std::format("\n.proto {} offset=0x{:x} params={} frame={}\n", protos.size(), offset, params, frame);
                for (std::size_t i = 0; i < bc; ++i) {
                    const auto w = r.u(4);
                    const auto line = std::format("{:06} {:08x} {:8} A={} B={} C={} D={}",
                        i,
                        w,
                        opcode(unsigned(w & 255), b[3] == 0x84),
                        (w >> 8) & 255,
                        w >> 24,
                        (w >> 16) & 255,
                        w >> 16);
                    instructions.push_back(V{line});
                    listing += line;
                    listing += '\n';
                }
                for (std::size_t i = 0; i < uv && r.ok; ++i) {
                    upvalues.push_back(num(r.u(2)));
                }
                if (!constants(r, gc, pool, stack, budget)) {
                    return false;
                }
                for (std::size_t i = 0; i < kn && r.ok; ++i) {
                    const auto value = r.leb(33);
                    numbers.push_back((value & 1) ? numeric((value >> 1) | (r.leb() << 32))
                                                  : V{std::int64_t(std::int32_t(value >> 1))});
                }
                auto dbg = r.take(debug);
                if (!r.ok || !r.bytes.empty()) {
                    return false;
                }
                stack.push_back(protos.size());
                protos.push_back(V{O{{"offset", num(offset)},
                    {"size", num(size)},
                    {"flags", num(pf)},
                    {"parameters", num(params)},
                    {"frame", num(frame)},
                    {"firstLine", num(first)},
                    {"lines", num(lines)},
                    {"instructions", V{std::move(instructions)}},
                    {"upvalues", V{std::move(upvalues)}},
                    {"constants", V{std::move(pool)}},
                    {"numbers", V{std::move(numbers)}},
                    {"debugHex", V{hex(dbg)}}}});
            }
            if (!chunk.ok || !chunk.bytes.empty() || stack.size() != 1) {
                return false;
            }
            fields.push_back({"root", num(stack.back())});
            fields.push_back({"prototypes", V{std::move(protos)}});
            return true;
        }

        /// @brief FF25 A5C98B0 / A5C9190 / A5CA630 / A5CBB30 的相对表。
        /// @note 1A 的 A856610 也按 40 字节步长读 +1C。1C 以实物核对表边界，8B 的入口和字符串槽不同。
        bool gsc(Span b, O &fields, std::string &listing, std::stop_token stop) {
            if (b.size() < 88 || word(b.first(8)) >> 8 != 0x0a0d435347ull) {
                return false;
            }
            const bool old = b[0] == 0x8b;
            if (old ? b.size() < 96 : (b[0] != 0x1a && b[0] != 0x1b && b[0] != 0x1c)) {
                return false;
            }
            auto u16 = [&](std::size_t at) {
                return word(b.subspan(at, 2));
            };
            auto u32 = [&](std::size_t at) {
                return word(b.subspan(at, 4));
            };
            const auto code = u32(0x34), size = u32(0x38);
            if (code + size > b.size() || code + size != u32(0x40)) {
                return false;
            }
            fields.push_back({"version", num(b[0])});
            fields.push_back({"module", key(b.subspan(8, 8))});
            fields.push_back({"headerHex", V{hex(b.first(old ? 96 : 88))}});
            fields.push_back({"codeOffset", num(code)});
            fields.push_back({"codeSize", num(size)});
            fields.push_back({"codeDecoded", V{false}});
            listing =
                std::format("GSC {:02x} module {:016x} code {:x}+{:x}\n", b[0], word(b.subspan(8, 8)), code, size);
            struct Table {
                const char *name;
                unsigned count, offset, width;
            };
            const Table tables[] = {{"includes", 0x20, 0x50, 8},
                {"exports", 0x18, 0x40, 40},
                {"imports", 0x1e, 0x4c, 24},
                {"strings", old ? 0x24u : 0x22u, old ? 0x58u : 0x54u, 8},
                {"relocations", 0x1a, 0x44, 16}};
            std::size_t budget = 1000000;
            for (auto t : tables) {
                const auto count = u16(t.count);
                auto pos = u32(t.offset);
                if (count && pos + count * t.width > b.size()) {
                    return false;
                }
                A rows;
                for (std::size_t i = 0; i < count; ++i) {
                    if (stop.stop_requested() || pos + t.width > b.size()) {
                        return false;
                    }
                    auto row = b.subspan(pos, t.width);
                    O entry{{"offset", num(pos)}};
                    listing += std::format("{:08x} {} {}", pos, t.name, hex(row));
                    pos += t.width;
                    if (t.offset == 0x50) {
                        entry.push_back({"module", key(row)});
                    } else if (t.offset == 0x40) {
                        const auto at = word(row.subspan(old ? 32 : 28, 4));
                        if (at < code || at >= code + size) {
                            return false;
                        }
                        entry.push_back({"key", key(row.first(8))});
                        entry.push_back({"namespaceKey", key(row.subspan(8, 8))});
                        entry.push_back({"entry", num(at)});
                        entry.push_back({"flags", num(row[old ? 37 : 33])});
                        entry.push_back({"recordHex", V{hex(row)}});
                        listing += std::format(" entry=0x{:x}", at);
                    } else if (t.offset == 0x44) {
                        entry.push_back({"recordHex", V{hex(row)}});
                    } else {
                        const bool call = t.offset == 0x4c;
                        const auto refs = call ? word(row.subspan(16, 2)) : row[4];
                        if (refs > budget || pos + refs * 4 > b.size()) {
                            return false;
                        }
                        budget -= refs;
                        if (call) {
                            entry.push_back({"key", key(row.first(8))});
                            entry.push_back({"namespaceKey", key(row.subspan(8, 8))});
                            entry.push_back({"descriptor", num(row[18])});
                            entry.push_back({"flags", num(row[19])});
                        } else {
                            const auto value_offset = word(row.first(4));
                            if (value_offset >= b.size()) {
                                return false;
                            }
                            entry.push_back({"valueOffset", num(value_offset)});
                            entry.push_back({"type", num(row[5])});
                        }
                        A locations;
                        for (std::size_t n = 0; n < refs; ++n) {
                            const auto ref = u32(pos);
                            if (ref >= b.size()) {
                                return false;
                            }
                            locations.push_back(num(ref));
                            listing += std::format(" 0x{:x}", ref);
                            pos += 4;
                        }
                        entry.push_back({"references", V{std::move(locations)}});
                    }
                    listing += '\n';
                    rows.push_back(V{std::move(entry)});
                }
                fields.push_back({t.name, V{std::move(rows)}});
            }
            return true;
        }
    }
    bool project_file(asset::SourceRecord &record,
        FileStorage storage,
        Span stored,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using Kind = FileStorage::Kind;
        auto file = std::make_shared<asset::DecodedFile>();
        const bool raw = storage.kind == Kind::raw;
        const bool script = storage.kind == Kind::lua;
        constexpr std::size_t limit = 128u << 20;
        if (stored.size() > limit || storage.plain > limit) {
            failure = {"resource_limit", "File exceeds decoded file budget"};
            return false;
        }
        const bool packed =
            storage.compressed || (script && stored.size() >= 2 && stored[0] == 0x78 && (0x7800 + stored[1]) % 31 == 0);
        if (packed) {
            if (raw) {
                if (!compression::decode_zlib(stored, storage.plain, file->bytes, failure, stop)) {
                    return false;
                }
            } else if (!compression::decode_zlib_bounded(stored, limit, file->bytes, failure, stop)) {
                return false;
            }
        } else {
            if (raw &&
                (stored.size() < storage.plain || stored.size() - storage.plain > 1 ||
                    (stored.size() > storage.plain && stored.back() != 0))) {
                failure = {"rawfile_length", "RawFile terminator or length mismatch"};
                return false;
            }
            const auto bytes = raw ? stored.first(storage.plain) : stored;
            file->bytes.assign(bytes.begin(), bytes.end());
        }
        Span b = file->bytes;
        file->extension = raw           ? rawfile_path(storage.key).substr(8)
            : script                    ? "luac"
            : storage.kind == Kind::gsc ? "gscbin"
                                        : "gscgdb";
        O fields{{"format", V{file->extension}},
            {"storedBytes", num(stored.size())},
            {"compressed", V{packed}},
            {"decodedBytes", num(b.size())}};
        if (storage.kind == Kind::debug) {
            record.data_partial = true;
        }
        if (raw || storage.kind == Kind::debug) {
            if (raw) {
                fields.push_back({"extensionHash", num(storage.key)});
            }
            std::string_view view =
                b.empty() ? std::string_view{} : std::string_view(reinterpret_cast<const char *>(b.data()), b.size());
            if (raw && view.find('\0') == view.npos && io::valid_utf8(view)) {
                fields.push_back({"text", V{std::string(view)}});
            } else {
                fields.push_back({"prefixHex", V{hex(b.first(std::min<std::size_t>(4096, b.size())))}});
                fields.push_back({"truncated", V{b.size() > 4096}});
            }
        } else {
            O structure;
            const bool parsed =
                script ? lua(b, structure, file->listing, stop) : gsc(b, structure, file->listing, stop);
            if (!parsed) {
                file->listing.clear();
                fields.push_back({"prefixHex", V{hex(b.first(std::min<std::size_t>(64, b.size())))}});
                record.data_partial = true;
            } else {
                fields.push_back({"structure", V{std::move(structure)}});
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        fields.push_back({"partial", V{record.data_partial}});
        record.decoded_file = std::move(file);
        record.data = std::make_shared<const V>(V{std::move(fields)});
        return true;
    }
}
