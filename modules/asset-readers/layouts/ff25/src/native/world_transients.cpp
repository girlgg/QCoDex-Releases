#include <qcodex/io/error.hpp>
#include <qcodex/measurement/scope.hpp>
#include "world_transients.hpp"
#include "world_source.hpp"
#include "model_record.hpp"
#include "fastfile/zone/source_requests.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <cmath>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native {
    namespace ff = fastfile;
    namespace {
        /// @brief 根分区的原光照网格结构，经当前来源配置验证并由图保有寿命。
        const FeatureRecord &neural_grid_record(const FeatureLayouts &layouts) {
            const auto &links = *layouts.roots.at(42).fallback->child("table_80");
            return *links.element->child("buffer_table")->element;
        }

        class WorldInputLease final : public asset::ISourceLease {
        public:
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            std::vector<std::pair<std::filesystem::path, bool>> files;
            bool verify(diagnostics::Failure &operation_failure) const override {
                if (!ff::verify_partition_inputs(leases, operation_failure)) {
                    return false;
                }
                for (const auto &[path, regular] : files) {
                    std::filesystem::file_status status;
                    if (!io::query_status(path, status, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_regular_file(status) != regular) {
                        operation_failure =
                            diagnostics::Failure{"source_changed", "Declared transient file membership changed"};
                        return false;
                    }
                }
                return true;
            }
        };

        /** @brief 读取同一原缓冲组的描述符与字节范围，不复制可由图借出的数据。 */
        bool read_neural_grid_buffers(const ff::PackageGraph &graph,
            ff::zone::View group,
            const iw_fastfile::RecordLayout &gpu,
            const iw_fastfile::RecordLayout &row,
            std::span<NeuralGridBuffer> output,
            diagnostics::Failure &failure) {
            std::optional<ff::zone::View> descriptors, payload;
            if (!graph.resolve(group, gpu.at("inline_bytes"), descriptors, failure) ||
                !graph.resolve(group, gpu.at("external_bytes"), payload, failure)) {
                return false;
            }
            if (!descriptors || !payload) {
                failure = {"missing_dependency", "FF25 neural light grid is missing its descriptors or buffer bytes"};
                return false;
            }
            const auto descriptor_size = row.size;
            if (descriptors->size != output.size() * descriptor_size) {
                failure = {"unsupported_layout", "FF25 neural light grid has an unverified buffer table"};
                return false;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*descriptors, fields, failure)) {
                return false;
            }
            for (auto &buffer : output) {
                buffer.flags = ff::zone::decode<std::uint32_t>(fields.subspan(row.at("flags"), 4));
                buffer.offset = ff::zone::decode<std::uint32_t>(fields.subspan(row.at("byte_offset"), 4));
                buffer.stride = ff::zone::decode<std::uint32_t>(fields.subspan(row.at("stride"), 4));
                buffer.count = ff::zone::decode<std::uint32_t>(fields.subspan(row.at("count"), 4));
                const auto size = std::uint64_t(buffer.stride) * buffer.count;
                if (buffer.offset > payload->size || size > payload->size - buffer.offset ||
                    size > std::numeric_limits<std::uint32_t>::max() || (buffer.count && !buffer.stride)) {
                    failure = {"invalid_content", "FF25 neural light grid buffer extends beyond its source allocation"};
                    return false;
                }
                if (size && !graph.subview(*payload, buffer.offset, size, buffer.bytes, failure)) {
                    return false;
                }
                fields = fields.subspan(descriptor_size);
            }
            return true;
        }

        /** @brief 读取原计算通道的 t0–t8 源范围及 cb4 中由状态行直接提供的空间参数。 */
        bool read_neural_grid_state(
            const ff::PackageGraph &graph, ff::zone::View view, NeuralGridState &state, diagnostics::Failure &failure) {
            const ff::LoadedZone *owner;
            const auto *profile = graph.model_layouts(view, failure);
            if (!profile || !graph.origin(view, owner, failure)) {
                return false;
            }
            if (!profile->feature_failure.code.empty()) {
                failure = profile->feature_failure;
                return false;
            }
            const auto &slots = *neural_grid_record(profile->features).child("buffers");
            const auto &base = *slots.element->child("body")->element;
            const auto &layout = owner->session->configured_record_variant(view) ? *base.wire_choice->record : base;
            const auto &wire = layout.wire;
            const auto &gpu = profile->features.buffer.wire;
            const auto &primary = *layout.child("buffer");
            const auto &variants_field = *layout.child("row_buffers");
            const auto &masks_field = *layout.child("index_rows");
            ff::ByteSpan fields;
            if (!graph.bytes(view, fields, failure)) {
                return false;
            }
            if (fields.size() != wire.size) {
                failure = {"unsupported_layout", "FF25 neural light grid state differs from its verified record"};
                return false;
            }
            // MP 087c53db–087c5474 / SP 086362cb–08636364 提取包围盒、整数网格尺寸及单元尺度。
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto shift = axis * 4;
                state.minimum[axis] = ff::zone::decode<float>(fields.subspan(wire.at("minimum") + shift, 4));
                state.maximum[axis] = ff::zone::decode<float>(fields.subspan(wire.at("maximum") + shift, 4));
                state.cells[axis] =
                    ff::zone::decode<std::uint32_t>(fields.subspan(wire.at("cells_per_axis") + shift, 4));
                if (!std::isfinite(state.minimum[axis]) || !std::isfinite(state.maximum[axis])) {
                    failure = {"invalid_content", "FF25 neural light grid has non-finite bounds"};
                    return false;
                }
            }
            state.cell_size = ff::zone::decode<float>(fields.subspan(wire.at("cell_size"), 4));
            const auto count = ff::zone::decode<std::int32_t>(fields.subspan(variants_field.count_offset, 4));
            if (count < 0 || !std::isfinite(state.cell_size)) {
                failure = {"invalid_content", "FF25 neural light grid has invalid spatial or variant data"};
                return false;
            }
            // MP 087c4b22–087c4c30 / SP 08635a12–08635b20 取两组输入。MP 087c568a/087c56b6
            // 将第二组第 0 项分配给 t8，第一组第 7 项分配给 t7。
            ff::zone::View group;
            if (!graph.subview(view, primary.offset, gpu.size, group, failure) ||
                !read_neural_grid_buffers(
                    graph, group, gpu, primary.buffer_inline_element->wire, state.buffers, failure)) {
                return false;
            }
            if (!count) {
                return true;
            }
            std::optional<ff::zone::View> variants, mask_table;
            if (!graph.resolve(view, variants_field.offset, variants, failure) ||
                !graph.resolve(view, masks_field.offset, mask_table, failure)) {
                return false;
            }
            const auto group_stride = variants_field.stride;
            const auto mask_stride = masks_field.stride;
            if (!variants || !mask_table) {
                failure = {"missing_dependency", "FF25 neural light grid variant groups or masks are unbound"};
                return false;
            }
            if (variants->size != std::uint64_t(count) * group_stride || mask_stride != sizeof(std::uint64_t) ||
                mask_table->size != std::uint64_t(count) * mask_stride) {
                failure = {"unsupported_layout", "FF25 neural light grid variant tables have unexpected extents"};
                return false;
            }
            ff::ByteSpan masks;
            if (!graph.bytes(*mask_table, masks, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < std::size_t(count); ++index) {
                ff::zone::View group;
                NeuralGridVariant variant;
                if (!graph.subview(*variants, index * group_stride, group_stride, group, failure) ||
                    !read_neural_grid_buffers(graph,
                        group,
                        gpu,
                        variants_field.buffer_inline_element->wire,
                        std::span(&variant.buffer, 1),
                        failure)) {
                    return false;
                }
                variant.mask =
                    ff::zone::decode<std::uint64_t>(masks.subspan(index * mask_stride, sizeof(variant.mask)));
                state.variants.push_back(variant);
            }
            return true;
        }
    } // namespace

    const FeatureRecord *neural_grid_layout(
        const ff::PackageGraph &graph, ff::zone::View grid, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(grid, failure);
        if (!profile) {
            return nullptr;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return nullptr;
        }
        const auto &layout = neural_grid_record(profile->features);
        if (grid.size != layout.wire.size) {
            failure = {"unsupported_layout", "FF25 neural light grid differs from its verified header"};
            return nullptr;
        }
        return &layout;
    }

    bool read_neural_grid_header(
        const ff::PackageGraph &graph, ff::zone::View grid, NeuralGridHeader &output, diagnostics::Failure &failure) {
        const auto *layout = neural_grid_layout(graph, grid, failure);
        ff::ByteSpan fields;
        if (!layout || !graph.bytes(grid, fields, failure)) {
            return false;
        }
        const auto &states = *layout->child("buffers");
        const auto count = ff::zone::decode<std::int32_t>(fields.subspan(states.count_offset, 4));
        if (count < 0 || std::uint32_t(count) > std::numeric_limits<std::uint32_t>::max() / states.stride) {
            failure = {"invalid_content", "FF25 neural light grid state count exceeds the supported source extent"};
            return false;
        }
        NeuralGridHeader result;
        result.layout = layout;
        result.state_count = static_cast<std::uint32_t>(count);
        // MP 087c6258–087c6277 / SP 08637148–08637167 从原网格头选取回退 SH 的作者坐标。
        if (fields[layout->wire.at("authored_gate")] != 0) {
            auto &point = result.authored_point.emplace();
            for (std::size_t axis = 0; axis < point.size(); ++axis) {
                point[axis] = ff::zone::decode<float>(fields.subspan(layout->wire.at("authored_point") + axis * 4, 4));
                if (!std::isfinite(point[axis])) {
                    failure = {"invalid_content", "FF25 neural light grid has a non-finite authored sampling point"};
                    return false;
                }
            }
        }
        output = result;
        return true;
    }

    bool read_neural_grid_states(const ff::PackageGraph &graph,
        ff::zone::View grid,
        const NeuralGridHeader &header,
        std::vector<std::optional<NeuralGridState>> &output,
        diagnostics::Failure &failure) {
        std::vector<std::optional<NeuralGridState>> states;
        if (header.state_count) {
            const auto &rows = *header.layout->child("buffers");
            const auto &body = *rows.element->child("body");
            std::optional<ff::zone::View> table;
            if (!graph.resolve(grid, rows.offset, table, failure)) {
                return false;
            }
            if (!table) {
                failure = {"missing_dependency", "FF25 neural light grid state table is unbound"};
                return false;
            }
            if (table->size != std::uint64_t(header.state_count) * rows.stride) {
                failure = {"unsupported_layout", "FF25 neural light grid state table differs from its declared count"};
                return false;
            }
            states.resize(header.state_count);
            // MP 087c653b–087c6549 / SP 0863742b–08637439 顺原指针表按光照状态取行。
            for (std::size_t index = 0; index < states.size(); ++index) {
                std::optional<ff::zone::View> view;
                if (!graph.resolve(*table, index * rows.stride + body.offset, view, failure) ||
                    (view && !read_neural_grid_state(graph, *view, states[index].emplace(), failure))) {
                    return false;
                }
            }
        }
        output = std::move(states);
        return true;
    }

    bool read_transient_files(const ff::PackageGraph &graph,
        ff::zone::View header,
        std::vector<TransientFile> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return read_transient_file_fields(graph, header, operation_output, operation_failure, stop);
    }
    struct WorldTransientSources::Impl {
        const ff::PackageLoader &packages;
        source::SourceContext installation;
        std::shared_ptr<const ff::PackageGraph> parent;
        std::uint64_t world;
        std::stop_token stop;
        std::shared_ptr<const std::vector<TransientFile>> files;
        // 同一请求中相邻的消费者可以借用最后一个已核验分区，换区前释放强引用。
        std::uint32_t opens = 0, hits = 0;
        std::optional<std::uint32_t> active_partition;
        std::optional<WorldZoneSource> active_source;
        std::vector<asset::SourceReceipt> receipts;
        // 仅供环境和烘焙光照同步读取。几何读取可独立发布，不跨其调用共享核验。
        std::vector<std::shared_ptr<const asset::ISourceLease>> visibility;
        std::shared_ptr<WorldInputLease> lease = std::make_shared<WorldInputLease>();
    };
    WorldTransientSources::WorldTransientSources(const ff::PackageLoader &packages,
        const source::SourceContext &installation,
        std::shared_ptr<const ff::PackageGraph> parent,
        std::uint64_t world,
        std::stop_token stop)
        : impl(std::make_unique<Impl>(packages, installation, std::move(parent), world & ff::zone::name_mask, stop)) {}
    WorldTransientSources::~WorldTransientSources() = default;
    bool WorldTransientSources::read(std::uint32_t index,
        std::optional<WorldZoneSource> &operation_output,
        diagnostics::Failure &operation_failure) {
        return read_partition(index, operation_output, operation_failure, false);
    }
    bool WorldTransientSources::finish_resolution(diagnostics::Failure &failure) {
        auto visibility = std::move(impl->visibility);
        impl->visibility.clear();
        if (visibility.empty()) {
            return true;
        }
        QCODEX_MEASURE_SCOPE(Ff25::FinishPartitionVisibility);
        QCODEX_MEASURE_QUEUE(Ff25::PartitionVisibilityGroups, visibility.size());
        return ff::verify_partition_inputs(visibility, failure);
    }
    bool WorldTransientSources::read_partition(std::uint32_t index,
        std::optional<WorldZoneSource> &operation_output,
        diagnostics::Failure &operation_failure,
        bool resolving) {
        auto &s = *impl;
        if ((s.stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (s.active_partition == index && s.active_source) {
            const auto &graph = *s.active_source->graph;
            if (resolving ? !graph.verify_partition(s.visibility, operation_failure)
                          : !graph.verify(operation_failure)) {
                return false;
            }
            ++s.hits;
            QCODEX_MEASURE_COUNT(Ff25::WorldPartitionReused, 1);
            operation_output = s.active_source;
            return true;
        }
        s.active_source.reset();
        s.active_partition.reset();
        if (!s.files) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> metadata;
            if (!s.parent->assets_by_name(76, s.world, metadata, operation_failure)) {
                return false;
            }
            if (!metadata) {
                operation_failure =
                    diagnostics::Failure{"input_missing", "World has no verified streaming file manifest"};
                return false;
            }
            // 只有当前有序准备的主包拥有该表时才可按其修订复用。文件存在性、区域和
            // owner_world 仍在下方逐次核验，不保留分区图或把旧的缺失结果带入新请求。
            const auto &source = s.parent->index_source();
            const auto cache = s.parent->zones().front().session->owns(*metadata) ? source.cache.lock() : nullptr;
            const auto key = std::format("ff25.world-files/1:{:016x}:{}", s.world, source.revision);
            if (cache) {
                s.files = cache->get<std::vector<TransientFile>>(key, source.scope);
            }
            if (!s.files) {
                auto files = std::make_shared<std::vector<TransientFile>>();
                if (!read_transient_files(*s.parent, *metadata, *files, operation_failure, s.stop)) {
                    if (operation_failure.code == "invalid_streaminginfo") {
                        operation_failure = {"dependency_unresolved",
                            localization::Text("Invalid world file manifest: ") + operation_failure.message};
                    }
                    return false;
                }
                if (cache && !files->empty() && !s.stop.stop_requested()) {
                    if (!s.parent->verify(operation_failure)) {
                        return false;
                    }
                    auto bytes = sizeof(*files) + files->capacity() * sizeof(TransientFile) + key.size();
                    for (const auto &file : *files) {
                        bytes += file.name.capacity();
                    }
                    diagnostics::Failure unavailable;
                    if (cache->manage(files, bytes, unavailable)) {
                        cache->retain(key, files, bytes, source.epoch, source.scope);
                    }
                }
                s.files = std::move(files);
            }
        }
        if (index >= s.files->size()) {
            operation_failure = diagnostics::Failure{
                "input_missing", std::format("World transient {} is outside its declared file table", index)};
            return false;
        }
        const auto &file = s.files->at(index);
        std::filesystem::path relative;
        if (!io::decode_path(file.name, relative, operation_failure)) {
            return false;
        }
        if (relative.is_absolute()) {
            operation_failure =
                diagnostics::Failure{"unsupported_layout", "Transient filename is not a local file-table member"};
            return false;
        }
        if (relative.extension().empty()) {
            relative += L".ff";
        }
        if (!io::filename_equals(relative.extension(), L".ff")) {
            operation_failure = diagnostics::Failure{"unsupported_layout", "Transient member is not a FastFile"};
            return false;
        }
        const auto path = s.parent->zones()[0].source.path.parent_path() / relative;
        std::filesystem::file_status status;
        if (!io::query_status(path, status, operation_failure)) {
            return false;
        }
        const bool regular = std::filesystem::is_regular_file(status);
        s.lease->files.emplace_back(path, regular);
        if (!regular) {
            operation_failure = diagnostics::Failure{
                "input_missing", std::format("Declared world transient file is unavailable: {}", file.name)};
            return false;
        }
        bool same;
        if (!io::same_file(path, s.parent->zones()[0].source.path, same, operation_failure)) {
            return false;
        }
        auto graph = s.parent;
        if (!same) {
            std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> dependency;
            QCODEX_MEASURE_SCOPE(Ff25::OpenWorldPartition);
            QCODEX_MEASURE_QUEUE(Ff25::WorldPartitionIndex, index);
            ++s.opens;
            QCODEX_MEASURE_COUNT(Ff25::WorldPartitionOpened, 1);
            if (!s.packages.prepare_partition(s.installation,
                    path,
                    *s.parent,
                    {.mode = ff::zone::Scope::Mode::complete, .isolate_failures = true},
                    dependency,
                    operation_failure,
                    s.stop)) {
                return false;
            }
            graph = std::move(dependency);
        }
        const auto &primary = graph->zones()[0];
        std::optional<ff::zone::View> root;
        // 读头只借用当前图，不写入活动分区。先处理输入失效，再返回头部诊断。
        const auto read_header = [&]() {
            for (const auto &record : primary.session->records()) {
                if (record.kind == 42 && record.name_key && (*record.name_key & ff::zone::name_mask) == file.key) {
                    if (record.diagnostic) {
                        operation_failure = diagnostics::Failure{record.diagnostic->code, record.diagnostic->message};
                        return false;
                    }
                    if (!record.header) {
                        operation_failure =
                            diagnostics::Failure{"input_missing", "Declared transient asset has no verified header"};
                        return false;
                    }
                    if (root) {
                        operation_failure = diagnostics::Failure{
                            "dependency_unresolved", "Transient file has ambiguous duplicate world-zone roots"};
                        return false;
                    }
                    root = record.header;
                }
            }
            if (!root) {
                operation_failure = diagnostics::Failure{"input_missing",
                    std::format("Declared world transient {} file {} has no asset with key 0x{:016x}",
                        index,
                        file.name,
                        file.key)};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph->bytes(*root, bytes, operation_failure)) {
                return false;
            }
            const auto *layout = world_partition_layout(*graph, *root, operation_failure);
            if (!layout) {
                return false;
            }
            // SP392 的绘制表从 +0x18 起，分区序号在 +0x14；+0x10 保留为独立原始字段。
            const auto &wire = layout->wire;
            const auto slot = wire.at("partition_index");

            std::uint32_t declared_zone_index;
            if (!ff::u32(bytes, slot, declared_zone_index, operation_failure)) {
                return false;
            }
            std::uint64_t asset_key;
            if (!ff::u64(bytes, wire.at("registered_asset_key"), asset_key, operation_failure)) {
                return false;
            }
            bool declaration_matches = declared_zone_index == index && (asset_key & ff::zone::name_mask) == file.key;
            if (wire.fields.contains("owner_world")) {
                std::uint64_t owner_world;
                if (!ff::u64(bytes, wire.at("owner_world"), owner_world, operation_failure)) {
                    return false;
                }
                declaration_matches = declaration_matches && (owner_world & ff::zone::name_mask) == s.world;
            }
            if (!declaration_matches) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    std::format(
                        "Declared world transient {} file {} key 0x{:016x}: header zone {} differs from file-table index or owner world 0x{:016x}",
                        index,
                        file.name,
                        file.key,
                        declared_zone_index,
                        s.world)};
                return false;
            }

            return true;
        };
        const bool valid = read_header();
        if (!valid) {
            diagnostics::Failure source_failure;
            if (!same && !graph->verify(source_failure)) {
                operation_failure = std::move(source_failure);
            }
            return false;
        }
        QCODEX_MEASURE_SCOPE(Ff25::AcceptWorldPartition);
        if (!primary.source.lease->verify(operation_failure)) {
            return false;
        }
        if (resolving ? !graph->verify_partition(s.visibility, operation_failure) : !graph->verify(operation_failure)) {
            return false;
        }
        if (s.stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        s.receipts.push_back(primary.source);
        // 保留该文件头所消费的完整父图与具名引用约束，不只保留本文件的物理收据。
        s.lease->leases.push_back(graph->source_lease());
        s.active_partition = index;
        s.active_source = WorldZoneSource{std::move(graph), *root};
        operation_output = s.active_source;
        return true;
    }
    bool WorldTransientSources::resolve(ff::zone::View world,
        std::uint32_t partition,
        WorldZoneSource &output,
        diagnostics::Failure &failure) {
        WorldSourceLayout layout;
        if (!world_source_layout(*impl->parent, world, layout, failure)) {
            return false;
        }
        if (partition >= layout.transient_count) {
            failure = {"invalid_content", "FF25 World partition number exceeds the declared table"};
            return false;
        }
        const auto offset = layout.transient_slots + std::size_t(partition) * layout.transient_stride;
        std::optional<ff::zone::View> resident;
        if (!impl->parent->asset_field(world, offset, layout.transient_kind, resident, failure)) {
            return false;
        }
        if (resident) {
            output = {impl->parent, *resident};
            return true;
        }
        std::optional<WorldZoneSource> external;
        if (!read_partition(partition, external, failure, true)) {
            return false;
        }
        if (!external) {
            failure = {"missing_dependency", "World partition has no native asset"};
            return false;
        }
        output = std::move(*external);
        return true;
    }
    std::uint32_t WorldTransientSources::opened() const {
        return impl->opens;
    }
    std::uint32_t WorldTransientSources::reused() const {
        return impl->hits;
    }
    void WorldTransientSources::bind(asset::SourceReceipt &result) const {
        auto combined = std::make_shared<WorldInputLease>(*impl->lease);
        combined->leases.push_back(result.lease);
        for (const auto &source : impl->receipts) {
            result.components.insert(result.components.end(), source.components.begin(), source.components.end());
            result.membership.insert(result.membership.end(), source.membership.begin(), source.membership.end());
        }
        result.lease = std::move(combined);
    }
} // namespace qcodex::asset_readers::ff25::native
