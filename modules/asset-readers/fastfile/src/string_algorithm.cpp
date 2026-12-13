#include <qcodex/asset_readers/iw_fastfile/string_algorithm.hpp>
#include <bit>

namespace qcodex::asset_readers::iw_fastfile::strings {
    /** @brief FF24与历史FF25普通字节算法的共同运算。
     * @note 来源为各格式原生字符串helper中的Add/Sub/Mul循环及直接SplitMix分支。
     * FF24 dispatcher RVA 0x0271c8d0，Mul等参数由42个helper直接常量赋值取得；
     * FF25 Beta helper0 RVA 0x08701790，Mul循环0x08704c46使用IMUL与SAR8。
     * 历史A6同族来自其独立helper原指令；各格式参数文件保留取得来源与路由。
     * 研究推导见 research/cross-version/serialization-and-strings/README.md；研究文件不参与构建或运行。
     */
    bool decode_bytes(std::span<std::uint8_t> bytes, const Rule &rule) {
        if (rule.kind == Family::Chain) {
            if (bytes.size() > rule.rotations.size()) {
                return false;
            }
            for (std::size_t index = 0; index < bytes.size(); ++index) {
                bytes[index] = std::rotr(bytes[index], rule.rotations[index]);
            }
            return true;
        }

        auto state = rule.seed;
        for (std::size_t index = 0; index < bytes.size(); ++index) {
            const auto position = static_cast<std::uint32_t>(index);
            std::uint8_t key = 0;
            switch (rule.kind) {
            case Family::Add:
                state += position;
                key = static_cast<std::uint8_t>(state);
                break;
            case Family::Sub:
                state -= position;
                key = static_cast<std::uint8_t>(state);
                break;
            case Family::Mul: {
                // 显式构造SAR32；乘法使用u32回绕，不依赖有符号溢出或右移。
                const auto multiplicand =
                    index == 0 ? state : (state >> 8) | ((state & 0x80000000u) ? 0xff000000u : 0u);
                state = multiplicand * (position + 0x100u);
                key = static_cast<std::uint8_t>(state >> 8);
                break;
            }
            case Family::Chain:
                return false;
            }
            const auto value = bytes[index] == key ? bytes[index] : static_cast<std::uint8_t>(bytes[index] ^ key);
            bytes[index] = std::rotr(value, key & 7);
        }
        return true;
    }

    void decode_splitmix(std::span<std::uint8_t> bytes, std::uint64_t seed) {
        auto state = seed;
        for (auto &byte : bytes) {
            if (!byte) {
                break;
            }
            state += 0x9e3779b97f4a7c15ULL;
            auto mixed = state;
            mixed = (mixed ^ (mixed >> 30)) * 0xbf58476d1ce4e5b9ULL;
            mixed = (mixed ^ (mixed >> 27)) * 0x94d049bb133111ebULL;
            mixed ^= mixed >> 31;
            byte = std::rotr(byte, static_cast<int>(mixed & 7));
        }
    }
}
