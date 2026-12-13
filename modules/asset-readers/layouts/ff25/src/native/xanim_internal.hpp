#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "xanim.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <bit>
#include <format>
#include <numeric>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::asset_readers::ff25::native::xanim {
    namespace a = asset;
    using Bytes = fastfile::Bytes;
    using Span = fastfile::ByteSpan;
    constexpr std::uint32_t sentinel = UINT32_MAX;
    struct Reader {
        Span bytes;
        bool has(std::size_t at, std::size_t size) const {
            return at <= bytes.size() && size <= bytes.size() - at;
        }
        template<class T>
        bool read(std::size_t at, T &operation_output, diagnostics::Failure &operation_failure) const {
            if (!has(at, sizeof(T))) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message(
                        "message.xanim-internal.short_read_b_at", {sizeof(T), std::format("{:#x}", at)})};
                return false;
            }
            operation_output = scalar<T>(at);
            return true;
        }
        template<class T> T get(std::size_t at, T fallback = {}) const {
            return has(at, sizeof(T)) ? scalar<T>(at) : fallback;
        }
        std::optional<std::size_t> offset(std::size_t at, bool nonzero = false) const {
            if (!has(at, 4)) {
                return {};
            }
            const auto v = scalar<std::uint32_t>(at);
            return v == sentinel || (nonzero && !v) ? std::nullopt : std::optional<std::size_t>(v);
        }

    private:
        template<class T> T scalar(std::size_t at) const {
            if constexpr (std::is_same_v<T, float>) {
                return std::bit_cast<float>(scalar<std::uint32_t>(at));
            } else {
                std::uint64_t value = 0;
                for (std::size_t n = 0; n < sizeof(T); ++n) {
                    value |= std::uint64_t(bytes[at + n]) << (8 * n);
                }
                using U = std::make_unsigned_t<T>;
                return std::bit_cast<T>(static_cast<U>(value));
            }
        }
    };
    using Diagnostics = std::vector<a::DataDiagnostic>;
    inline void diag(Diagnostics &d, std::string code, localization::Text text) {
        d.push_back({std::move(code), std::move(text)});
    }
    struct Header {
        std::uint16_t nf = 0, h1c = 0, identifiers = 0;
        std::uint32_t wide_frame_words = 0;
        std::uint8_t streams = 0;
        float fps = 0, reciprocal = 0;
        std::array<std::uint16_t, 9> counts{};
    };
    struct Input {
        std::uint64_t key = 0;
        std::uint32_t size = 0, flags = 0;
        std::optional<Bytes> payload;
    };
    struct Channel {
        std::size_t cls = 0, ordinal = 0;
        std::optional<std::uint16_t> bone, k;
        std::vector<std::uint16_t> ns;
        std::optional<std::size_t> frames;
        std::optional<std::pair<std::size_t, std::size_t>> directory;
        std::optional<a::AnimI2> xy;
        std::optional<a::AnimI4> quaternion;
    };
    struct Walk {
        std::vector<Channel> channels;
        std::size_t end = 0;
    };
    using Frames = std::vector<std::vector<std::vector<std::uint32_t>>>;
    using PoolValue = std::array<std::int32_t, 4>;
    using Pools = std::vector<std::optional<std::vector<std::vector<PoolValue>>>>;
    struct Region {
        std::vector<std::pair<a::Vec3, a::Vec3>> windows;
        std::vector<a::Vec3> translations;
        std::vector<std::uint64_t> hashes;
        std::size_t end = 0;
        bool explicit_hash_table = false;
    };
    /// @brief 动画轨道数值的持久结构；窄整数仍使用 CBOR 数字数组，而非 byte string。
    template<class T> struct StoredCurve {
        std::vector<std::uint32_t> frames;
        std::vector<T> values;
    };
    template<class T> struct StoredScalar {
        T value;
    };
    template<class T> struct StoredAnimated {
        StoredCurve<T> track;
    };
    template<class T> struct StoredScaled {
        double bias = 0, scale = 0;
        StoredCurve<T> track;
    };
    struct StaticFloatEntry {
        StoredScalar<double> static_float;
    };
    struct StaticByteEntry {
        StoredScalar<std::uint16_t> static_u8;
    };
    struct FloatEntry {
        StoredAnimated<double> animated_float;
    };
    struct IntegerEntry {
        StoredAnimated<std::uint16_t> animated_u16;
    };
    struct ScaledIntegerEntry {
        StoredScaled<std::uint16_t> animated_u16_scaled;
    };
    struct ScaledByteEntry {
        StoredScaled<std::uint16_t> animated_u8_scaled;
    };
    using StoredEntry = std::variant<std::string,
        StaticFloatEntry,
        StaticByteEntry,
        FloatEntry,
        IntegerEntry,
        ScaledIntegerEntry,
        ScaledByteEntry>;
    /// @brief ff25.animation/1 的 track_block 原始解码结果，未知物理语义保持未解释。
    struct TrackSnapshot {
        std::vector<double> biases;
        std::vector<std::uint16_t> bone_order;
        std::vector<StoredEntry> entries;
        std::uint16_t scale_bias_count = 0;
        std::array<std::uint16_t, 9> segments{};
        std::size_t stride = 0;
        std::vector<double> scales;
    };
    struct Track {
        a::AnimTrackBlock shared;
        TrackSnapshot native;
    };
    struct StreamSnapshot {
        std::uint32_t flags = 0;
        std::uint64_t key = 0;
    };
    /// @brief 动画解码的私有快照；诊断提前结束时 frame_domain/track_block 保留显式 null。
    struct AnimationSnapshot {
        std::array<std::uint16_t, 9> channel_counts{};
        std::uint16_t declared_stream_count = 0;
        std::optional<std::string> frame_domain;
        std::vector<StreamSnapshot> streams;
        std::optional<TrackSnapshot> track_block;
    };
    struct EventSnapshot {
        std::uint16_t param = 0, type_raw = 0;
    };
    struct SnapshotOptions : glz::opts {
        constexpr SnapshotOptions() {
            format = glz::CBOR;
            skip_null_members = false;
        }
    };
    template<class T>
    bool store_snapshot(
        const T &snapshot, std::string_view format, a::ProviderPayload &output, diagnostics::Failure &failure) {
        Bytes wire;
        if (const auto error = glz::write<SnapshotOptions{}>(snapshot, wire)) {
            failure = diagnostics::Failure{"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        output = {"native", std::string(format), 1, std::move(wire)};
        return true;
    }
    inline constexpr std::array<const char *, 9> class_names = {
        "zero_rot", "r2a", "r3a", "r2s", "r3s", "tb", "tu", "ts", "zt"};
    inline bool keyed(std::size_t c) {
        return c == 1 || c == 2 || c == 5 || c == 6;
    }
    bool walk(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        std::size_t,
        Diagnostics &,
        Walk &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool frames(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        const Walk &,
        Diagnostics &,
        Frames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool pools(Reader,
        const AnimationPayloadLayout &,
        std::span<const Input>,
        const Walk &,
        Diagnostics &,
        Pools &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    void check_frames(
        Reader, const AnimationPayloadLayout &, const Header &, const Walk &, const Frames &, Diagnostics &);
    bool region(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        Diagnostics &,
        Region &operation_output,
        diagnostics::Failure &operation_failure);
    bool events(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        Diagnostics &,
        std::vector<a::AnimEvent> &operation_output,
        diagnostics::Failure &operation_failure);
    bool static_tail(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        const Walk &,
        const Region &,
        Diagnostics &,
        std::vector<std::uint64_t> &operation_output,
        diagnostics::Failure &operation_failure);
    bool tracks(Reader,
        const AnimationPayloadLayout &,
        const Header &,
        Diagnostics &,
        std::optional<Track> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool decode(std::string,
        const Header &,
        const AnimationPayloadLayout &,
        std::span<const Input>,
        a::AnimDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native::xanim
