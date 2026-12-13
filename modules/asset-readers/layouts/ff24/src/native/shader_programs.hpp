#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include "streams.hpp"
#include "shader_evidence.hpp"
#include "shader_layouts.hpp"
#include <functional>
#include <map>
#include <tuple>
namespace qcodex::asset_readers::ff24::native {
    bool shader_dxbc_chunks(
        ByteSpan, std::vector<std::string> &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
    /// @brief 读取原始 IW FF24 wrapper/DXBC 身份，不按 shader 名称选择规则。
    class ShaderPrograms final {
    public:
        using Fetch = StreamReader;
        ShaderPrograms(Fetch fetch, std::stop_token cancel) : fetch(std::move(fetch)), cancel(cancel) {}
        bool read(const serialization::Memory &,
            std::size_t shader,
            bool retain,
            ShaderRead &operation_output,
            diagnostics::Failure &operation_failure);
        bool read_source(const ShaderLayouts &,
            ByteSpan header,
            std::optional<ByteSpan> resident,
            ShaderRead &operation_output,
            diagnostics::Failure &operation_failure);

    private:
        bool external(const ShaderLayouts &,
            std::uint64_t,
            std::uint32_t,
            ShaderRead &operation_output,
            diagnostics::Failure &operation_failure);
        bool program(const ShaderLayouts &,
            Bytes,
            std::uint32_t,
            const std::string &,
            ShaderRead &operation_output,
            diagnostics::Failure &operation_failure);
        Fetch fetch;
        std::stop_token cancel;
        /// @brief 外部记录的复用身份包含实际包装头的读取坐标。
        std::map<std::tuple<std::uint64_t, std::uint32_t, std::size_t, std::size_t, std::size_t>, ShaderRead>
            external_records;
    };
} // namespace qcodex::asset_readers::ff24::native
