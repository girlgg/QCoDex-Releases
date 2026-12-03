#pragma once
#include <memory>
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
    };
}
