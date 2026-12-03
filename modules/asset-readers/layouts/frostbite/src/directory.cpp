#include "directory.hpp"
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <cctype>
#include <tuple>
#include <format>
#include <set>

namespace qcodex::asset_readers::frostbite {
    namespace {
        using Bytes = std::vector<std::uint8_t>;
        using View = std::span<const std::uint8_t>;
        bool invalid(diagnostics::Failure &failure, std::string message) {
            failure = {"invalid_frostbite_directory", std::move(message)};
            return false;
        }
        /** @brief 有界原生字节游标；大小端由字段显式选择，不借用宿主结构布局。 */
        struct Cursor {
            View bytes;
            std::size_t at = 0;
            diagnostics::Failure &failure;
            bool take(std::size_t count, View &output) {
                if (at > bytes.size() || count > bytes.size() - at) {
                    return invalid(failure, "Directory field exceeds its input");
                }
                output = bytes.subspan(at, count);
                at += count;
                return true;
            }
            bool number(std::size_t width, std::uint64_t &output, bool big = false) {
                View input;
                if (!take(width, input)) {
                    return false;
                }
                output = 0;
                for (std::size_t n = 0; n < width; ++n) {
                    output |= std::uint64_t(input[n]) << (8 * (big ? width - n - 1 : n));
                }
                return true;
            }
            bool varint(std::uint64_t &output) {
                output = 0;
                for (unsigned shift = 0; shift < 35; shift += 7) {
                    std::uint64_t word;
                    if (!number(1, word)) {
                        return false;
                    }
                    output |= (word & 127) << shift;
                    if (!(word & 128)) {
                        return true;
                    }
                }
                return invalid(failure, "Layout integer exceeds its encoding");
            }
            bool text(std::string &output) {
                if (at > bytes.size()) {
                    return invalid(failure, "String starts outside its input");
                }
                const auto end = std::find(bytes.begin() + at, bytes.end(), 0);
                if (end == bytes.end()) {
                    return invalid(failure, "Directory string is not terminated");
                }
                output.assign(reinterpret_cast<const char *>(bytes.data() + at), end - (bytes.begin() + at));
                at = static_cast<std::size_t>(end - bytes.begin()) + 1;
                return true;
            }
        };
        std::string hex(View bytes) {
            constexpr char digits[] = "0123456789abcdef";
            std::string result;
            result.reserve(bytes.size() * 2);
            for (auto byte : bytes) {
                result += digits[byte >> 4];
                result += digits[byte & 15];
            }
            return result;
        }
        bool read(const io::ReadOnlyFile &file,
            std::uint64_t offset,
            std::size_t length,
            Bytes &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<std::byte> bytes;
            if (!file.read_bytes(offset, length, bytes, failure, stop)) {
                return false;
            }
            output.resize(bytes.size());
            std::memcpy(output.data(), bytes.data(), bytes.size());
            QCODEX_MEASURE_COUNT(Frostbite::DirectoryReadBytes, bytes.size());
            return true;
        }
        bool open_file(const std::filesystem::path &path,
            std::shared_ptr<const io::ReadOnlyFile> &output,
            diagnostics::Failure &failure) {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, failure)) {
                return false;
            }
            output = std::make_shared<io::ReadOnlyFile>(std::move(file));
            return true;
        }
        bool whole_directory(
            const io::ReadOnlyFile &file, Bytes &output, diagnostics::Failure &failure, std::stop_token stop) {
            if (file.opened_observation().size > (256u << 20)) {
                failure = {"resource_limit", "Frostbite directory exceeds the 256 MiB single-input budget"};
                return false;
            }
            if (!read(file, 0, static_cast<std::size_t>(file.opened_observation().size), output, failure, stop)) {
                return false;
            }
            if (output.size() < 556 ||
                !std::equal(
                    output.begin(), output.begin() + 4, std::array<std::uint8_t, 4>{0, 0xd1, 0xce, 1}.begin())) {
                return invalid(failure, "Unsupported Frostbite TOC wrapper");
            }
            return true;
        }
        bool layout(View bytes, std::map<std::int32_t, std::string> &output, diagnostics::Failure &failure) {
            Cursor cursor{bytes, 556, failure};
            std::string pending;
            while (cursor.at < bytes.size()) {
                std::uint64_t tag;
                if (!cursor.number(1, tag)) {
                    return false;
                }
                const auto kind = tag & 127;
                std::string name;
                if (tag && tag < 128 && !cursor.text(name)) {
                    return false;
                }
                std::uint64_t value = 0;
                View raw;
                switch (kind) {
                case 0:
                    break;
                case 1:
                case 2:
                case 10:
                    if (!cursor.varint(value) || value > bytes.size() - cursor.at) {
                        return invalid(failure, "Layout container exceeds its input");
                    }
                    break;
                case 6:
                    if (!cursor.number(1, value)) {
                        return false;
                    }
                    break;
                case 7:
                    if (!cursor.varint(value) || !cursor.take(static_cast<std::size_t>(value), raw)) {
                        return false;
                    }
                    if (name == "installBundle") {
                        if (raw.empty() || raw.back()) {
                            return invalid(failure, "Installation bundle path is not terminated");
                        }
                        pending.assign(reinterpret_cast<const char *>(raw.data()), raw.size() - 1);
                    }
                    break;
                case 8:
                    if (!cursor.number(4, value)) {
                        return false;
                    }
                    if (name == "persistentIndex" && !pending.empty()) {
                        const auto path = std::filesystem::u8path(pending).lexically_normal();
                        if (pending.empty() || path.is_absolute() || *path.begin() == L"..") {
                            return invalid(failure, "Installation bundle has no safe relative path");
                        }
                        const auto key = static_cast<std::int32_t>(value);
                        if (const auto found = output.find(key); found != output.end() && found->second != pending) {
                            return invalid(failure, "Installation bundle index is ambiguous");
                        }
                        output[key] = pending;
                    }
                    break;
                case 9:
                case 12:
                    if (!cursor.take(8, raw)) {
                        return false;
                    }
                    break;
                case 11:
                    if (!cursor.take(4, raw)) {
                        return false;
                    }
                    break;
                case 15:
                    if (!cursor.take(16, raw)) {
                        return false;
                    }
                    break;
                case 16:
                    if (!cursor.take(20, raw)) {
                        return false;
                    }
                    break;
                case 19:
                case 20:
                    if (!cursor.varint(value) || !cursor.take(static_cast<std::size_t>(value), raw)) {
                        return false;
                    }
                    break;
                default:
                    return invalid(failure, "Unsupported layout field kind " + std::to_string(kind));
                }
            }
            return true;
        }
        struct Location {
            std::string cas;
            std::uint64_t offset = 0, size = 0;
        };
        /** @brief TOC 的 location 复用只在同一顺序输入中有效；不按文件遍历顺序选择 CAS。 */
        struct Locations {
            const DirectoryInputs &inputs;
            std::string current;
            bool next(Cursor &cursor, std::uint8_t flag, Location &output) {
                std::uint64_t unused, bundle, cas, offset, size;
                if (flag) {
                    if (!cursor.number(2, unused, true) || !cursor.number(4, bundle, true) ||
                        !cursor.number(2, cas, true)) {
                        return false;
                    }
                    const auto found = inputs.install_bundles.find(static_cast<std::int32_t>(bundle));
                    if (found == inputs.install_bundles.end()) {
                        return invalid(cursor.failure, "TOC references an unknown installation bundle");
                    }
                    current = found->second + std::format("/cas_{:02d}.cas", cas);
                    std::ranges::replace(current, '\\', '/');
                    std::ranges::transform(current, current.begin(), [](unsigned char c) {
                        return static_cast<char>(std::tolower(c));
                    });
                }
                if (current.empty() || !cursor.number(4, offset, true) || !cursor.number(4, size, true) ||
                    offset > INT32_MAX || size > INT32_MAX) {
                    return invalid(cursor.failure, "Invalid CAS location or reuse before its declaration");
                }
                output = {current, offset, size};
                return true;
            }
        };
        struct Group {
            std::size_t index = 0;
            View flags;
            Cursor locations;
        };
        bool header(View bytes, std::array<std::uint64_t, 15> &output, diagnostics::Failure &failure) {
            Cursor cursor{bytes, 556, failure};
            for (auto &value : output) {
                if (!cursor.number(4, value, true) || value > INT32_MAX) {
                    return invalid(failure, "Invalid TOC table header");
                }
            }
            return true;
        }
        bool group(View bytes,
            const std::array<std::uint64_t, 15> &header,
            std::size_t index,
            Group &output,
            diagnostics::Failure &failure) {
            Cursor row{bytes, static_cast<std::size_t>(556 + header[1] + index * 16), failure};
            std::uint64_t value = 0;
            for (unsigned n = 0; n < 4; ++n) {
                if (!row.number(4, value, true)) {
                    return false;
                }
            }
            Cursor settings{bytes, static_cast<std::size_t>(556 + value), failure};
            std::array<std::uint64_t, 5> fields{};
            for (auto &field : fields) {
                if (!settings.number(4, field, true) || field > INT32_MAX) {
                    return invalid(failure, "Invalid bundle settings");
                }
            }
            Cursor flags{bytes, static_cast<std::size_t>(556 + value + fields[2]), failure};
            View raw;
            if (!flags.take(static_cast<std::size_t>(fields[3]), raw) || raw.empty()) {
                return invalid(failure, "Bundle has no header location");
            }
            output.index = index;
            output.flags = raw;
            output.locations.at = static_cast<std::size_t>(556 + value + fields[4]);
            return true;
        }
        bool chunk_locations(View bytes,
            const std::array<std::uint64_t, 15> &head,
            Locations &locations,
            const std::function<bool(View, const Location &, std::size_t)> &sink,
            diagnostics::Failure &failure) {
            Cursor entries{bytes, static_cast<std::size_t>(556 + head[4]), failure};
            for (std::size_t n = 0; n < head[5]; ++n) {
                View guid;
                std::uint64_t index;
                if (!entries.take(16, guid) || !entries.number(4, index, true)) {
                    return false;
                }
                Cursor input{bytes, static_cast<std::size_t>(556 + head[6] + (index & 0xffffff) * 4), failure};
                Location location;
                if (!locations.next(input, 1, location) || !sink(guid, location, n)) {
                    return false;
                }
            }
            return true;
        }
        bool physical(const DirectoryInputs &inputs,
            const Location &location,
            std::vector<asset::SourceLocation> &output,
            diagnostics::Failure &failure) {
            const auto found = inputs.cas_files.find(location.cas);
            if (found == inputs.cas_files.end()) {
                return invalid(failure, "TOC location has no installed CAS candidate: " + location.cas);
            }
            for (auto slot : found->second) {
                const auto &file = *inputs.files.at(slot);
                if (location.offset > file.opened_observation().size ||
                    location.size > file.opened_observation().size - location.offset) {
                    return invalid(failure, "CAS location exceeds its physical input");
                }
                output.push_back({slot, location.offset, location.size});
            }
            return true;
        }
    }
    source::FormatDescriptor format_descriptor() {
        return {{"native", "frostbite", "toc-bundle-1"},
            {"source.probe", "source.inspect", "catalog.occurrences"},
            "frostbite-source-1",
            20,
            {}};
    }
    asset::SourceAdapterDescription source_descriptor() {
        asset::SourceAdapterDescription result{
            format_descriptor().identity, "frostbite-source-1", "frostbite-directory-1", "toc-bundle-cas"};
        result.recursive_sources = true;
        return result;
    }
    bool DirectoryInputs::verify(diagnostics::Failure &failure) const {
        for (const auto &file : files) {
            if (!file->verify(failure)) {
                return false;
            }
        }
        return !decoder || decoder->verify(failure);
    }
    bool prepare_inputs(const source::SourceContext &context,
        const std::filesystem::path &path,
        std::shared_ptr<DirectoryInputs> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Frostbite::PrepareDirectoryInputs);
        auto result = std::make_shared<DirectoryInputs>();
        result->root = context.asset_root;
        result->toc = path;
        std::shared_ptr<const io::ReadOnlyFile> toc, layout_file;
        if (!open_file(path, toc, failure) ||
            !open_file(context.asset_root / L"Data" / L"layout.toc", layout_file, failure)) {
            return false;
        }
        result->files = {toc, layout_file};
        Bytes layout_bytes;
        if (!whole_directory(*toc, result->directory, failure, stop) ||
            !whole_directory(*layout_file, layout_bytes, failure, stop) ||
            !layout(layout_bytes, result->install_bundles, failure)) {
            return false;
        }
        // 一次顺序遍历 TOC location 表取得真实依赖；不读取 CAS 载荷，也不保留全部成员数组。
        std::array<std::uint64_t, 15> head{};
        if (!header(result->directory, head, failure)) {
            return false;
        }
        std::set<std::string> required;
        Locations locations{*result};
        for (std::size_t n = 0; n < head[2]; ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            Group current{n, {}, Cursor{result->directory, 0, failure}};
            if (!group(result->directory, head, n, current, failure)) {
                return false;
            }
            for (auto flag : current.flags) {
                Location location;
                if (!locations.next(current.locations, flag, location)) {
                    return false;
                }
                required.insert(location.cas);
            }
        }
        if (!chunk_locations(result->directory, head, locations, [&](View, const Location &location, std::size_t) {
            required.insert(location.cas);
            return true;
        }, failure)) {
            return false;
        }
        std::vector<std::filesystem::directory_entry> files;
        if (!sources::files(context, true, files, failure, stop)) {
            return false;
        }
        for (const auto &file : files) {
            if (!io::filename_equals(file.path().extension(), L".cas")) {
                continue;
            }
            // Layout paths are relative to an actual Data root. Every matching root remains a candidate.
            auto data = file.path().parent_path();
            while (!data.empty() && data != data.root_path() && !io::filename_equals(data.filename(), L"Data")) {
                data = data.parent_path();
            }
            if (data.empty() || data == data.root_path()) {
                continue;
            }
            auto relative = io::path_key(file.path()).lexically_relative(io::path_key(data)).generic_string();
            if (!required.contains(relative)) {
                continue;
            }
            std::shared_ptr<const io::ReadOnlyFile> input;
            if (!open_file(file.path(), input, failure)) {
                return false;
            }
            result->cas_files[relative].push_back(static_cast<std::uint32_t>(result->files.size()));
            result->files.push_back(std::move(input));
        }
        for (const auto &name : required) {
            if (!result->cas_files.contains(name)) {
                return invalid(failure, "Referenced CAS is not installed: " + name);
            }
        }
        const auto description = source_descriptor();
        auto &receipt = result->receipt;
        receipt.identity = description.identity;
        receipt.adapter_revision = description.adapter_revision;
        receipt.reader_revision = description.reader_revision;
        receipt.path = path;
        receipt.format = "frostbite-toc-bundle-cas";
        io::FieldWriter frame;
        frame.text("qcodex.frostbite-file-metadata/1");
        std::vector<source::ObservedFile> observed;
        for (const auto &file : result->files) {
            std::string key;
            if (!io::encode_path(io::path_key(file->path()), key, failure)) {
                return false;
            }
            const auto observation = file->opened_observation().revision_key();
            if (!observation) {
                return invalid(failure, "Physical input has no stable observation");
            }
            frame.text(key);
            frame.text(*observation);
            const auto &metadata = file->opened_observation();
            observed.push_back({file->path(), metadata.size, metadata.modified});
            receipt.components.push_back({file->path(), metadata.size, observation, metadata.modified});
        }
        if (!result->verify(failure)) {
            return false;
        }
        receipt.observation_key = frame.token();
        std::optional<std::string> indexed_revision;
        if (context.indexed_revision &&
            !(*context.indexed_revision)(description.identity,
                description.adapter_revision,
                description.reader_revision,
                observed,
                stop,
                indexed_revision,
                failure)) {
            return false;
        }
        receipt.input_sha256 = indexed_revision ? *indexed_revision : *receipt.observation_key;
        // receipt.lease is attached by the adapter; avoiding a self-owning input cycle.
        output = std::move(result);
        return true;
    }
}

