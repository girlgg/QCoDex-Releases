#pragma once
#include <qcodex/asset/source.hpp>
#include <span>
namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 已从所属版本的根布局读出的文件存储属性。plain 仅用于 RawFile。
    struct FileStorage {
        enum class Kind {
            raw,
            lua,
            gsc,
            debug
        } kind;
        std::uint32_t key = 0, plain = 0;
        bool compressed = false;
    };
    /// @brief 根据原生扩展名散列恢复已知后缀，未知时保留二进制。
    std::string rawfile_path(std::uint32_t key);
    /// @brief 解析逻辑文件并在成功后同时发布数据预览与导出字节。
    bool project_file(
        asset::SourceRecord &, FileStorage, std::span<const std::uint8_t>, diagnostics::Failure &, std::stop_token);
}
