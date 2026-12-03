#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../fastfile.hpp"
#include <map>
#include <set>
namespace qcodex::asset_readers::ff24::native::serialization {
    struct NativeBlock {
        std::optional<std::size_t> physical;
        std::size_t length = 0, stream = 0;
        std::optional<std::size_t> record;
    };
    struct NativeLink {
        std::size_t source = 0, slot = 0, width = 0;
        std::optional<std::size_t> target;
        std::size_t target_offset = 0;
        std::uint64_t loader_value = 0;
        bool pointer_binding = false;
        std::optional<std::uint64_t> waiting;
    };
    /// @brief FF24 字段的原始u32局部表序号及其导出块内位置。
    struct NativeScriptStringField {
        std::size_t block = 0, offset = 0;
        std::uint32_t index = 0;
    };
    class Capture final {
    public:
        std::optional<std::size_t> record;
        /// @brief 首遍只保留记录所有权及依赖边，避免收集整个前缀的逐字段写入。
        bool planning = false;
        /// @brief 第二遍仅捕获该记录闭包；空optional表示当前调用未限定记录。
        std::optional<std::set<std::size_t>> selected_records;
        /// @brief 取得原始记录间的传递依赖，包括copy来源和对旧记录的后续写入。
        std::set<std::size_t> required_records(std::size_t ordinal, std::uint64_t header) const;
        bool take(std::uint64_t,
            std::optional<std::size_t>,
            std::size_t,
            std::size_t,
            diagnostics::Failure &operation_failure);
        bool copy(std::uint64_t, std::uint64_t, std::size_t, diagnostics::Failure &operation_failure);
        bool write(std::uint64_t, std::uint64_t, std::size_t, bool future, diagnostics::Failure &operation_failure);
        bool range(std::uint64_t,
            std::size_t,
            std::pair<std::size_t, std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;
        std::optional<std::pair<std::size_t, std::size_t>> extent(std::uint64_t) const;
        /// @brief 在选择闭包内记录源字段；仅保留可以回到原始块的范围。
        void script_string_field(std::uint64_t, std::uint32_t);
        std::vector<NativeScriptStringField> script_string_fields;
        std::pair<std::vector<std::pair<std::size_t, NativeBlock>>, std::vector<NativeLink>> finish(
            std::size_t ordinal, std::uint64_t header) &&;

    private:
        struct Origin {
            std::size_t block = 0, offset = 0, length = 0;
        };
        std::optional<std::pair<std::size_t, std::size_t>> origin(std::uint64_t, std::size_t) const;
        bool bind(std::uint64_t, Origin, diagnostics::Failure &operation_failure);
        std::vector<NativeBlock> blocks;
        std::vector<NativeLink> links;
        std::map<std::uint64_t, Origin> origins;
        std::map<std::uint64_t, std::vector<std::size_t>> pending;
        std::map<std::size_t, std::set<std::size_t>> record_edges;
        std::map<std::uint64_t, std::vector<std::size_t>> record_pending;
        bool captures_current() const;
    };
    struct NativeShader {
        std::string label;
        Bytes header;
        std::optional<std::pair<std::size_t, std::size_t>> resident;
    };
    struct NativeSerialization {
        std::vector<std::pair<std::size_t, NativeBlock>> blocks;
        std::vector<NativeLink> links;
        std::vector<NativeScriptStringField> script_string_fields;
        Bytes header;
        std::pair<std::size_t, std::size_t> header_range;
        std::map<std::size_t, std::pair<std::size_t, std::size_t>> payloads;
        std::vector<NativeShader> shaders;
    };
    bool read_native(Reader &,
        const Directory &,
        std::size_t ordinal,
        NativeSerialization &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff24::native::serialization
