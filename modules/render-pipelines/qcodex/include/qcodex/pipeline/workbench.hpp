#pragma once
#include <qcodex/pipeline/pipeline.hpp>
namespace qcodex::pipeline {
    /// @brief 创建工作台默认管线，由应用在准备任何文档前装配。
    std::shared_ptr<const Pipeline> make_workbench(std::shared_ptr<const materials::Compiler>);
}
