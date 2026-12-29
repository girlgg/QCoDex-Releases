#include "disk.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/file_lock.hpp>
#include <Windows.h>
#include <format>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <cstring>

namespace qcodex::shader::storage {
    struct Layout;
    /// @brief 缓存拥有的递归成员；读取期间不修改已发布的不可变反射对象。
    struct Member {
        std::string name;
        std::uint32_t offset = 0, size = 0, alignment = 0;
        std::shared_ptr<Layout> type;
    };
    /// @brief CBOR 缓存中的可写物理布局；全部解析成功后转为只读领域布局。
    struct Layout {
        TypeKind kind = TypeKind::scalar;
        Scalar scalar = Scalar::unknown;
        std::uint32_t size = 0, alignment = 0, columns = 1, rows = 1, stride = 0;
        bool row_major = false;
        std::optional<std::uint32_t> array_count;
        std::shared_ptr<Layout> element;
        std::vector<Member> members;
    };
    struct ResourceRecord {
        std::uint32_t group = 0, binding = 0;
        ResourceKind kind = ResourceKind::uniform_buffer;
        std::uint64_t minimum_size = 0, size_without_padding = 0;
        std::optional<std::uint32_t> array_count;
        std::string name;
        Dimension dimension = Dimension::none;
        SampleKind sample_kind = SampleKind::floating;
        SamplerKind sampler_kind = SamplerKind::unknown;
        std::string storage_format;
        std::shared_ptr<Layout> layout;
    };
    struct ReflectionRecord {
        std::string entry_point;
        Stage stage = Stage::vertex;
        std::array<std::uint32_t, 3> workgroup{};
        std::uint64_t workgroup_storage_size = 0;
        std::vector<ResourceRecord> resources;
        std::vector<Variable> inputs, outputs;
        bool sample_index = false, input_sample_mask = false, output_sample_mask = false;
        bool fragment_depth = false, front_facing = false;
    };
    /// @brief V2 编译产物；spirv 以 major type 2 字节串保存，不使用数值数组。
    struct ArtifactRecord {

        ReflectionRecord reflection;
        std::vector<std::byte> spirv;
    };
}

template<> struct glz::meta<qcodex::shader::storage::Member> {
    using T = qcodex::shader::storage::Member;
    static constexpr auto value = glz::object(
        "name", &T::name, "offset", &T::offset, "size", &T::size, "alignment", &T::alignment, "type", &T::type);
};

template<> struct glz::meta<qcodex::shader::storage::Layout> {
    using T = qcodex::shader::storage::Layout;
    static constexpr auto value = glz::object("kind",
        &T::kind,
        "scalar",
        &T::scalar,
        "size",
        &T::size,
        "alignment",
        &T::alignment,
        "columns",
        &T::columns,
        "rows",
        &T::rows,
        "stride",
        &T::stride,
        "row_major",
        &T::row_major,
        "array_count",
        &T::array_count,
        "element",
        &T::element,
        "members",
        &T::members);
};

template<> struct glz::meta<qcodex::shader::storage::ResourceRecord> {
    using T = qcodex::shader::storage::ResourceRecord;
    static constexpr auto value = glz::object("group",
        &T::group,
        "binding",
        &T::binding,
        "kind",
        &T::kind,
        "minimum_size",
        &T::minimum_size,
        "size_without_padding",
        &T::size_without_padding,
        "array_count",
        &T::array_count,
        "name",
        &T::name,
        "dimension",
        &T::dimension,
        "sample_kind",
        &T::sample_kind,
        "sampler_kind",
        &T::sampler_kind,
        "storage_format",
        &T::storage_format,
        "layout",
        &T::layout);
};

template<> struct glz::meta<qcodex::shader::Variable> {
    using T = qcodex::shader::Variable;
    static constexpr auto value = glz::object("name",
        &T::name,
        "location",
        &T::location,
        "blend_source",
        &T::blend_source,
        "scalar",
        &T::scalar,
        "components",
        &T::components,
        "interpolation",
        &T::interpolation,
        "sampling",
        &T::sampling);
};