namespace qcodex::asset_readers::frostbite {
    namespace {
        /** @brief 共享 CAS 块目录与有界解压；身份读取只消费覆盖 RIFF / EFIX 字段的块。 */
        class CasReader final {
            struct Block {
                std::uint64_t physical = 0, decoded = 0, size = 0, expected = 0, kind = 0;
            };
            const io::ReadOnlyFile &file;
            std::uint64_t offset, stored_size;
            std::shared_ptr<compression::Oodle> &decoder;
            diagnostics::Failure &failure;
            std::stop_token stop;
            std::vector<Block> blocks;
            std::uint64_t decoded_size = 0;
            std::map<std::size_t, Bytes> cache;
            bool decode(std::size_t index, const Bytes *&output) {
                if (const auto found = cache.find(index); found != cache.end()) {
                    output = &found->second;
                    return true;
                }
                const auto &block = blocks[index];
                Bytes stored, decoded;
                if (!read(file, offset + block.physical, static_cast<std::size_t>(block.size), stored, failure, stop)) {
                    return false;
                }
                QCODEX_MEASURE_COUNT(Frostbite::CasStoredBytes, stored.size());
                if (block.kind == 0) {
                    if (stored.size() != block.expected) {
                        return invalid(failure, "Raw Frostbite CAS block has a different decoded length");
                    }
                    decoded = std::move(stored);
                } else if (block.kind == 17) {
                    if (!decoder) {
                        auto opened = std::make_shared<compression::Oodle>();
                        if (!compression::Oodle::open(*opened, failure, stop)) {
                            return false;
                        }
                        decoder = std::move(opened);
                    }
                    if (!decoder->decompress(
                            stored, static_cast<std::size_t>(block.expected), decoded, failure, stop)) {
                        return false;
                    }
                } else {
                    failure = {"unsupported_compression",
                        "Frostbite CAS block uses unsupported Frostbite compression kind " +
                            std::to_string(block.kind)};
                    return false;
                }
                QCODEX_MEASURE_COUNT(Frostbite::CasDecodedBytes, decoded.size());
                if (cache.size() >= 2) {
                    cache.clear();
                }
                const auto [where, inserted] = cache.emplace(index, std::move(decoded));
                output = &where->second;
                return true;
            }

