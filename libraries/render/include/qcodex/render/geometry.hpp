#pragma once
#include <qcodex/render/spatial.hpp>
#include <iterator>
#include <stdexcept>
namespace qcodex::render {
    /**
     * @brief 不可变顶点来源的随机读取合同，调用者不取得源数据的可变所有权。
     */
    class GeometryVertexSource {
    public:
        virtual ~GeometryVertexSource() = default;
        virtual std::size_t size() const = 0;
        virtual SceneVertex at(std::size_t) const = 0;
    };
    /**
     * @brief 自有顶点或共享顶点来源的统一读取视图。
     * @note 打包 ABI 值可从保留的不可变来源通道生成；小型用户基本体仍使用自有 vector 构造。
     */
    class GeometryVertices {
    public:
        GeometryVertices() = default;
        GeometryVertices(std::initializer_list<SceneVertex> values) : owned(values) {}
        std::size_t size() const {
            return vertex_source ? vertex_source->size() : this->owned.size();
        }
        bool empty() const {
            return size() == 0;
        }
        SceneVertex at(std::size_t n) const {
            if (n >= size()) {
                throw std::out_of_range("Prepared vertex is outside its source");
            }
            return vertex_source ? vertex_source->at(n) : this->owned[n];
        }
        SceneVertex operator[](std::size_t n) const {
            return at(n);
        }
        void reserve(std::size_t n) {
            if (vertex_source) {
                throw std::logic_error("Prepared source vertices are immutable");
            }
            this->owned.reserve(n);
        }
        void push_back(SceneVertex value) {
            if (vertex_source) {
                throw std::logic_error("Prepared source vertices are immutable");
            }
            this->owned.push_back(std::move(value));
        }
        void source(std::shared_ptr<const GeometryVertexSource> value) {
            std::vector<SceneVertex>{}.swap(this->owned);
            vertex_source = std::move(value);
        }
        bool read_bytes(
            std::size_t, std::span<std::byte>, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        struct Iterator {
            using value_type = SceneVertex;
            using difference_type = std::ptrdiff_t;
            using iterator_concept = std::forward_iterator_tag;
            using iterator_category = std::forward_iterator_tag;
            const GeometryVertices *owner = nullptr;
            std::size_t index = 0;
            value_type operator*() const {
                return owner->at(index);
            }
            Iterator &operator++() {
                ++index;
                return *this;
            }
            Iterator operator++(int) {
                auto prior = *this;
                ++*this;
                return prior;
            }
            bool operator==(const Iterator &) const = default;
        };
        Iterator begin() const {
            return {this, 0};
        }
        Iterator end() const {
            return {this, size()};
        }

    private:
        std::vector<SceneVertex> owned;
        std::shared_ptr<const GeometryVertexSource> vertex_source;
    };
    /**
     * @brief 渲染几何、索引与通道覆盖，不把未声明通道推断为已支持。
     */
    struct MeshGeometry {
        std::uint32_t mesh = 0;
        GeometryVertices vertices;
        std::vector<std::uint8_t> direction_flags;
        std::vector<std::uint32_t> indices, wire_indices;
        std::uint32_t vertex_channels = 0;
        std::vector<std::array<float, 4>> material_values;
        std::shared_ptr<const InstanceSet> placements;
        std::uint32_t lod_level = 0;
        GraphicsState vertex_state;
    };

    /**
     * @brief 单次绘制的状态键与可用视图边界。
     * @note 仅保存 CPU 展示元数据；顶点、索引与实例来源由 RenderScene 持有。
     */
    struct GeometryDrawSummary {
        std::optional<std::uint32_t> state_key;
        std::optional<SpatialBounds> view_bounds;
    };
    /**
     * @brief 几何数量、逐绘制摘要与显示归一化信息。
     */
    struct GeometrySummary {
        std::uint64_t vertex_count = 0, index_count = 0;
        std::vector<GeometryDrawSummary> draws;
        Matrix display_model = identity_matrix;
        std::optional<std::array<Point3, 2>> bounds;
    };
} // namespace qcodex::render