template<> struct glz::meta<qcodex::shader::storage::ReflectionRecord> {
    using T = qcodex::shader::storage::ReflectionRecord;
    static constexpr auto value = glz::object("entry_point",
        &T::entry_point,
        "stage",
        &T::stage,
        "workgroup",
        &T::workgroup,
        "workgroup_storage_size",
        &T::workgroup_storage_size,
        "resources",
        &T::resources,
        "inputs",
        &T::inputs,
        "outputs",
        &T::outputs,
        "sample_index",
        &T::sample_index,
        "input_sample_mask",
        &T::input_sample_mask,
        "output_sample_mask",
        &T::output_sample_mask,
        "fragment_depth",
        &T::fragment_depth,
        "front_facing",
        &T::front_facing);
};

template<> struct glz::meta<qcodex::shader::storage::ArtifactRecord> {
    using T = qcodex::shader::storage::ArtifactRecord;
    static constexpr auto value = glz::object("reflection", &T::reflection, "spirv", &T::spirv);
};

namespace qcodex::shader {
    namespace {
        constexpr std::uint64_t volume_limit = 1ull << 30;
        /// @brief 每条记录同时提交请求映射与产物范围。末尾摘要覆盖两个键和范围，残缺尾部可直接覆盖。
        struct Record {
            char request[64], digest[64];
            DiskIndex::Extent extent;
            char checksum[64];
        };
        static_assert(sizeof(Record) == 208);
        struct File {
            HANDLE handle = INVALID_HANDLE_VALUE;
            ~File() {
                if (handle != INVALID_HANDLE_VALUE) {
                    CloseHandle(handle);
                }
            }
            bool open(const std::filesystem::path &path, bool write, diagnostics::Failure &failure) {
                handle = CreateFileW(path.c_str(),
                    GENERIC_READ | (write ? GENERIC_WRITE : 0),
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr,
                    write ? OPEN_ALWAYS : OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                if (handle == INVALID_HANDLE_VALUE) {
                    failure = {"shader_cache_open", std::format("Open shader container: {}", GetLastError())};
                    return false;
                }
                return true;
            }
            bool size(std::uint64_t &out, diagnostics::Failure &failure) const {
                LARGE_INTEGER size;
                if (!GetFileSizeEx(handle, &size)) {
                    failure = {"shader_cache_size", "Cannot query shader container"};
                    return false;
                }
                out = size.QuadPart;
                return true;
            }
            bool append(std::uint64_t offset, std::string_view bytes, diagnostics::Failure &failure) const {
                LARGE_INTEGER at;
                at.QuadPart = offset;
                DWORD count = 0;
                if (!SetFilePointerEx(handle, at, nullptr, FILE_BEGIN) ||
                    !WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr) ||
                    count != bytes.size() || !FlushFileBuffers(handle)) {
                    failure = {"shader_cache_write", "Cannot persist shader container"};
                    return false;
                }
                return true;
            }
        };
        std::filesystem::path volume(const std::filesystem::path &root, std::uint32_t number) {
            return root / std::format("artifacts_{:04}.bin", number);
        }
        bool checksum(const Record &record, std::string &hash, diagnostics::Failure &failure, std::stop_token stop) {
            return crypto::sha256(
                std::as_bytes(std::span(&record, 1)).first(offsetof(Record, checksum)), hash, failure, stop);
        }
        /// @brief 仅映射索引并吸收上次游标之后的新记录。写者在首字节持锁，正文从第八字节开始。
        bool refresh(DiskIndex &index, const File &file, diagnostics::Failure &failure, std::stop_token stop) {
            std::uint64_t size = 0;
            if (!file.size(size, failure)) {
                return false;
            }
            if (size < index.cursor) {
                index.requests.clear();
                index.artifacts.clear();
                index.cursor = 0;
            }
            if (size < 16) {
                return true;
            }
            if (index.cursor == 0) {
                LARGE_INTEGER at;
                at.QuadPart = 8;
                char header[8];
                DWORD count = 0;
                if (!SetFilePointerEx(file.handle, at, nullptr, FILE_BEGIN) ||
                    !ReadFile(file.handle, header, 8, &count, nullptr) || count != 8 ||
                    std::memcmp(header, "QCSHIDX2", 8)) {
                    failure = {"invalid_shader_cache", "Invalid shader index header"};
                    return false;
                }
                index.cursor = 16;
            }
            if (size - index.cursor < sizeof(Record)) {
                return true;
            }
            struct Mapping {
                HANDLE handle = nullptr;
                const std::byte *data = nullptr;
                ~Mapping() {
                    if (data) {
                        UnmapViewOfFile(data);
                    }
                    if (handle) {
                        CloseHandle(handle);
                    }
                }
            } map;
            map.handle = CreateFileMappingW(file.handle, nullptr, PAGE_READONLY, 0, 0, nullptr);
            if (map.handle) {
                map.data = static_cast<const std::byte *>(MapViewOfFile(map.handle, FILE_MAP_READ, 0, 0, 0));
            }
            if (!map.data) {
                failure = {"shader_cache_map", "Cannot map shader index"};
                return false;
            }
            while (size - index.cursor >= sizeof(Record)) {
                Record record;
                std::memcpy(&record, map.data + index.cursor, sizeof(record));
                std::string hash;
                if (!checksum(record, hash, failure, stop)) {
                    return false;
                }
                index.cursor += sizeof(record);
                if (hash != std::string_view(record.checksum, 64) || !record.extent.size ||
                    record.extent.size > volume_limit || record.extent.offset > volume_limit - record.extent.size) {
                    continue;
                }
                std::string digest(record.digest, 64);
                index.requests.insert_or_assign(std::string(record.request, 64), digest);
                index.artifacts.insert_or_assign(digest, record.extent);
            }
            return true;
        }
        bool load(DiskIndex &index,
            const std::filesystem::path &root,
            const DiskIndex::Extent &extent,
            std::vector<std::byte> &bytes,
            diagnostics::Failure &failure) {
            bytes.resize(extent.size);
            std::lock_guard lock(index.read_mutex);
            auto &stream = index.readers[extent.volume];
            if (!stream.is_open()) {
                stream.open(volume(root, extent.volume), std::ios::binary);
            }
            if (!stream.seekg(static_cast<std::streamoff>(extent.offset)) ||
                !stream.read(reinterpret_cast<char *>(bytes.data()), extent.size)) {
                index.readers.erase(extent.volume);
                failure = {"shader_cache_read", "Cannot read shader payload"};
                return false;
            }
            return true;
        }

