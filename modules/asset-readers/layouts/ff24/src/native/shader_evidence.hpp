#pragma once
#include <qcodex/serialization/binary.hpp>
#include <qcodex/serialization/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff24::native {
    /// @brief shader 离线读取结果的来源诊断，保留原协议已呈现的英文消息。
    struct ShaderDiagnostic {
        std::string code, message;
    };
    /// @brief 原始 wrapper 与 DXBC 身份；bytes 是完整原始字节串，不是数值数组。
    struct ShaderProgram {
        std::string source, source_sha256, dxbc_sha256;
        std::uint32_t dxbc_size = 0;
        std::vector<std::string> chunks;
        qcodex::serialization::Binary bytes;
        /// @brief 与正文保留策略无关的照明接口签名。
        std::string lighting_signature;
    };
    /**
     * @brief 一次离线 shader 读取的程序或诊断；无正文与未请求均有实际原因。
     * @note 取消或来源变化仍由调用状态报告，不写入可复用缓存。
     */
    struct ShaderRead {
        std::optional<ShaderProgram> program;
        std::optional<ShaderDiagnostic> diagnostic;
    };
    /// @brief inspection 只公开已保留 wrapper 的长度和身份，不公开私有正文。
    struct ShaderProgramInspection {
        const std::string &source, &source_sha256, &dxbc_sha256;
        std::uint32_t dxbc_size = 0;
        const std::vector<std::string> &chunks;
        std::size_t retained_bytes = 0;
    };
}

template<> struct glz::to<glz::JSON, qcodex::asset_readers::ff24::native::ShaderProgram> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        using qcodex::asset_readers::ff24::native::ShaderProgramInspection;
        glz::serialize<glz::JSON>::op<Options>(ShaderProgramInspection{value.source,
                                                   value.source_sha256,
                                                   value.dxbc_sha256,
                                                   value.dxbc_size,
                                                   value.chunks,
                                                   value.bytes.bytes.size()},
            context,
            buffer,
            index);
    }
};
