#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "native_export.hpp"
#include "shaders.hpp"
#include <qcodex/serialization/json.hpp>
#include <variant>
namespace qcodex::asset_readers::ff25::native::original {
    using View = fastfile::zone::View;
    using Bytes = fastfile::Bytes;
    /// @brief 原生图节点的分配、字节偏移和长度；不解释其游戏用途。
    struct Node {
        std::size_t allocation = 0, offset = 0, length = 0;
    };
    inline Node node(View view) {
        return {view.allocation, view.offset, view.size};
    }
    struct RawfileStorage {
        std::string type_hash;
        std::uint32_t compressed_bytes = 0, plain_bytes = 0;
        bool terminator_preserved = false;
    };
    /// @brief 独立原始文件的导出元数据；rawfile_storage 只在 rawfile 合同出现。
    struct PayloadMetadata {
        std::string representation = "original_payload";
        std::size_t slot = 0;
        std::optional<RawfileStorage> rawfile_storage;
    };
    struct BlockMetadata {
        std::size_t zone = 0, zone_offset = 0;
    };
    struct DescriptorMetadata {
        std::optional<std::string> stage;
        std::size_t technique_slot = 0;
        std::uint32_t program_bytes = 0;
        std::uint64_t storage = 0;
        bool empty_program = true;
    };
    struct ProgramMetadata {
        std::string source;
        std::optional<std::string> stage;
        std::size_t technique_slot = 0;
        std::string stream_key, dxbc_sha256;
        std::size_t dxbc_offset = 24, dxbc_bytes = 0;
        bool wrapper_and_padding_preserved = true;
    };
    struct SubrangeMetadata {
        std::string representation = "original_subrange", program;
        std::size_t offset = 24;
    };
    struct OriginalShaderMetadata {
        std::string representation = "original_payload", original_file, dxbc_sha256;
    };
    struct IndexMetadata {
        std::string format = "ff25.native-serialization";
        std::uint32_t version = 1;
        std::string purpose = "reference_index";
    };
    using FileMetadata = std::variant<PayloadMetadata,
        BlockMetadata,
        DescriptorMetadata,
        ProgramMetadata,
        SubrangeMetadata,
        OriginalShaderMetadata,
        IndexMetadata>;
    /// @brief 物理原生图的已核验连接及外部资产引用；nullable 字段仍明确写 null。
    struct Link {
        std::size_t slot = 0;
        std::string relation;
        std::optional<std::size_t> copy_event;
        std::size_t zone = 0;
        Node target;
    };
    struct Reference {
        std::size_t slot = 0;
        std::uint32_t kind = 0;
        std::string key;
        std::size_t before = 0;
        std::optional<std::uint32_t> address_query;
    };
    struct GraphNode {
        std::size_t zone = 0;
        Node node;
        std::optional<std::array<std::size_t, 2>> physical_range;
        std::vector<std::size_t> blocks;
        std::vector<Link> bindings;
        std::vector<Reference> asset_references;
    };
    struct SpanOrigin {
        std::size_t start = 0, length = 0;
        std::uint32_t stream = 0;
        std::optional<std::size_t> asset;
        std::string role;
    };
    struct Block {
        std::size_t zone = 0, id = 0;
        std::string path;
        std::size_t file_offset = 0;
        std::optional<Node> view;
        SpanOrigin origin;
    };
    struct Component {
        std::string path;
        std::uint64_t bytes = 0;
        std::optional<std::string> revision;
    };
    struct ZoneSource {
        std::size_t zone = 0;
        std::string path, input_sha256, adapter_revision, reader_revision;
        bool patched = false;
        std::vector<Component> components;
        std::optional<std::string> source_scriptstrings;
    };
    struct Identity {
        std::string provider, family, format_version;
    };
    struct Locator {
        std::string format;
        std::uint32_t version = 0;
        Bytes bytes;
    };
    struct SourceReference {
        Identity identity;
        std::string adapter_revision, reader_revision, catalog_id, source_id;
        std::uint64_t source_generation = 0;
        std::string asset_id, source_path, source_revision, type_id;
        std::uint64_t ordinal = 0;
        std::optional<std::string> native_key, object_key;
        Locator locator;
    };
    struct ScriptStringEntry {
        std::size_t ordinal = 0;
        std::optional<std::size_t> pointer_offset, offset, length, nul_offset;
        std::optional<std::uint32_t> encoded_byte;
        std::optional<std::string> pointer, text;
        std::string state;
    };
    struct ScriptFileRange {
        std::string path;
        std::size_t file_offset = 0, body_offset = 0, length = 0;
    };
    /// @brief 源表逐项复用原始图的正文片段；压缩块坐标归属于物理base组件0。
    struct ScriptStringIndex {
        std::string format = "ff25.source-scriptstrings.v1";
        SourceReference asset;
        ZoneSource source;
        std::string coordinate_space = "effective_decompressed_body";
        std::string sha256, table_pointer, state, physical_mapping;
        std::size_t offset = 0, length = 0, header_length = 16, count_offset = 0, pointer_offset = 8;
        std::size_t count = 0;
        std::vector<ScriptFileRange> ranges;
        std::vector<iw_fastfile::Blocks::BlockOrigin> compressed_blocks;
        std::vector<ScriptStringEntry> entries;
    };
    struct ScriptStringField {
        std::size_t zone = 0, allocation = 0, offset = 0;
        std::optional<std::size_t> body_offset;
        std::uint32_t raw_u32 = 0, transport_u32 = 0;
        std::size_t transport_offset = 0;
        std::string identity;
    };
    /// @brief 原始序列化图索引；来源身份、物理范围与连接均与实际导出的块对应。
    struct NativeIndex {
        std::uint32_t schema_version = 1;
        std::string format = "ff25.native-serialization.v1";
        SourceReference asset;
        std::string type_id;
        std::uint32_t kind = 0;
        std::uint64_t ordinal = 0;
        std::optional<std::string> key;
        std::string coverage = "physical_serialization_and_bound_data";
        std::vector<ZoneSource> zones;
        std::vector<GraphNode> nodes;
        std::vector<Block> blocks;
        std::vector<ScriptStringField> scriptstring_fields;
    };
    /// @brief 完整编码原始导出记录，成功后才发布字符串；不往返解析已编码的元数据。
    struct PrettyWriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PrettyWriteOptions() {
            prettify = true;
        }
    };
    template<class T>
    bool dump_json(const T &record, std::string &output, diagnostics::Failure &failure, bool pretty = false) {
        std::string candidate;
        const auto error = pretty ? glz::write<PrettyWriteOptions{}>(record, candidate)
                                  : glz::write<serialization::JsonWriteOptions{}>(record, candidate);
        if (error) {
            failure = {"invalid_content", glz::format_error(error, candidate)};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    bool file(std::vector<asset::NativeFile> &,
        std::filesystem::path,
        std::string,
        std::shared_ptr<const Bytes>,
        std::size_t,
        std::size_t,
        FileMetadata,
        diagnostics::Failure &);
    bool payload(const fastfile::PackageGraph &,
        View,
        std::size_t,
        std::size_t,
        std::string,
        std::vector<asset::NativeFile> &,
        diagnostics::Failure &,
        std::optional<RawfileStorage> = {});
    bool shaders(const fastfile::PackageGraph &,
        View,
        std::uint32_t,
        ShaderReader &,
        std::vector<asset::NativeFile> &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native::original

template<> struct glz::meta<qcodex::asset_readers::ff25::native::original::PayloadMetadata> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "rawfile_storage" && !value;
        }
        return false;
    }
};
