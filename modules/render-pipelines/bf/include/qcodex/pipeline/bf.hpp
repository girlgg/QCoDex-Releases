#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/pipeline/bf_programs.hpp>

namespace qcodex::pipeline {
    /// @brief 创建使用原生 Frostbite 材质与帧编排的 BF 管线。
    std::shared_ptr<const Pipeline> make_bf(std::shared_ptr<const materials::Compiler> compiler);
}