        std::shared_ptr<storage::Layout> cache_layout(const std::shared_ptr<const TypeLayout> &source) {
            if (!source) {
                return {};
            }
            auto value = std::make_shared<storage::Layout>();
            value->kind = source->kind;
            value->scalar = source->scalar;
            value->size = source->size;
            value->alignment = source->alignment;
            value->columns = source->columns;
            value->rows = source->rows;
            value->stride = source->stride;
            value->row_major = source->row_major;
            value->array_count = source->array_count;
            value->element = cache_layout(source->element);
            for (const auto &member : source->members) {
                value->members.push_back(
                    {member.name, member.offset, member.size, member.alignment, cache_layout(member.type)});
            }
            return value;
        }
        bool publish_layout(const std::shared_ptr<storage::Layout> &source,
            std::shared_ptr<const TypeLayout> &output,
            diagnostics::Failure &failure,
            unsigned depth = 0) {
            if (!source) {
                output.reset();
                return true;
            }
            if (depth > 32) {
                failure = {
                    "invalid_shader_cache", localization::message("message.disk.shader_cache_type_nesting_differs")};
                return false;
            }
            auto value = std::make_shared<TypeLayout>();
            value->kind = source->kind;
            value->scalar = source->scalar;
            value->size = source->size;
            value->alignment = source->alignment;
            value->columns = source->columns;
            value->rows = source->rows;
            value->stride = source->stride;
            value->row_major = source->row_major;
            value->array_count = source->array_count;
            if (!publish_layout(source->element, value->element, failure, depth + 1)) {
                return false;
            }
            for (const auto &member : source->members) {
                MemberLayout decoded{member.name, member.offset, member.size, member.alignment, {}};
                if (!publish_layout(member.type, decoded.type, failure, depth + 1)) {
                    return false;
                }
                value->members.push_back(std::move(decoded));
            }
            output = std::move(value);
            return true;
        }
        storage::ReflectionRecord cache_reflection(const Reflection &source) {
            storage::ReflectionRecord value{source.entry_point,
                source.stage,
                source.workgroup,
                source.workgroup_storage_size,
                {},
                source.inputs,
                source.outputs,
                source.sample_index,
                source.input_sample_mask,
                source.output_sample_mask,
                source.fragment_depth,
                source.front_facing};
            for (const auto &resource : source.resources) {
                value.resources.push_back({resource.group,
                    resource.binding,
                    resource.kind,
                    resource.minimum_size,
                    resource.size_without_padding,
                    resource.array_count,
                    resource.name,
                    resource.dimension,
                    resource.sample_kind,
                    resource.sampler_kind,
                    resource.storage_format,
                    cache_layout(resource.layout)});
            }
            return value;
        }
        bool publish_reflection(storage::ReflectionRecord source, Reflection &output, diagnostics::Failure &failure) {
            Reflection value{std::move(source.entry_point),
                source.stage,
                source.workgroup,
                source.workgroup_storage_size,
                {},
                std::move(source.inputs),
                std::move(source.outputs),
                source.sample_index,
                source.input_sample_mask,
                source.output_sample_mask,
                source.fragment_depth,
                source.front_facing};
            for (auto &resource : source.resources) {
                Resource decoded{resource.group,
                    resource.binding,
                    resource.kind,
                    resource.minimum_size,
                    resource.size_without_padding,
                    resource.array_count,
                    std::move(resource.name),
                    resource.dimension,
                    resource.sample_kind,
                    resource.sampler_kind,
                    std::move(resource.storage_format),
                    {}};
                if (!publish_layout(resource.layout, decoded.layout, failure)) {
                    return false;
                }
                value.resources.push_back(std::move(decoded));
            }
            output = std::move(value);
            return true;
        }
    }
    bool read_artifact(DiskIndex &index,
        const std::filesystem::path &path,
        const std::shared_ptr<memory::Budget> &cpu,
        std::string_view key,
        std::string_view source_hash,
        const Request &request,
        SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string expected;
        DiskIndex::Extent extent;
        {
            std::lock_guard guard(index.mutex);
            const auto request_key = std::string(key);
            if (!index.requests.contains(request_key)) {
                const auto name = path / "index.bin";
                std::error_code ec;
                if (!std::filesystem::exists(name, ec) && !ec) {
                    operation_output.reset();
                    return true;
                }
                io::FileLock lock;
                File file;
                if (!io::FileLock::acquire(
                        name, lock, operation_failure, stop, io::LockPolicy::wait, io::LockMode::shared) ||
                    !file.open(name, false, operation_failure) || !refresh(index, file, operation_failure, stop)) {
                    return false;
                }
            }
            const auto found = index.requests.find(request_key);
            if (found == index.requests.end()) {
                operation_output.reset();
                return true;
            }
            expected = found->second;
            extent = index.artifacts.at(expected);
        }
        const std::uint64_t size = extent.size;
        memory::Lease scratch;
        if (!cpu->reserve(size * 3, scratch, operation_failure)) {
            return false;
        }
        scratch.observe(size * 3, true);
        std::vector<std::byte> bytes;
        if (!load(index, path, extent, bytes, operation_failure)) {
            return false;
        }
        const auto payload = std::span(bytes);
        std::string hash;
        if (!crypto::sha256(payload, hash, operation_failure, stop)) {
            return false;
        }
        if (hash != expected) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_digest_differs")};
            return false;
        }
        storage::ArtifactRecord record;
        const auto input = std::string_view(reinterpret_cast<const char *>(payload.data()), payload.size());
        constexpr glz::opts options{.format = glz::CBOR, .error_on_missing_keys = true};
        const auto error = glz::read<options>(record, input);
        if (error) {
            operation_failure = {"invalid_shader_cache", glz::format_error(error, input)};
            return false;
        }
        if (error.count != input.size()) {
            operation_failure = {"invalid_shader_cache", "Trailing bytes in shader cache payload"};
            return false;
        }
        auto a = std::make_shared<Artifact>();
        a->key = key;
        a->compiler = compiler_revision();
        a->source_sha256 = source_hash;
        if (!publish_reflection(std::move(record.reflection), a->reflection, operation_failure)) {
            return false;
        }
        if (a->reflection.entry_point != request.entry_point || a->reflection.stage != request.stage) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_identity_differs")};
            return false;
        }
        if (record.spirv.size() < 20 || record.spirv.size() % 4) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_spir_v_extent_differs")};
            return false;
        }
        a->spirv.resize(record.spirv.size() / 4);
        std::memcpy(a->spirv.data(), record.spirv.data(), record.spirv.size());
        if (a->spirv[0] != 0x07230203) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_spir_v_identity_differs")};
            return false;
        }
        if (!crypto::sha256(std::span(record.spirv), a->module_hash, operation_failure, stop)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(a);
        return true;
    }
    bool write_artifact(DiskIndex &index,
        const std::filesystem::path &path,
        const Artifact &a,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto code = std::as_bytes(std::span(a.spirv));
        storage::ArtifactRecord record{
            cache_reflection(a.reflection), std::vector<std::byte>(code.begin(), code.end())};
        std::string payload;
        if (const auto error = glz::write_cbor(record, payload)) {
            operation_failure = {"invalid_shader_cache", glz::format_error(error, payload)};
            return false;
        }
        std::string hash;
        if (!crypto::sha256(std::as_bytes(std::span(payload)), hash, operation_failure, stop)) {
            return false;
        }
        if (payload.size() > volume_limit || a.key.size() != 64) {
            operation_failure = {"shader_cache_extent", "Invalid shader entry"};
            return false;
        }
        std::error_code ec;
        std::filesystem::create_directories(path, ec);
        if (ec) {
            operation_failure = {"shader_cache_directory", io::error_message(ec)};
            return false;
        }
        std::lock_guard guard(index.mutex);
        const auto name = path / "index.bin";
        io::FileLock lock;
        File file;
        if (!io::FileLock::acquire(name, lock, operation_failure, stop) || !file.open(name, true, operation_failure) ||
            !refresh(index, file, operation_failure, stop)) {
            return false;
        }
        if (!index.cursor) {
            if (!file.append(8, "QCSHIDX2", operation_failure)) {
                return false;
            }
            index.cursor = 16;
        }
        Record item{};
        auto &extent = item.extent;
        bool reuse = false;
        if (const auto existing = index.artifacts.find(hash); existing != index.artifacts.end()) {
            extent = existing->second;
            std::vector<std::byte> original;
            diagnostics::Failure ignored;
            reuse = extent.size == payload.size() && load(index, path, extent, original, ignored) &&
                !std::memcmp(original.data(), payload.data(), payload.size());
        }
        if (!reuse) {
            extent.size = static_cast<std::uint32_t>(payload.size());
            for (extent.volume = 0;; ++extent.volume) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                File data;
                if (!data.open(volume(path, extent.volume), true, operation_failure) ||
                    !data.size(extent.offset, operation_failure)) {
                    return false;
                }
                if (extent.offset <= volume_limit - extent.size) {
                    if (!data.append(extent.offset, payload, operation_failure)) {
                        return false;
                    }
                    break;
                }
            }
        } else if (const auto existing = index.requests.find(a.key);
            existing != index.requests.end() && existing->second == hash) {
            return true;
        }
        std::memcpy(item.digest, hash.data(), 64);
        std::memcpy(item.request, a.key.data(), 64);
        std::string digest;
        if (!checksum(item, digest, operation_failure, stop)) {
            return false;
        }
        std::memcpy(item.checksum, digest.data(), 64);
        if (!file.append(index.cursor, {reinterpret_cast<const char *>(&item), sizeof(item)}, operation_failure)) {
            return false;
        }
        index.cursor += sizeof(item);
        index.requests.insert_or_assign(a.key, hash);
        index.artifacts.insert_or_assign(hash, extent);
        return true;
    }
}
