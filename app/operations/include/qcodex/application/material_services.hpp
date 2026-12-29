#pragma once
#include <memory>
#include <qcodex/pipeline/kind.hpp>
namespace qcodex::preview {
    struct Snapshot;
    struct CaptureSettings;
}
namespace qcodex::pipeline {
    class Pipeline;
}
namespace qcodex::materials {
    class Compiler;
}
namespace qcodex::shader {
    class CompilerCache;
}
namespace qcodex::application {
    /**
     * @brief 启动端创建的共享 shader 缓存与材质编译器，前端复制句柄覆盖后台准备寿命。
     * @note 启动端拥有共享句柄，前端复制句柄以覆盖异步工作寿命。
     */
    struct MaterialServices {
        std::shared_ptr<shader::CompilerCache> shaders;
        std::shared_ptr<const materials::Compiler> compiler;
        /// @brief 应用选择的管线，桌面、捕获与离线准备共享其只读实现。
        std::shared_ptr<const pipeline::Pipeline> workbench, ff, bf;
        /// @brief 按本次请求复制句柄，其他视图和后台作业的选择保持独立。
        std::shared_ptr<const pipeline::Pipeline> select(pipeline::Kind kind) const;
        /// @brief 在材质准备前按完整来源集合选择管线，独立基本体单独检查。
        std::shared_ptr<const pipeline::Pipeline> select(const preview::Snapshot &, bool primitive = false) const;
        /// @brief 解析本次捕获的自动请求并写回实际管线，显式选择仍由对应管线核验。
        std::shared_ptr<const pipeline::Pipeline> select(const preview::Snapshot &, preview::CaptureSettings &) const;
    };
}
