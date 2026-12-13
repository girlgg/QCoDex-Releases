#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_fx_layout.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <bit>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    namespace {
        using Value = glz::generic_sorted_u64;

        const Value *member(const Value &object, std::string_view name) {
            return object.is_object() && object.contains(name) ? &object.at(name) : nullptr;
        }

        bool alignment(const Value &object, std::string_view name, std::size_t &output) {
            const auto *value = member(object, name);
            return value && serialization::read_integer_value(*value, output) && std::has_single_bit(output) &&
                output <= 4096;
        }

        bool parse_shape_payload(
            const RecordLayoutReader &read, PhysicsShapeLayouts &output, diagnostics::Failure &failure) {
            if (!read.record(
                    "RelativeArray32", false, {}, {{"displacement", 4}, {"count", 4}}, output.relative32, failure) ||
                !read.record("RelativeArray64",
                    false,
                    {},
                    {{"displacement", 8}, {"count", 4}, {"capacityAndFlags", 4}},
                    output.relative64,
                    failure) ||
                !read.record("ShapeHull", false, {}, {}, output.hull, failure) ||
                !read.record("ShapeObject",
                    false,
                    {},
                    {{"vptr", 8},
                        {"sizeAndFlags", 8},
                        {"refCount", 8},
                        {"type", 1},
                        {"dispatchType", 1},
                        {"flags", 2},
                        {"numShapeKeyBits", 1},
                        {"convexRadius", 4},
                        {"userData", 8},
                        {"maxAllowedPenetration", 2},
                        {"properties", output.relative64.size},
                        {"hull", output.hull.size}},
                    output.object,
                    failure) ||
                !read.record("Cylinder",
                    false,
                    {},
                    {{"a", 12}, {"b", 12}, {"cylinderRadius", 4}, {"radialSegmentCount", 4}},
                    output.cylinder,
                    failure) ||
                !read.record("Box",
                    false,
                    {},
                    {{"axis0", 12},
                        {"axis1", 12},
                        {"axis2", 12},
                        {"halfExtent0", 4},
                        {"halfExtent1", 4},
                        {"halfExtent2", 4},
                        {"center", 12},
                        {"translation_w", 4}},
                    output.box,
                    failure) ||
                !read.record("ShapeRelativeSlot", false, {}, {{"displacement", 8}}, output.relative_slot, failure) ||
                !read.record("ShapeScale", false, {}, {{"value", 4}}, output.scale, failure) ||
                !read.record("ShapeProperty", false, {}, {{"propertyKey", 2}}, output.property, failure) ||
                !read.record("ShapeMassProperty",
                    false,
                    {},
                    {{"vptr", 8},
                        {"sizeAndFlags", 8},
                        {"refCount", 8},
                        {"propertyKey", 2},
                        {"centerOfMass", 8},
                        {"inertia", 8},
                        {"majorAxisSpace", 8},
                        {"mass", 4},
                        {"volume", 4}},
                    output.mass,
                    failure) ||
                !read.record("ShapeArrayPair",
                    false,
                    {},
                    {{"shapes", output.relative64.size}, {"scales", output.relative64.size}},
                    output.shapes,
                    failure)) {
                return false;
            }
            for (const auto name : physics_hull_fields) {
                const auto found = output.hull.fields.find(name);
                if (found == output.hull.fields.end() || found->second.padding ||
                    found->second.width != output.relative32.size) {
                    failure = {
                        "invalid_physics_fx_layout", std::format("The shape hull needs its {} descriptor", name)};
                    return false;
                }
            }
            for (const auto &[name, width] : {RecordLayoutReader::Width{"convexRadiusFactorForAabb", 2},
                     RecordLayoutReader::Width{"mutationSignals", 8}}) {
                if (const auto field = output.object.fields.find(name);
                    field != output.object.fields.end() && (field->second.width != width || field->second.padding)) {
                    failure = {"invalid_physics_fx_layout", std::format("Invalid shape field {}", name)};
                    return false;
                }
            }
            return read.record(
                       "ShapeVertex", false, {}, {{"x", 4}, {"y", 4}, {"z", 4}}, output.hull_rows[0], failure) &&
                read.record(
                    "ShapePlane", false, {}, {{"x", 4}, {"y", 4}, {"z", 4}, {"w", 4}}, output.hull_rows[1], failure) &&
                read.record("ShapeFace",
                    false,
                    {},
                    {{"firstIndex", 2}, {"numIndices", 1}, {"minHalfAngle", 1}},
                    output.hull_rows[2],
                    failure) &&
                read.record("ShapeIndex", false, {}, {{"vertexIndex", 1}}, output.hull_rows[3], failure) &&
                read.record("ShapeEdge", false, {}, {{"faceIndex", 2}, {"edgeIndex", 1}}, output.hull_rows[4], failure);
        }

        bool parse_shape_variants(const Value &document,
            const RecordLayoutReader &reader,
            PhysicsShapeLayouts &output,
            diagnostics::Failure &failure) {
            constexpr auto code = "invalid_physics_fx_layout";
            const auto *flags = member(document, "shape_flag_names");
            const auto *kinds = member(document, "shape_kinds");
            const auto read_integer = [&](std::string_view name, auto &out) {
                const auto *value = member(document, name);
                return value && serialization::read_integer_value(*value, out);
            };
            if (!flags || !flags->is_array() || flags->get_array().size() != output.flag_names.size() || !kinds ||
                !kinds->is_object() || !read_integer("mass_property_key", output.mass_key) ||
                !read_integer("cylinder_segment_mask", output.cylinder_segment_mask) ||
                !read_integer("box_translation_marker", output.box_translation_marker) ||
                !read_integer("box_translation_flags", output.box_translation_flags) ||
                (output.box_translation_marker & output.box_translation_flags)) {
                failure = {code, "Invalid physics shape flag or selector declaration"};
                return false;
            }
            for (std::size_t i = 0; i < output.flag_names.size(); ++i) {
                const auto &value = flags->get_array()[i];
                if (!value.is_string()) {
                    failure = {code, "Physics shape flag labels must be strings"};
                    return false;
                }
                output.flag_names[i] = value.get_string();
            }
            if (const auto *sdk = member(document, "inline_sdk_marker")) {
                if (!sdk->is_string() || sdk->get_string().size() != 12) {
                    failure = {code, "Invalid physics shape SDK marker"};
                    return false;
                }
                output.inline_sdk_marker = sdk->get_string();
                if (!reader.record("ShapeInlineTag0",
                        false,
                        {},
                        {{"outer_length", 4},
                            {"outer_marker", 4},
                            {"sdk_length", 4},
                            {"sdk_marker", 12},
                            {"data_length", 4},
                            {"data_marker", 4}},
                        output.inline_tag0,
                        failure)) {
                    return false;
                }
                if (output.inline_tag0.at("data_length") <= output.inline_tag0.at("sdk_length")) {
                    failure = {code, "Physics shape SDK section must precede DATA"};
                    return false;
                }
            }
            constexpr std::string_view names[] = {"convex", "sphere", "cylinder", "box"};
            for (const auto &[name, value] : kinds->get_object()) {
                const auto kind = std::ranges::find(names, name);
                const auto *stored = member(value, "code");
                const auto *label = member(value, "label");
                const auto *tag0_name = member(value, "tag0_name");
                std::uint8_t native_code;
                if (kind == std::end(names) || !stored || !serialization::read_integer_value(*stored, native_code) ||
                    !label || !label->is_string() || label->get_string().empty() ||
                    (output.inline_sdk_marker.empty() &&
                        (!tag0_name || !tag0_name->is_string() || tag0_name->get_string().empty())) ||
                    std::ranges::find(output.variants, native_code, &PhysicsShapeVariant::code) !=
                        output.variants.end()) {
                    failure = {code, std::format("Invalid physics shape variant {}", name)};
                    return false;
                }
                output.variants.push_back({static_cast<PhysicsShapeKind>(kind - std::begin(names)),
                    native_code,
                    tag0_name && tag0_name->is_string() ? tag0_name->get_string() : std::string{},
                    label->get_string()});
            }
            for (const auto kind : {PhysicsShapeKind::convex, PhysicsShapeKind::cylinder, PhysicsShapeKind::box}) {
                if (std::ranges::find(output.variants, kind, &PhysicsShapeVariant::kind) == output.variants.end()) {
                    failure = {code, "Physics shape layout is missing a known type"};
                    return false;
                }
            }
            return true;
        }
    }

    bool read_physics_debug_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        bool has_samples,
        std::string &text,
        PhysicsDebugLayouts &output,
        diagnostics::Failure &failure) {
        constexpr auto code = "invalid_physics_debug_layout";
        Value document;
        if (!read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        const auto *schema = member(document, "schema_version");
        const auto *structures = member(document, "struct");
        unsigned version;
        if (!schema || !serialization::read_integer_value(*schema, version) || version != 1 || !structures ||
            !alignment(document, "mesh_alignment", output.mesh_alignment)) {
            failure = {code, std::format("{} has an invalid schema or mesh alignment", filename)};
            return false;
        }
        const RecordLayoutReader reader{*structures, filename, code};
        if (!reader.record("WorldMeshDebugData", false, physics_debug_groups, {}, output.mesh, failure) ||
            !reader.record("DebugDrawBuffer", false, physics_debug_rows, {}, output.row, failure)) {
            return false;
        }
        for (const auto field : physics_debug_groups) {
            if (!reader.array_count("WorldMeshDebugData", field, 4, output.mesh, failure)) {
                return false;
            }
        }
        auto children = std::span<const std::string_view>{physics_debug_ff24_children};
        if (has_samples) {
            if (!reader.record("Bounds", false, {}, {{"midPoint", 12}, {"halfSize", 12}}, output.bounds, failure)) {
                return false;
            }
            if (!reader.record("PhysicsDebugData",
                    true,
                    children,
                    {{"registered_asset_key", 8},
                        {physics_debug_mesh_field, output.mesh.size},
                        {"pmoveSampleBounds", output.bounds.size},
                        {"bulletSampleBounds", output.bounds.size}},
                    output.root,
                    failure)) {
                return false;
            }
        } else if (!reader.record("PhysicsDebugData",
                       true,
                       children.first(1),
                       {{"registered_asset_key", 8}, {physics_debug_mesh_field, output.mesh.size}},
                       output.root,
                       failure)) {
            return false;
        }

        const auto buffers = [&](std::string_view name,
                                 RecordLayout &record,
                                 std::span<const std::string_view> buffer_fields,
                                 std::span<PhysicsDebugBuffer> layouts) {
            const auto *fields = member(*member(*structures, name), "fields");
            using Element = PhysicsDebugBuffer::Element;
            constexpr std::string_view names[] = {"vec3", "u16", "f32", "u8"};
            constexpr std::size_t widths[] = {12, 2, 4, 1};
            for (std::size_t index = 0; index < buffer_fields.size(); ++index) {
                const auto field = buffer_fields[index];
                if (!reader.array_count(name, field, 4, record, failure)) {
                    return false;
                }
                const auto *definition = member(*fields, field);
                const auto *element = member(*definition, "element");
                const auto *stride = member(*definition, "stride");
                const auto kind =
                    element && element->is_string() ? std::ranges::find(names, element->get_string()) : std::end(names);
                auto &buffer = layouts[index];
                if (kind == std::end(names) || !stride || !serialization::read_integer_value(*stride, buffer.stride) ||
                    buffer.stride < widths[kind - std::begin(names)] || buffer.stride > 65536 ||
                    !alignment(*definition, "alignment", buffer.alignment)) {
                    failure = {code, std::format("{}.{} has an invalid debug element or alignment", name, field)};
                    return false;
                }
                buffer.name = field;
                buffer.slot = record.at(field);
                buffer.count_offset = record.count_at(field);
                buffer.element = static_cast<Element>(kind - std::begin(names));
            }
            return true;
        };
        output.has_samples = has_samples;
        return buffers("DebugDrawBuffer", output.row, physics_debug_rows, output.row_buffers) &&
            (!has_samples || buffers("PhysicsDebugData", output.root, physics_debug_samples, output.sample_buffers));
    }

    bool read_physics_fx_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        PhysicsFxLayouts &output,
        diagnostics::Failure &failure) {
        constexpr auto code = "invalid_physics_fx_layout";
        Value document;
        if (!read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        const auto *schema = member(document, "schema_version");
        const auto *structures = member(document, "struct");
        const auto *target = member(document, "shape_sound_target");
        const auto *labels = member(document, "integrators");
        unsigned version;
        if (!schema || !serialization::read_integer_value(*schema, version) || version != 1 || !structures || !target ||
            !serialization::read_integer_value(*target, output.sound_target) || !labels || !labels->is_array() ||
            !alignment(document, "shape_payload_alignment", output.payload_alignment)) {
            failure = {code, std::format("{} has an invalid schema or payload declaration", filename)};
            return false;
        }
        for (const auto &label : labels->get_array()) {
            if (!label.is_string()) {
                failure = {code, "Physics FX integrator labels must be strings"};
                return false;
            }
            output.integrators.push_back(label.get_string());
        }
        const RecordLayoutReader reader{*structures, filename, code};
        return reader.record("PhysicsFxPipeline",
                   true,
                   {},
                   {{"registered_asset_key", 8}, {"integrator", 4}},
                   output.pipeline,
                   failure) &&
            reader.record(
                "PhysicsFxShape", true, physics_shape_children, {{"registered_asset_key", 8}}, output.shape, failure) &&
            reader.array_count("PhysicsFxShape", "tag0_payload", 4, output.shape, failure) &&
            parse_shape_payload(reader, output.payload, failure) &&
            parse_shape_variants(document, reader, output.payload, failure);
    }

    namespace {
        bool read_legacy_physics_payload(const Value &document,
            const RecordLayoutReader &reader,
            LegacyPhysicsPayloadLayout &output,
            diagnostics::Failure &failure) {
            constexpr auto code = "invalid_physics_asset_layout";
            const auto *legacy = member(document, "legacy");
            const auto *arrays = legacy ? member(*legacy, "hull_arrays") : nullptr;
            const std::string_view item_names[] = {"root", "system", "body", "convex", "name", "crc"};
            const std::string_view patch_names[] = {"physicsSystemData",
                "materials",
                "motionProperties",
                "bodyCinfos",
                "constraintCinfos",
                "name",
                "shape",
                "massDistribution",
                "dragProperties",
                "localFrame"};
            const auto numbers =
                [&](std::string_view table, std::span<const std::string_view> names, auto &output_map) {
                const auto *definitions = legacy ? member(*legacy, table) : nullptr;
                for (const auto name : names) {
                    const auto *value = definitions ? member(*definitions, name) : nullptr;
                    std::uint32_t number;
                    if (!value || !serialization::read_integer_value(*value, number) || !number) {
                        failure = {code, std::format("Invalid FF24 TAG0 binding {}.{}", table, name)};
                        return false;
                    }
                    output_map.emplace(name, number);
                }
                return true;
            };
            if (!numbers("item_types", item_names, output.item_types) ||
                !numbers("patch_types", patch_names, output.patch_types)) {
                return false;
            }
            if (!reader.record("Tag0Root",
                    false,
                    {},
                    {{"physicsSystemData", 8},
                        {"bodyQualityNameCRCLookup", 8},
                        {"materialNameCRCLookup", 8},
                        {"motionPropertiesNameCRCLookup", 8}},
                    output.root,
                    failure) ||
                !reader.record("Tag0System",
                    false,
                    {},
                    {{"materials", 16},
                        {"motionProperties", 16},
                        {"bodyCinfos", 16},
                        {"constraintCinfos", 16},
                        {"name", 8}},
                    output.system,
                    failure) ||
                !reader.record("Tag0Body",
                    false,
                    {},
                    {{"shape", 8},
                        {"name", 8},
                        {"position", 16},
                        {"orientation", 16},
                        {"linearVelocity", 16},
                        {"angularVelocity", 16},
                        {"massDistribution", 8},
                        {"dragProperties", 8},
                        {"localFrame", 8}},
                    output.body,
                    failure) ||
                !reader.record("Tag0Convex", false, {}, {{"hull", 48}}, output.convex, failure) ||
                !reader.record("Tag0Hull",
                    false,
                    {},
                    {{"vertices", 8},
                        {"planes", 8},
                        {"faces", 8},
                        {"indices", 8},
                        {"faceLinks", 8},
                        {"vertexEdges", 8}},
                    output.hull,
                    failure) ||
                !reader.record("Tag0View", false, {}, {{"offset", 4}, {"size", 4}}, output.view, failure) ||
                !reader.record("Tag0Array",
                    false,
                    {},
                    {{"m_data", 8}, {"m_size", 4}, {"m_capacityAndFlags", 4}},
                    output.array,
                    failure)) {
                return false;
            }
            const auto row = [&](std::string_view name, std::initializer_list<RecordLayoutReader::Width> fields) {
                return reader.record(
                    name, false, {}, fields, output.rows.try_emplace(std::string(name)).first->second, failure);
            };
            if (!row("Tag0Vector", {{"x", 4}, {"y", 4}, {"z", 4}, {"w", 4}}) ||
                !row("Tag0Vertex", {{"x", 4}, {"y", 4}, {"z", 4}}) ||
                !row("Tag0Face", {{"firstIndex", 2}, {"numIndices", 1}}) || !row("Tag0Edge", {}) ||
                !row("Tag0Index", {{"index", 1}}) || !row("Tag0CRC", {{"nameCRC32", 4}})) {
                return false;
            }
            if (!arrays || output.convex.fields.at("hull").width != output.hull.size ||
                output.system.fields.at("bodyCinfos").width != output.array.size ||
                output.rows.at("Tag0Vector").size != sizeof(float) * 4) {
                failure = {code, "FF24 TAG0 nested record widths disagree"};
                return false;
            }
            for (const auto &field : output.hull.words) {
                const auto *definition = member(*arrays, field.name);
                const auto *element = definition ? member(*definition, "element") : nullptr;
                const auto *type_name = definition ? member(*definition, "type_name") : nullptr;
                const auto *type = definition ? member(*definition, "item_type") : nullptr;
                const auto target =
                    element && element->is_string() ? output.rows.find(element->get_string()) : output.rows.end();
                LegacyPhysicsPayloadLayout::HullArray array;
                if (field.width != output.view.size || target == output.rows.end() || !type_name ||
                    !type_name->is_string() || type_name->get_string().empty() || !type ||
                    !serialization::read_integer_value(*type, array.type)) {
                    failure = {code, std::format("Invalid FF24 TAG0 hull entry {}", field.name)};
                    return false;
                }
                array.element = &target->second;
                array.type_name = type_name->get_string();
                output.hull_arrays.emplace(field.name, std::move(array));
            }
            if (output.hull_arrays.at("vertices").element != &output.rows.at("Tag0Vertex") ||
                output.hull_arrays.at("faces").element != &output.rows.at("Tag0Face") ||
                output.hull_arrays.at("indices").element != &output.rows.at("Tag0Index") ||
                output.rows.at("Tag0Index").size != 1 || output.rows.at("Tag0CRC").size != 4) {
                failure = {code, "FF24 collision geometry requires its declared vertex, index and face rows"};
                return false;
            }
            return true;
        }
    }

    bool read_physics_asset_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        bool has_private_record,
        std::string &text,
        PhysicsAssetLayouts &output,
        diagnostics::Failure &failure) {
        constexpr auto code = "invalid_physics_asset_layout";
        Value document;
        if (!read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        const auto *structures = member(document, "struct");
        const auto read_number = [&](std::string_view name, auto &out) {
            const auto *value = member(document, name);
            return value && serialization::read_integer_value(*value, out);
        };
        unsigned version;
        if (!structures || !read_number("schema_version", version) || version != 1 ||
            !read_number("sound_target", output.sound_target) || !read_number("visual_target", output.visual_target) ||
            !read_number("effect_target", output.effect_target)) {
            failure = {code, std::format("{} is missing its physics asset schema or target types", filename)};
            return false;
        }
        const RecordLayoutReader reader{*structures, filename, code};
        const auto children = has_private_record ? std::span<const std::string_view>{physics_asset_ff25_children}
                                                 : std::span<const std::string_view>{physics_asset_ff24_children};
        if (!reader.record("PhysicsAsset", true, children, {{"registered_asset_key", 8}}, output.root, failure) ||
            !reader.record("EffectRecord", false, physics_asset_effect_children, {}, output.effect, failure) ||
            !reader.record("AssetSlot", false, {}, {{"asset", 8}}, output.asset_slot, failure)) {
            return false;
        }
        auto &collision = output.model_collision;
        const auto *selection = member(document, "model_collision");
        const auto collision_number = [&](std::string_view name, std::uint32_t &number) {
            const auto *value = selection ? member(*selection, name) : nullptr;
            return value && serialization::read_integer_value(*value, number);
        };
        std::uint32_t selector;
        if (!selection || !collision_number("ragdoll_selector", selector) || selector > UINT8_MAX ||
            !collision_number("physics_kind", collision.physics_kind) ||
            !collision_number("ragdoll_kind", collision.ragdoll_kind) ||
            collision.physics_kind == collision.ragdoll_kind ||
            !collision_number("reference_10_kind", collision.references[0]) ||
            !collision_number("reference_18_kind", collision.references[1]) ||
            !collision_number("reference_20_kind", collision.references[2]) ||
            !collision_number("dependency_kind", collision.dependency_kind) ||
            !alignment(*selection, "record_alignment", collision.alignment) ||
            !alignment(*selection, "dependency_alignment", collision.dependency_alignment) ||
            !alignment(*selection, "tail_alignment", collision.tail_alignment)) {
            failure = {code, std::format("{} is missing a valid model collision selection", filename)};
            return false;
        }
        collision.ragdoll_selector = static_cast<std::uint8_t>(selector);
        if (!reader.record(
                "ModelCollision", false, model_collision_children, {{"selector", 1}}, collision.record, failure) ||
            !reader.array_count("ModelCollision", "dependencies", 1, collision.record, failure) ||
            !reader.record("ModelCollisionDependency", false, {}, {{"asset", 8}}, collision.dependency, failure) ||
            !reader.record("ModelCollisionTail", false, {}, {}, collision.tail, failure)) {
            return false;
        }
        auto &ragdoll = output.ragdoll;
        const auto *ragdoll_options = member(document, "ragdoll");
        const auto ragdoll_number = [&](std::string_view field, std::size_t &number) {
            const auto *value = ragdoll_options ? member(*ragdoll_options, field) : nullptr;
            return value && serialization::read_integer_value(*value, number) && number && number <= 65536;
        };
        if (!ragdoll_number("bone_stride", ragdoll.bone_stride) ||
            (has_private_record &&
                (!ragdoll_number("descriptor_stride", ragdoll.descriptor_stride) ||
                    !ragdoll_number("compact_bound_size", ragdoll.compact_bound_size)))) {
            failure = {code, std::format("{} is missing its Ragdoll row or bound view widths", filename)};
            return false;
        }
        if (has_private_record) {
            if (!reader.record(
                    "RagdollDescriptor", false, ragdoll_descriptor_children, {}, ragdoll.descriptor, failure) ||
                !reader.array_count("RagdollDescriptor", "row_a", 4, ragdoll.descriptor, failure) ||
                !reader.array_count("RagdollDescriptor", "row_b", 4, ragdoll.descriptor, failure)) {
                return false;
            }
            const RecordLayoutReader::Width fields[] = {
                {"registered_asset_key", 8}, {"descriptor", ragdoll.descriptor.size}};
            const auto *build = member(*ragdoll_options, "build_changelist");
            if (!build || !serialization::read_integer_value(*build, ragdoll.build_changelist) ||
                !ragdoll.build_changelist ||
                !reader.record("RagdollAssetCod25", true, ragdoll_ff25_children, fields, ragdoll.cod25, failure) ||
                !reader.array_count("RagdollAssetCod25", "bone_data", 1, ragdoll.cod25, failure) ||
                !reader.record("RagdollAsset", true, ragdoll_ff25_children, fields, ragdoll.root, failure) ||
                !reader.array_count("RagdollAsset", "bone_data", 1, ragdoll.root, failure) ||
                !reader.record("RagdollExtended", true, ragdoll_ff25_children, fields, ragdoll.extended, failure) ||
                !reader.array_count("RagdollExtended", "bone_data", 1, ragdoll.extended, failure)) {
                return false;
            }
            if (ragdoll.cod25.size == ragdoll.extended.size || ragdoll.cod25.size == ragdoll.root.size ||
                ragdoll.cod25.size == ragdoll.compact_bound_size ||
                ragdoll.extended.size == ragdoll.compact_bound_size || ragdoll.compact_bound_size < ragdoll.root.size) {
                failure = {code, std::format("{} has inconsistent Ragdoll bound view widths", filename)};
                return false;
            }
        } else if (!reader.record("RagdollAsset",
                       true,
                       ragdoll_ff24_children,
                       {{"registered_asset_key", 8}},
                       ragdoll.root,
                       failure) ||
            !reader.array_count("RagdollAsset", "bone_data", 1, ragdoll.root, failure)) {
            return false;
        }
        const auto load_row = [&](std::string_view name, std::initializer_list<RecordLayoutReader::Width> fields) {
            auto &row = output.rows.try_emplace(std::string{name}).first->second;
            return reader.record(name, false, {}, fields, row, failure);
        };
        if (!load_row("PayloadByte", {{"value", 1}}) || output.rows.at("PayloadByte").size != 1) {
            if (failure.code.empty()) {
                failure = {code, "Physics asset payload sizes count individual bytes"};
            }
            return false;
        }
        if (has_private_record) {
            if (!load_row("KeyWord", {{"key", 8}}) || !load_row("MaskWord", {{"mask", 4}}) ||
                !load_row("PrivateVectors", {{"vector_00", 16}, {"vector_10", 16}}) || !load_row("PrivateInfo", {}) ||
                !load_row("PrivateIndex", {{"index", 4}}) || !load_row("PrivateLink", {}) ||
                !reader.record(
                    "PrivateRecord", false, physics_asset_private_children, {}, output.private_record, failure)) {
                return false;
            }
        } else if (!load_row("CategoryWord", {{"category", 4}}) || !load_row("RawWord", {})) {
            return false;
        }
        const auto array = [&](std::string_view record_name,
                               RecordLayout &record,
                               std::string_view field,
                               std::size_t count_width,
                               std::string_view element,
                               const RecordLayout &row,
                               PhysicsAssetArrayLayout &value) {
            const auto *fields = member(*member(*structures, record_name), "fields");
            const auto *declaration = member(*fields, field);
            const auto *item = member(*declaration, "element");
            if (!item || !item->is_string() || item->get_string() != element ||
                !alignment(*declaration, "alignment", value.alignment)) {
                failure = {code, std::format("{}.{} has an invalid element or alignment", record_name, field)};
                return false;
            }
            if (count_width) {
                if (!reader.array_count(record_name, field, count_width, record, failure)) {
                    return false;
                }
                value.count_at = record.count_at(field);
            }
            value.row = &row;
            value.slot = record.at(field);
            return true;
        };
        const auto root_array =
            [&](std::string_view field, std::size_t width, std::string_view name, const RecordLayout &row) {
            return array("PhysicsAsset",
                output.root,
                field,
                width,
                name,
                row,
                output.root_arrays.try_emplace(std::string{field}).first->second);
        };
        if (!root_array("payload", 4, "PayloadByte", output.rows.at("PayloadByte")) ||
            !root_array("records", 4, "EffectRecord", output.effect) ||
            !array("EffectRecord", output.effect, "effects", 4, "AssetSlot", output.asset_slot, output.effect_array)) {
            return false;
        }
        for (const auto field : physics_asset_event_slots) {
            if (!root_array(field, 1, "AssetSlot", output.asset_slot)) {
                return false;
            }
        }
        if (has_private_record) {
            if (!root_array("array_10", 4, "KeyWord", output.rows.at("KeyWord")) ||
                !root_array("array_18", 4, "PayloadByte", output.rows.at("PayloadByte")) ||
                !root_array("array_20", 4, "MaskWord", output.rows.at("MaskWord")) ||
                !root_array("private_28", 0, "PrivateRecord", output.private_record)) {
                return false;
            }
            constexpr std::string_view names[] = {"PrivateVectors", "PrivateInfo", "PrivateIndex", "PrivateLink"};
            for (std::size_t index = 0; index < std::size(names); ++index) {
                const auto field = physics_asset_private_children[index];
                const auto element = names[index];
                if (!array("PrivateRecord",
                        output.private_record,
                        field,
                        4,
                        element,
                        output.rows.find(element)->second,
                        output.private_arrays.try_emplace(std::string{field}).first->second)) {
                    return false;
                }
            }
        } else if (!root_array("array_28", 4, "CategoryWord", output.rows.at("CategoryWord")) ||
            !root_array("array_30", 4, "RawWord", output.rows.at("RawWord"))) {
            return false;
        }
        return has_private_record || read_legacy_physics_payload(document, reader, output.legacy_payload, failure);
    }
}
