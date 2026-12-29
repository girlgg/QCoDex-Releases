#pragma once
#include <qcodex/material/bundle.hpp>
#include <qcodex/render/pass_renderer.hpp>

namespace qcodex::pipeline {
    /// @brief BF 专属材质声明和完整图形阶段，源码视图借用进程内静态存储。
    material::Bundle bf_programs();

    /// @brief 借用进程内共享的全景和立方图计算程序源码。
    const render::PassSource &bf_panorama_source();

    /// @brief 为已准备全景输入的主天空绑定 BF 程序，保留调用方的附件、深度和采样状态。
    void bind_bf_panorama(render::PassGraphics &pass, const std::string &prefix);
}
