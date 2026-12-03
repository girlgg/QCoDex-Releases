#pragma once
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <array>
#include <optional>
#include <variant>
#include <vector>

namespace qcodex::asset_readers::ff24::catalog_detail::original {
    /// @brief 原始文件的压缩长度及终止字节事实，不解压或改变载荷。
    struct RawfileStorage {
        std::string type_hash;
        std::uint32_t compressed_bytes = 0, plain_bytes = 0;
        bool terminator_preserved = false;
    };
    struct PayloadMetadata {
        std::string representation = "original_payload";
        std::size_t slot = 0;
        std::optional<RawfileStorage> rawfile_storage;
    };
    struct ContextMetadata {
        std::size_t scriptstring_count = 0, asset_table_offset = 0, asset_count = 0;
    };
    struct BlockMetadata {
        std::size_t zone_offset = 0;
    };
    struct SerializedShaderMetadata {
        std::string representation = "original_serialized_block";
        std::size_t block = 0, zone_offset = 0;
        std::vector<std::string> chunks;
    };
    struct ProgramMetadata {
        std::string source, dxbc_sha256;
        std::size_t dxbc_offset = 24, dxbc_bytes = 0;
        bool wrapper_and_padding_preserved = true;
    };
    struct SubrangeMetadata {
        std::string representation = "original_subrange", program;
        std::size_t offset = 24;
    };
    struct IndexMetadata {
        std::string format = "ff24.native-serialization";
        std::uint32_t version = 1;
        std::string purpose = "reference_index";
    };
    /// @brief 导出器实际生成的有限元数据形态，只在 NativeFile 边界编码 JSON。
    using FileMetadata = std::variant<PayloadMetadata,
        ContextMetadata,
        BlockMetadata,
        SerializedShaderMetadata,
        ProgramMetadata,
        SubrangeMetadata,
        IndexMetadata>;
    struct Identity {
        std::string provider, family, format_version;
    };
    struct Locator {
        std::string format;
        std::uint32_t version = 0;
        std::vector<std::uint8_t> bytes;
    };
    /// @brief 冻结的来源引用；代次与 ordinal 保留完整 uint64，locator 保留数值字节数组。
    struct SourceReference {
        Identity identity;
        std::string adapter_revision, reader_revision, catalog_id, source_id;
        std::uint64_t source_generation = 0;
        std::string asset_id, source_path, source_revision, type_id;
        std::uint64_t ordinal = 0;
        std::optional<std::string> native_key;
        Locator locator;
    };
    /// @brief 解压后目录前缀中的逐槽位置。encoded_byte只在有完整字节范围时存在。
    struct ScriptStringEntry {
        std::size_t ordinal = 0, pointer_offset = 0;
        std::string pointer, state;
        std::optional<std::size_t> offset, length, nul_offset;
        std::optional<std::uint32_t> encoded_byte;
        std::optional<std::string> text;
    };
    struct ScriptStringComponent {
        std::string path;
        std::uint64_t size = 0;
        std::optional<std::string> revision;
    };
    struct ScriptStringBlock {
        std::uint64_t body_offset = 0, file_offset = 0;
        std::uint32_t body_length = 0;
        std::uint64_t file_length = 0;
        std::uint32_t component = 0;
    };
    /// @brief 源表坐标和校验与同包原字节绑定，资产仅作为本次冻结来源的见证。
    struct ScriptStringIndex {
        std::string format = "ff24.source-scriptstrings.v1";
        SourceReference source;
        std::string path = "directory-prefix.bin", sha256;
        std::string coordinate_space = "effective_decompressed_body";
        std::size_t offset = 0, length = 0, header_length = 16, count_offset = 0, pointer_offset = 8;
        std::size_t count = 0, slots_offset = 32;
        std::string table_pointer, state, physical_mapping;
        std::vector<ScriptStringComponent> components;
        std::vector<ScriptStringBlock> compressed_blocks;
        std::vector<ScriptStringEntry> entries;
    };
    struct ScriptStringField {
        std::size_t block = 0, offset = 0;
        std::uint32_t raw_u32 = 0;
        std::string state;
    };
    struct Origin {
        std::optional<std::size_t> physical;
        std::size_t length = 0, stream = 0;
        std::optional<std::size_t> record;
    };
    struct PhysicalBlock {
        std::size_t id = 0;
        Origin origin;
        std::string path;
        std::size_t file_offset = 0;
        bool runtime_zeroed = false;
    };
    /// @brief 运行时零填充区没有文件偏移；path 仍明确写为 null。
    struct ZeroedBlock {
        std::size_t id = 0;
        Origin origin;
        std::optional<std::string> path;
        bool runtime_zeroed = true;
    };
    using Block = std::variant<PhysicalBlock, ZeroedBlock>;
    struct LoaderWrite {
        std::size_t source = 0, slot = 0, width = 0;
        std::optional<std::size_t> target;
        std::size_t target_offset = 0;
        std::string loader_value;
        bool pointer_binding = false;
    };
    /// @brief 物理来源索引与可移植的 block/offset 引用；loader_value 仅保留原始证据。
    struct NativeIndex {
        std::uint32_t schema_version = 1;
        std::string format = "ff24.native-serialization.v1";
        SourceReference asset;
        std::string type_id;
        std::uint32_t kind = 0;
        std::uint64_t ordinal = 0;
        std::optional<std::string> key;
        std::string coverage = "physical_serialization_and_loader_references", source;
        std::array<std::size_t, 2> header_range{};
        std::vector<Block> blocks;
        std::vector<LoaderWrite> loader_writes;
        std::string loader_values;
        std::string source_scriptstrings = "context/scriptstrings.json";
        std::vector<ScriptStringField> scriptstring_fields;
    };
    struct PrettyWriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PrettyWriteOptions() {
            prettify = true;
        }
    };
    /// @brief 完整编码成功后才发布字符串，不解析已编码的文件元数据。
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
}

template<> struct glz::meta<qcodex::asset_readers::ff24::catalog_detail::original::PayloadMetadata> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "rawfile_storage" && !value;
        }
        return false;
    }
};