        public:
            CasReader(const io::ReadOnlyFile &file,
                std::uint64_t offset,
                std::uint64_t stored_size,
                std::shared_ptr<compression::Oodle> &decoder,
                diagnostics::Failure &failure,
                std::stop_token stop)
                : file(file), offset(offset), stored_size(stored_size), decoder(decoder), failure(failure), stop(stop) {
            }
            bool initialize() {
                std::uint64_t physical = 0;
                while (physical < stored_size) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (stored_size - physical < 8) {
                        return invalid(failure, "Truncated Frostbite CAS compression header");
                    }
                    Bytes header;
                    if (!read(file, offset + physical, 8, header, failure, stop)) {
                        return false;
                    }
                    Cursor cursor{header, 0, failure};
                    std::uint64_t expected, packed;
                    if (!cursor.number(4, expected, true) || !cursor.number(4, packed, true)) {
                        return false;
                    }
                    const auto size = packed & 0xfffff;
                    if (size > stored_size - physical - 8 || expected > (16u << 20) ||
                        expected > UINT32_MAX - decoded_size) {
                        return invalid(failure, "Frostbite CAS compression extent exceeds its source or block budget");
                    }
                    blocks.push_back({physical + 8, decoded_size, size, expected, packed >> 24});
                    physical += 8 + size;
                    decoded_size += expected;
                }
                return true;
            }
            std::uint64_t size() const {
                return decoded_size;
            }
            bool range(std::uint64_t at, std::size_t count, Bytes &output) {
                if (at > decoded_size || count > decoded_size - at) {
                    return invalid(failure, "Frostbite range exceeds its decoded source");
                }
                output.clear();
                output.reserve(count);
                while (count) {
                    auto found = std::upper_bound(
                        blocks.begin(), blocks.end(), at, [](std::uint64_t position, const Block &block) {
                        return position < block.decoded;
                    });
                    if (found == blocks.begin()) {
                        return invalid(failure, "Frostbite range has no compression block");
                    }
                    --found;
                    const auto offset = static_cast<std::size_t>(at - found->decoded);
                    const auto take =
                        static_cast<std::size_t>(std::min<std::uint64_t>(count, found->expected - offset));
                    if (!take) {
                        return invalid(failure, "Empty Frostbite CAS block cannot advance the requested field");
                    }
                    const Bytes *decoded;
                    if (!decode(static_cast<std::size_t>(found - blocks.begin()), decoded)) {
                        return false;
                    }
                    output.insert(output.end(), decoded->begin() + offset, decoded->begin() + offset + take);
                    at += take;
                    count -= take;
                }
                return true;
            }
        };
        bool ebx_identity(DirectoryInputs &inputs,
            const asset::SourceLocation &location,
            std::string &guid,
            std::string &type,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            CasReader reader(*inputs.files.at(location.component),
                location.offset,
                location.stored_size,
                inputs.decoder,
                failure,
                stop);
            Bytes header;
            if (!reader.initialize() || !reader.range(0, 20, header)) {
                return false;
            }
            if (std::memcmp(header.data(), "RIFF", 4) || std::memcmp(header.data() + 12, "EBXD", 4) ||
                (std::memcmp(header.data() + 8, "EBX\0", 4) && std::memcmp(header.data() + 8, "EBXS", 4))) {
                return invalid(failure, "Indexed EBX has no supported RIFF identity header");
            }
            Cursor data{header, 16, failure};
            std::uint64_t length;
            if (!data.number(4, length)) {
                return false;
            }
            const auto fix = (20 + length + 1) & ~std::uint64_t{1};
            Bytes fields;
            if (!reader.range(fix, 28, fields) || std::memcmp(fields.data(), "EFIX", 4)) {
                return invalid(failure, "EBX has no EFIX identity chunk");
            }
            Cursor cursor{fields, 4, failure};
            std::uint64_t extent, type_count;
            View raw_guid;
            if (!cursor.number(4, extent) || extent < 24 || !cursor.take(16, raw_guid) ||
                !cursor.number(4, type_count) || type_count > (extent - 24) / 16) {
                return invalid(failure, "Invalid EFIX identity table extent");
            }
            guid = hex(raw_guid);
            const auto types = fix + 28;
            const auto signature_count_at = types + type_count * 16;
            if (!reader.range(signature_count_at, 4, fields)) {
                return false;
            }
            Cursor signature{fields, 0, failure};
            std::uint64_t signatures;
            if (!signature.number(4, signatures)) {
                return false;
            }
            const auto objects_at = signature_count_at + 4 + signatures * 4;
            if (objects_at > fix + 8 + extent || fix + 8 + extent - objects_at < 8 ||
                !reader.range(objects_at, 8, fields)) {
                return invalid(failure, "EFIX object identity array exceeds its chunk");
            }
            Cursor objects{fields, 0, failure};
            std::uint64_t exported, count;
            if (!objects.number(4, exported) || !objects.number(4, count)) {
                return false;
            }
            if (count) {
                if (fix + 8 + extent - objects_at < 12 || !reader.range(objects_at + 8, 4, fields)) {
                    return invalid(failure, "EFIX has no first object offset");
                }
                Cursor first{fields, 0, failure};
                std::uint64_t offset;
                if (!first.number(4, offset) || !reader.range(32 + offset, 2, fields)) {
                    return false;
                }
                Cursor root{fields, 0, failure};
                std::uint64_t index;
                if (!root.number(2, index) || index >= type_count || !reader.range(types + index * 16, 16, fields)) {
                    return invalid(failure, "EBX first object type is outside EFIX");
                }
                type = hex(fields);
            }
            return true;
        }
        struct Bundle {
            Bytes storage;
            View data, tokens, named, types, resmeta, resids, chunks;
            std::uint64_t total = 0, ebx = 0, res = 0, chunk = 0, names = 0;
        };
        bool bundle(const DirectoryInputs &inputs,
            const asset::SourceLocation &location,
            Bundle &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (location.stored_size > (64u << 20) ||
                !read(*inputs.files.at(location.component),
                    location.offset,
                    static_cast<std::size_t>(location.stored_size),
                    output.storage,
                    failure,
                    stop)) {
                return false;
            }
            Cursor wrapper{output.storage, 0, failure};
            std::uint64_t length;
            if (!wrapper.number(4, length, true) || length + 4 != output.storage.size()) {
                return invalid(failure, "Bundle header length differs from its CAS range");
            }
            output.data = View(output.storage).subspan(4);
            Cursor cursor{output.data, 0, failure};
            std::uint64_t magic, unused;
            if (!cursor.number(4, magic) || magic != 2641989334u || !cursor.number(4, output.total) ||
                !cursor.number(4, output.ebx) || !cursor.number(4, output.res) || !cursor.number(4, output.chunk) ||
                !cursor.number(4, output.names) || !cursor.number(4, unused) || !cursor.number(4, unused) ||
                output.total != output.ebx + output.res + output.chunk) {
                return invalid(failure, "Unsupported or inconsistent native bundle header");
            }
            return cursor.take(static_cast<std::size_t>(output.total * 20), output.tokens) &&
                cursor.take(static_cast<std::size_t>((output.ebx + output.res) * 8), output.named) &&
                cursor.take(static_cast<std::size_t>(output.res * 4), output.types) &&
                cursor.take(static_cast<std::size_t>(output.res * 16), output.resmeta) &&
                cursor.take(static_cast<std::size_t>(output.res * 8), output.resids) &&
                cursor.take(static_cast<std::size_t>(output.chunk * 24), output.chunks);
        }
    }
    bool read_cas(const io::ReadOnlyFile &file,
        std::uint64_t offset,
        std::uint64_t stored_size,
        std::optional<std::uint64_t> expected,
        std::shared_ptr<compression::Oodle> &decoder,
        Bytes &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto file_size = file.opened_observation().size;
        if (offset > file_size || stored_size > file_size - offset || !stored_size) {
            return invalid(failure, "Frostbite CAS range exceeds its physical source");
        }
        CasReader reader(file, offset, stored_size, decoder, failure, stop);
        if (!reader.initialize()) {
            return false;
        }
        if (expected && reader.size() != *expected) {
            failure = {"frostbite_range_length", "CAS decoded length differs from the required complete extent"};
            return false;
        }
        if (reader.size() > (512ull << 20)) {
            failure = {"resource_limit", "Frostbite resource exceeds the 512 MiB decoded input budget"};
            return false;
        }
        Bytes result;
        if (!reader.range(0, static_cast<std::size_t>(reader.size()), result) || !file.verify(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool read_directory(const std::shared_ptr<DirectoryInputs> &inputs,
        asset::ISourceIndexSink *sink,
        asset::SourceInspection &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Frostbite::ReadDirectory);
        asset::SourceInspection result;
        static_cast<asset::SourceReceipt &>(result) = inputs->receipt;
        result.lease = inputs;
        std::array<std::uint64_t, 15> head{};
        if (!header(inputs->directory, head, failure) || (sink && !sink->begin(result, failure))) {
            return false;
        }
        Locations locations{*inputs};
        std::map<std::string, std::uint64_t> counts;
        const auto emit = [&](asset::SourceIdentityEntry entry) {
            entry.ordinal = result.declared_asset_slots++;
            ++counts[entry.type_id];
            if (sink) {
                return sink->entry(std::move(entry), failure);
            }
            result.native_entries.push_back(std::move(entry));
            return true;
        };
        // Identity summaries are local and bounded; repeated nearby physical EBX ranges reuse the summary only.
        struct Identity {
            std::string guid, type;
        };
        std::map<std::tuple<std::uint32_t, std::uint64_t, std::uint64_t>, Identity> identities;
        for (std::size_t n = 0; n < head[2]; ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            Group current{n, {}, Cursor{inputs->directory, 0, failure}};
            Location header_location;
            if (!group(inputs->directory, head, n, current, failure) ||
                !locations.next(current.locations, current.flags.front(), header_location)) {
                return false;
            }
            std::vector<asset::SourceLocation> headers;
            if (!physical(*inputs, header_location, headers, failure)) {
                return false;
            }
            const auto members_start = current.locations.at;
            const auto members_cas = locations.current;
            for (const auto &header_range : headers) {
                Bundle data;
                if (!bundle(*inputs, header_range, data, failure, stop) || current.flags.size() != data.total + 1) {
                    return invalid(failure, "Bundle member count differs from its ordered TOC locations");
                }
                const auto unit_key = std::format("bundle:{}:header:{}", n, header_range.component);
                if (sink && !sink->unit({unit_key, n, {header_range}}, failure)) {
                    return false;
                }
                current.locations.at = members_start;
                locations.current = members_cas;
                for (std::size_t member = 0; member < data.total; ++member) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    Location location;
                    asset::SourceIdentityEntry entry;
                    if (!locations.next(current.locations, current.flags[member + 1], location) ||
                        !physical(*inputs, location, entry.locations, failure)) {
                        return false;
                    }
                    entry.identity_verified = true;
                    entry.object_key = unit_key;
                    entry.input_sha256 = result.input_sha256;
                    View token = data.tokens.subspan(member * 20, 20);
                    std::uint64_t logical_offset = 0, logical_size = 0;
                    View metadata;
                    std::string raw_key, type;
                    std::optional<std::string> name;
                    if (member < data.ebx + data.res) {
                        Cursor named{data.named, member * 8, failure};
                        std::uint64_t name_offset;
                        if (!named.number(4, name_offset) || !named.number(4, logical_size)) {
                            return false;
                        }
                        Cursor text{data.data, static_cast<std::size_t>(data.names + name_offset), failure};
                        std::string value;
                        if (!text.text(value)) {
                            return false;
                        }
                        name = value;
                        if (member < data.ebx) {
                            std::optional<Identity> common;
                            bool consistent = true;
                            for (auto &candidate : entry.locations) {
                                const auto key =
                                    std::tuple{candidate.component, candidate.offset, candidate.stored_size};
                                Identity identity;
                                if (const auto cached = identities.find(key); cached != identities.end()) {
                                    identity = cached->second;
                                } else {
                                    diagnostics::Failure issue;
                                    if (!ebx_identity(*inputs, candidate, identity.guid, identity.type, issue, stop)) {
                                        if (issue.kind == diagnostics::FailureKind::cancelled) {
                                            failure = std::move(issue);
                                            return false;
                                        }
                                        consistent = false;
                                        io::FieldWriter diagnostic;
                                        diagnostic.text(issue.code);
                                        diagnostic.text(localization::render(issue.message, "en"));
                                        entry.payload = {"native",
                                            "frostbite.ebx-identity-unavailable",
                                            1,
                                            std::move(diagnostic.bytes)};
                                        continue;
                                    }
                                    if (identities.size() >= 4096) {
                                        identities.clear();
                                    }
                                    identities.emplace(key, identity);
                                }
                                candidate.native_key = identity.guid;
                                candidate.type_id = identity.type.empty() ? "native:frostbite:ebx"
                                                                          : "native:frostbite:ebx:" + identity.type;
                                if (!common) {
                                    common = identity;
                                } else if (common->guid != identity.guid || common->type != identity.type) {
                                    consistent = false;
                                }
                            }
                            if (consistent && common) {
                                raw_key = common->guid;
                                type = common->type.empty() ? "native:frostbite:ebx"
                                                            : "native:frostbite:ebx:" + common->type;
                            } else {
                                raw_key = "path:" + value;
                                type = "native:frostbite:ebx";
                            }
                        } else {
                            const auto index = member - data.ebx;
                            Cursor types{data.types, index * 4, failure}, keys{data.resids, index * 8, failure};
                            std::uint64_t type_id, key;
                            if (!types.number(4, type_id) || !keys.number(8, key)) {
                                return false;
                            }
                            raw_key = std::format("0x{:016x}", key);
                            type = std::format("native:frostbite:res:{:08x}", type_id);
                            metadata = data.resmeta.subspan(index * 16, 16);
                        }
                    } else {
                        Cursor chunk{data.chunks, (member - data.ebx - data.res) * 24, failure};
                        View guid;
                        if (!chunk.take(16, guid) || !chunk.number(4, logical_offset) ||
                            !chunk.number(4, logical_size)) {
                            return false;
                        }
                        raw_key = hex(guid);
                        type = "native:frostbite:chunk";
                    }
                    entry.type_id = std::move(type);
                    entry.native_key = std::move(raw_key);
                    entry.display_name = std::move(name);
                    for (auto &range : entry.locations) {
                        range.logical_offset = logical_offset;
                        range.logical_size = logical_size;
                        range.content_token.assign(token.begin(), token.end());
                        range.metadata.assign(metadata.begin(), metadata.end());
                    }
                    if (entry.payload.format.empty()) {
                        io::FieldWriter locator;
                        locator.number(n);
                        locator.number(member);
                        entry.payload = {"native", "frostbite.directory-member", 1, std::move(locator.bytes)};
                    }
                    if (!emit(std::move(entry))) {
                        return false;
                    }
                }
            }
        }
        if (!chunk_locations(
                inputs->directory, head, locations, [&](View raw_guid, const Location &location, std::size_t ordinal) {
            asset::SourceIdentityEntry entry;
            Bytes guid(raw_guid.rbegin(), raw_guid.rend());
            entry.type_id = "native:frostbite:chunk";
            entry.native_key = hex(guid);
            entry.identity_verified = true;
            entry.object_key = "toc-chunks";
            entry.input_sha256 = result.input_sha256;
            io::FieldWriter locator;
            locator.number(ordinal);
            entry.payload = {"native", "frostbite.toc-chunk", 1, std::move(locator.bytes)};
            return physical(*inputs, location, entry.locations, failure) && emit(std::move(entry));
        }, failure)) {
            return false;
        }
        for (const auto &[type, count] : counts) {
            result.types.push_back({type, type, {}, type, count});
        }
        QCODEX_MEASURE_COUNT(Frostbite::DirectoryMembers, result.declared_asset_slots);
        result.index_complete = true;
        if (!inputs->verify(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
