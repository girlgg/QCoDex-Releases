#pragma once
#include "tag0.hpp"

namespace qcodex::asset_readers::ff24::native::model_cloth {
    /// @brief 某个原state的操作下标列表；空列表保持真实空态，不代替初始化或运行门。
    struct SourceState {
        std::uint32_t item = 0;
        std::vector<std::uint32_t> operators;
    };
    /// @brief 原ClothData有序关系及各state的实际操作，不创建运行时操作或选择默认state。
    struct SourceCloth {
        std::uint32_t item = 0, index = 0;
        std::vector<std::uint32_t> simulations, buffers, transform_sets, operators, transitions, actions;
        std::vector<SourceState> states;
    };
    /** @brief 已验证的布料TAG0源图与布料专有关系；字节视图借用源blob。 */
    struct SourceDocument : tag0::SourceDocument {
        std::vector<SourceCloth> cloths;
    };
    /** @brief 读取布料TAG0源图并额外核验状态与操作的文件关系。
     * @param[out] output 仅所有源关系核验成功后替换；字节视图借用blob。
     */
    bool read_source(ByteSpan blob, SourceDocument &output, diagnostics::Failure &failure, std::stop_token stop);
}
