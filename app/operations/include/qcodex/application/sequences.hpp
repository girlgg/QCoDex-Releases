#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/sequences/prepared_scene.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
namespace qcodex::application {
    bool create_sequence(const sequence::Library &,
        const sources::Library &,
        const source::Registration &,
        std::string name,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool open_sequence(const sequence::Library &,
        const sources::Library &,
        std::string_view,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool import_sequence(const sequence::Library &,
        const sources::Library &,
        const std::filesystem::path &,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /** @brief 一个源事件的音频解析结果；未解析时保留别名和原因。 */
    struct SequenceAudioEvent {
        std::string alias, name;
        std::optional<asset::AssetRef> bank;
        std::shared_ptr<const asset::SourceAudio> source;
        localization::Text issue;
        bool overridden = false;
    };
    /** @brief 预览用一次性混音及事件级来源。PCM 从工程零秒开始，保持时间轴时长。 */
    struct SequenceAudio {
        std::map<std::pair<std::uint64_t, std::size_t>, SequenceAudioEvent> events;
        std::map<std::string, std::shared_ptr<const asset::SourceRecord>> banks;
        std::map<std::string, std::shared_ptr<const asset::SourceAudio>> samples;
        std::shared_ptr<const audio::Pcm16> mix;
        std::size_t occurrences = 0;
        localization::Text issue;
        /// @brief 发布前复核实际读取的声库和 PCM 来源。
        bool verify(diagnostics::Failure &) const;
    };
    /** @brief 通过固定目录解析声音事件并准备混音；单条未解析事件保留其诊断。 */
    SequenceAudio prepare_sequence_audio(const catalog::Service &,
        const source::SourceContext &,
        const sequence::Playback &,
        const SequenceAudio *previous,
        std::stop_token);
    /**
     * @brief 已准备场景、来源上下文及不可变预览快照的共同所有权。
     */
    struct PreparedSequence : sequence::PreparedScene {
        source::SourceContext installation;
        std::shared_ptr<const preview::Snapshot> snapshot;
        SequenceAudio audio;
    };
    /**
     * @brief 按值捕获工程、文档标识和请求代次的序列预览请求。
     */
    struct SequencePreviewRequest {
        sequence::Project project;
        std::string document;
        std::uint64_t generation = 0;
    };
    using SequenceProgressSink = std::function<void(localization::Text)>;
    bool prepare_sequence(const sources::Library &,
        const catalog::Service &,
        const preview::Service &,
        const composition::ICharacters &,
        const composition::IWeapons &,
        const SequencePreviewRequest &,
        const PreparedSequence *previous,
        PreparedSequence &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        const SequenceProgressSink & = {});
    /**
     * @brief 准备序列来源的登记、原始引用或组装选择及 LOD。
     */
    struct SequenceSourceRequest {
        source::Registration registration;
        std::optional<asset::AssetRef> native;
        std::optional<composition::ModelSource> composition;
        bool animation = false;
        std::uint32_t lod = 0;
    };
    using SequenceSource = sequence::PreparedSource;
    bool prepare_sequence_source(const sources::Library &,
        const catalog::Service &,
        const composition::ICharacters &,
        const composition::IWeapons &,
        const SequenceSourceRequest &,
        SequenceSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
