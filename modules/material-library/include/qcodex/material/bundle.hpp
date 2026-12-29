#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::material {
    /**
     * @brief 共享着色算法的 HLSL 资源及响应接口声明。
     * @note 提供方拥有的文本，不保存原生资产字节或游戏安装内路径。
     */
    struct ModelDefinition {
        std::string id, attributes, source;
        /// @note HLSL 模型正文之前需要的提供方值声明。
        std::vector<std::string> hlsl_libraries;
        bool surface_response = false, conditional_surface_response = false;
        /// @brief 可选射线表面适配正文；复用该模型的真实 BRDF，空值表示只提供既有表面合同。
        std::string ray_source;
        /// @brief 可选路径分量适配；显式提供同一实际 BSDF 的 C 系数与独立项，供首命中屏幕处理使用。
        std::string ray_components_source;
        /// @brief 在本模型入口前按序装配的共享 HLSL 模型正文；路径由集合拥有，可访问已生成的引擎绑定。
        /// @note 与普通数值库分别装配，不改变库的符号归属或引擎预处理约束。
        std::vector<std::string> hlsl_shared_sources;
    };
    /**
     * @brief 带身份和修订的本机程序与算法资源视图，files 借用只读声明和 HLSL 文本。
     * @note 路径与模型元数据由集合拥有；文本由装配方保证在全部消费者使用期间有效。
     * 内置资源使用进程生命周期的静态存储，复制视图不复制正文。revision 不是内容摘要。
     */
    struct Bundle {
        std::string id, revision;
        std::map<std::string, std::string_view, std::less<>> files;
        std::vector<ModelDefinition> models;
        std::string provider_id;
        /// @brief 提供方完整编写的图形阶段。文件按顺序拼接，不注入公共表面或帧接口。
        struct GraphicsPhase {
            std::string name;
            std::vector<std::string> files, vertices, fragments;
        };
        /// @brief 按算法名装配专属入口；材质实例仍按同一声明准备和核验。
        std::map<std::string, std::vector<GraphicsPhase>, std::less<>> graphics;
    };
}
