#include "disk.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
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
    /// @brief QCSH0002 的完整缓存记录；spirv 以 major type 2 字节串保存，不使用数值数组。
    struct ArtifactRecord {
        std::string key, compiler, source_sha256;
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
    static constexpr auto value = glz::object("key",
        &T::key,
        "compiler",
        &T::compiler,
        "source_sha256",
        &T::source_sha256,
        "reflection",
        &T::reflection,
        "spirv",
        &T::spirv);
};

namespace qcodex::shader {
    namespace {
        constexpr std::string_view magic = "QCSH0002";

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
    bool read_artifact(const std::filesystem::path &path,
        const std::shared_ptr<memory::Budget> &cpu,
        std::string_view key,
        std::string_view source_hash,
        const Request &request,
        SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        io::ReadOnlyFile opened_value;
        if (diagnostics::Failure opened_failure; !io::ReadOnlyFile::open(path, opened_value, opened_failure)) {
            if (opened_failure.system_error == std::errc::no_such_file_or_directory) {
                operation_output.reset();
                return true;
            }
            operation_failure = opened_failure;
            return false;
        }
        auto file = std::move(opened_value);
        const auto size = file.opened_observation().size;
        if (size < 72) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_extent_differs")};
            return false;
        }
        memory::Lease scratch;
        if (!cpu->reserve(size * 3, scratch, operation_failure)) {
            return false;
        }
        scratch.observe(size * 3, true);
        std::vector<std::byte> bytes;
        if (!file.read_bytes(0, static_cast<std::size_t>(size), bytes, operation_failure, stop)) {
            return false;
        }
        if (std::memcmp(bytes.data(), magic.data(), magic.size())) {
            operation_failure = diagnostics::Failure{
                "invalid_shader_cache", localization::message("message.disk.shader_cache_schema_differs")};
            return false;
        }
        const auto payload = std::span(bytes).subspan(72);
        std::string hash;
        if (!crypto::sha256(payload, hash, operation_failure, stop)) {
            return false;
        }
        if (hash != std::string(reinterpret_cast<const char *>(bytes.data() + 8), 64)) {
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
        a->key = std::move(record.key);
        a->compiler = std::move(record.compiler);
        a->source_sha256 = std::move(record.source_sha256);
        if (!publish_reflection(std::move(record.reflection), a->reflection, operation_failure)) {
            return false;
        }
        if (a->key != key || a->compiler != compiler_revision() || a->source_sha256 != source_hash ||
            a->reflection.entry_point != request.entry_point || a->reflection.stage != request.stage) {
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
        if (!file.verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(a);
        return true;
    }
    bool write_artifact(const std::filesystem::path &path,
        const Artifact &a,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto code = std::as_bytes(std::span(a.spirv));
        storage::ArtifactRecord record{a.key,
            a.compiler,
            a.source_sha256,
            cache_reflection(a.reflection),
            std::vector<std::byte>(code.begin(), code.end())};
        std::string payload;
        if (const auto error = glz::write_cbor(record, payload)) {
            operation_failure = {"invalid_shader_cache", glz::format_error(error, payload)};
            return false;
        }
        std::string hash;
        if (!crypto::sha256(std::as_bytes(std::span(payload)), hash, operation_failure, stop)) {
            return false;
        }
        std::vector<std::byte> bytes;
        bytes.reserve(72 + payload.size());
        const auto append = [&](auto values) {
            const auto view = std::as_bytes(values);
            bytes.insert(bytes.end(), view.begin(), view.end());
        };
        append(std::span(magic));
        append(std::span(hash));
        append(std::span(payload));
        std::error_code directory_error;
        std::filesystem::create_directories(path.parent_path(), directory_error);
        if (directory_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(directory_error), diagnostics::FailureKind::error, directory_error};
            return false;
        }
        return io::publish_atomically(path, bytes, operation_failure, stop);
    }
} // namespace qcodex::shader
