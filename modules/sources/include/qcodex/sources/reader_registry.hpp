#pragma once

#include <qcodex/source/provider.hpp>

#include <memory>
#include <span>
#include <vector>

namespace qcodex::sources {

    /**
     * @brief 拥有已装配提供方描述，返回的 span 借用本对象存储。
     * @note 构造时核验并冻结应用传入的提供方集合。
     */
    class ReaderRegistry {
    public:
        explicit ReaderRegistry(std::vector<source::ProviderDescriptor> providers);

        [[nodiscard]] std::span<const source::ProviderDescriptor> descriptors() const noexcept;

    private:
        std::vector<source::ProviderDescriptor> provider_descriptors;
    };

} // namespace qcodex::sources
