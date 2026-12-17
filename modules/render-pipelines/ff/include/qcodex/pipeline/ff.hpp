#pragma once
#include <qcodex/pipeline/pipeline.hpp>
namespace qcodex::pipeline {
    /// @brief 创建FF 单模型参考管线，由应用在准备任何文档前装配。
    std::shared_ptr<const Pipeline> make_ff(std::shared_ptr<const materials::Compiler>);
}
