#include "physics_asset_layouts.hpp"
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native::physics_layout {
    namespace {
        using Value = glz::generic_sorted_u64;

        const Value *layout_member(const Value &table, std::string_view key) {
            return table.is_object() && table.contains(key) ? &table.at(key) : nullptr;
        }

        bool string_field(const Value &table, std::string_view key, std::string &output) {
            const auto *value = layout_member(table, key);
            if (!value || !value->is_string() || value->get_string().empty()) {
                return false;
            }
            output = value->get_string();
            return true;
        }

        template<class Integer>
        bool number(const Value &table, std::string_view key, Integer &output, bool optional = false) {
            const auto *value = layout_member(table, key);
            return value ? serialization::read_integer_value(*value, output) : optional;
        }

        template<class Key>
        bool numbered_names(const Value &document, std::string_view name, std::map<Key, std::string> &output) {
            const auto *types = layout_member(document, name);
            if (!types || !types->is_object() || types->get_object().empty()) {
                return false;
            }
            for (const auto &[key, value] : types->get_object()) {
                unsigned code;
                const auto end = key.data() + key.size();
                const auto result = std::from_chars(key.data(), end, code);
                if (result.ec != std::errc{} || result.ptr != end || code > std::numeric_limits<Key>::max() ||
                    !value.is_string() || value.get_string().empty() ||
                    !output.try_emplace(static_cast<Key>(code), value.get_string()).second) {
                    return false;
                }
            }
            return true;
        }

        bool load_type(const Value &definition, Type &type) {
            if (!string_field(definition, "name", type.name) || !number(definition, "size", type.extent) ||
                !number(definition, "format", type.format) || !number(definition, "parent", type.parent, true) ||
                !number(definition, "related", type.related, true)) {
                return false;
            }
            if (const auto *members = layout_member(definition, "members")) {
                if (!members->is_array()) {
                    return false;
                }
                for (const auto &entry : members->get_array()) {
                    Member field;
                    if (!string_field(entry, "name", field.name) || !number(entry, "at", field.offset) ||
                        !number(entry, "type", field.type) || !field.type) {
                        return false;
                    }
                    type.members.push_back(std::move(field));
                }
            }
            if (const auto *ranges = layout_member(definition, "ranges")) {
                if (!ranges->is_array()) {
                    return false;
                }
                constexpr std::array options = {std::pair{"padding", RangeKind::padding},
                    std::pair{"initialization", RangeKind::initialization},
                    std::pair{"empty_storage", RangeKind::empty_storage}};
                for (const auto &entry : ranges->get_array()) {
                    Range range;
                    std::string classification;
                    if (!number(entry, "at", range.offset) || !number(entry, "width", range.bytes) || !range.bytes ||
                        range.offset > type.extent || range.bytes > type.extent - range.offset ||
                        !string_field(entry, "kind", classification)) {
                        return false;
                    }
                    const auto kind = std::ranges::find_if(options, [&](const auto &option) {
                        return option.first == classification;
                    });
                    if (kind == options.end()) {
                        return false;
                    }
                    range.kind = kind->second;
                    type.ranges.push_back(range);
                }
            }
            return true;
        }

        bool check_type(std::span<const Type> types, const Type &type) {
            if (type.name.empty() || type.parent >= types.size() || type.related >= types.size()) {
                return false;
            }
            return std::ranges::all_of(type.members, [&](const Member &member) {
                return member.type < types.size() && member.offset <= type.extent &&
                    types[member.type].extent <= type.extent - member.offset;
            });
        }

        const Member *member_of(std::span<const Type> types, std::uint16_t id, std::string_view name) {
            for (auto scope = id; scope; scope = types[scope].parent) {
                const auto &members = types[scope].members;
                const auto field = std::ranges::find(members, name, &Member::name);
                if (field != members.end()) {
                    return &*field;
                }
            }
            return nullptr;
        }

        bool resolve_field(std::span<const Type> types,
            std::uint16_t id,
            std::string_view path,
            std::uint64_t &at,
            std::uint64_t &width,
            std::uint16_t &target) {
            for (;;) {
                const auto end = path.find('.');
                const auto *field = member_of(types, id, path.substr(0, end));
                if (!field) {
                    return false;
                }
                at += field->offset;
                id = field->type;
                if (end == std::string_view::npos) {
                    width = types[id].extent;
                    target = id;
                    return width != 0;
                }
                path.remove_prefix(end + 1);
            }
        }

        bool read_projections(const Value &document, Layouts &layout, diagnostics::Failure &failure) {
            constexpr auto filename = "ff25-physics-asset-tag0.toml";
            constexpr auto code = "invalid_ff25_physics_tag0_layout";
            const auto *source = layout_member(document, "projection");
            const auto *options = layout_member(document, "relative_data");
            if (!source || !source->is_object() || !options || !number(*options, "root_offset", layout.root_offset) ||
                layout.root_offset < 32 || !number(*options, "minimum_target", layout.minimum_target) ||
                layout.minimum_target < layout.root_offset || layout.minimum_target > UINT32_MAX ||
                !string_field(*options, "sdk_version", layout.sdk_version) || layout.sdk_version.size() != 8) {
                failure = {code, "Missing FF25 relative payload anchors or member projections"};
                return false;
            }
            constexpr std::pair<std::string_view, RelativeElement> element_kinds[] = {
                {"boolean", RelativeElement::boolean},
                {"integer", RelativeElement::integer},
                {"real", RelativeElement::real},
                {"shape_tag", RelativeElement::shape_tag},
                {"string", RelativeElement::string},
                {"sfx", RelativeElement::sfx},
                {"vfx", RelativeElement::vfx}};
            auto projections = *source;
            for (auto &[name, record] : projections.get_object()) {
                std::uint16_t id;
                const auto *fields = layout_member(record, "fields");
                if (!number(record, "type", id) || !id || id >= layout.types.size() || !fields ||
                    !fields->is_object()) {
                    failure = {code, std::format("Invalid FF25 relative payload projection {}", name)};
                    return false;
                }
                record["size"] = std::uint64_t(layout.types[id].extent);
                for (auto &[field_name, field] : record["fields"].get_object()) {
                    std::string path;
                    std::uint64_t at = 0, width;
                    std::uint16_t target;
                    if (!string_field(field, "member", path) ||
                        !resolve_field(layout.types, id, path, at, width, target)) {
                        failure = {code, std::format("Unresolved member path in {}.{}", name, field_name)};
                        return false;
                    }
                    if (const auto *element = layout_member(field, "array_element")) {
                        const auto kind = element->is_string()
                            ? std::ranges::find(element_kinds,
                                  element->get_string(),
                                  &std::pair<std::string_view, RelativeElement>::first)
                            : std::end(element_kinds);
                        if (name != "Root" || kind == std::end(element_kinds) || width != 16) {
                            failure = {code, std::format("Invalid relative array element in {}.{}", name, field_name)};
                            return false;
                        }
                        layout.root_arrays.emplace(field_name, kind->second);
                    }
                    if (name == "Hull") {
                        const auto extent = layout.types[layout.types[target].related].extent;
                        if (!extent) {
                            failure = {code, std::format("Invalid hull row type for {}", field_name)};
                            return false;
                        }
                        layout.hull_strides.emplace(field_name, extent);
                    }
                    field["at"] = at;
                    field["width"] = width;
                }
            }
            const iw_fastfile::RecordLayoutReader reader{projections, filename, code};
            const auto read = [&](std::string_view name,
                                  std::initializer_list<iw_fastfile::RecordLayoutReader::Width> fields) {
                return reader.record(
                    name, false, {}, fields, layout.projections.try_emplace(std::string(name)).first->second, failure);
            };
            if (!read("Root",
                    {{"useCategory", 4},
                        {"flags", 4},
                        {"physicsSystemData", 8},
                        {"constraintGroupCinfo", 8},
                        {"mutableShapeLookup", 48}}) ||
                !read("MutableShapeTable", {{"names", 16}, {"keys", 16}, {"values", 16}}) ||
                !read("ConstraintGroup", {{"directSolverSettings", 16}}) || !read("DirectSolverSettings", {}) ||
                !read("System",
                    {{"bodies_offset", 8}, {"body_count", 4}, {"constraints_offset", 8}, {"constraint_count", 4}}) ||
                !read("Body",
                    {{"shape_offset", 8},
                        {"position", 16},
                        {"orientation", 16},
                        {"name_offset", 8},
                        {"name_bytes", 4},
                        {"motionProperties", 16},
                        {"massDistribution", 8}}) ||
                !read("Motion", {}) ||
                !read("Mass", {{"centerOfMassAndVolume", 16}, {"majorAxisSpace", 16}, {"inertiaTensor", 16}}) ||
                !read("Constraint",
                    {{"bodyA", 8}, {"bodyB", 8}, {"settings_offset", 8}, {"name_offset", 8}, {"name_bytes", 4}}) ||
                !read("Shape", {{"type", 1}, {"properties", 16}}) ||
                !read("Convex", {{"hull", 48}, {"convexRadius", 4}}) ||
                !read("Hull",
                    {{"vertices", 8},
                        {"planes", 8},
                        {"faces", 8},
                        {"indices", 8},
                        {"faceLinks", 8},
                        {"vertexEdges", 8}}) ||
                !read("RelArrayView", {{"offset", 4}, {"size", 4}}) ||
                !read("HullFace", {{"firstIndex", 2}, {"numIndices", 1}}) ||
                !read("HullEdge", {{"faceIndex", 2}, {"edgeIndex", 1}}) || !read("Cylinder", {{"a", 16}, {"b", 16}}) ||
                !read("Box", {{"obb", 64}}) || !read("ConstraintData", {{"type", 1}})) {
                return false;
            }
            if (layout.record("Motion").size != layout.record("Body").fields.at("motionProperties").width ||
                layout.record("DirectSolverSettings").size !=
                    layout.record("ConstraintGroup").fields.at("directSolverSettings").width ||
                layout.record("MutableShapeTable").size !=
                    layout.record("Root").fields.at("mutableShapeLookup").width) {
                failure = {code, "FF25 inline TAG0 records disagree with their enclosing member widths"};
                return false;
            }
            if (!read("RelPtr", {{"offset", 8}}) ||
                !read("RelArray", {{"offset", 8}, {"size", 4}, {"capacityAndFlags", 4}}) ||
                !read("RelString", {{"data", 16}}) || !read("ShapeProperties", {{"properties", 16}}) ||
                !read("PropertySlot", {{"object", 8}}) || !read("ShapeTag", {{"_m_padding", 6}}) ||
                !read("CustomEntrySFX", {{"velocityLimit", 16}, {"dampeningLimit", 16}, {"assetName", 16}}) ||
                !read("CustomEntryVFX", {{"velocityLimit", 16}, {"assetName", 16}}) ||
                !read("Property", {{"propertyKey", 2}}) || !read("ShapeMass", {{"compressedMassProperties", 32}}) ||
                !read("CompressedMass", {{"centerOfMass", 8}, {"inertia", 8}, {"majorAxisSpace", 8}}) ||
                !read("MotorBase", {{"type", 1}, {"padding", 7}})) {
                return false;
            }
            const auto &convex = layout.record("Convex");
            const auto &hull = layout.record("Hull");
            const auto &array = layout.record("RelArrayView");
            const auto after_parent = [&](std::string_view name, std::size_t parent) {
                const auto &derived = layout.record(name);
                return derived.size >= parent && std::ranges::all_of(derived.words, [&](const auto &field) {
                    return field.offset >= parent;
                });
            };
            if (convex.fields.at("hull").width != hull.size ||
                !std::ranges::all_of(hull.words,
                    [&](const auto &field) {
                return field.width == array.size;
            }) ||
                layout.hull_strides.at("vertices") < sizeof(float) * 3 ||
                layout.hull_strides.at("planes") < sizeof(float) * 4 || layout.hull_strides.at("indices") != 1 ||
                layout.hull_strides.at("faces") != layout.record("HullFace").size ||
                layout.hull_strides.at("faceLinks") != layout.record("HullEdge").size ||
                layout.hull_strides.at("vertexEdges") != layout.record("HullEdge").size ||
                !after_parent("Convex", layout.record("Shape").size) || !after_parent("Cylinder", convex.size) ||
                !after_parent("Box", convex.size)) {
                failure = {code, "FF25 hull descriptors, related rows or derived extents disagree"};
                return false;
            }
            for (const auto &[name, record] : projections.get_object()) {
                if (!layout.projections.contains(name) && !read(name, {})) {
                    return false;
                }
            }
            return true;
        }

        bool read_variants(const Value &document, Layouts &layout, diagnostics::Failure &failure) {
            constexpr auto code = "invalid_ff25_physics_tag0_layout";
            const auto *geometry = layout_member(document, "shape_projection");
            if (!numbered_names(document, "shape_type", layout.shape_types) ||
                !numbered_names(document, "constraint_type", layout.constraint_types) || !geometry ||
                !number(*geometry, "convex", layout.convex) || !number(*geometry, "sphere", layout.sphere) ||
                !number(*geometry, "capsule", layout.capsule) || !number(*geometry, "cylinder", layout.cylinder) ||
                !number(*geometry, "box", layout.box)) {
                failure = {code, "Invalid FF25 TAG0 variant table or geometry discriminator"};
                return false;
            }
            const auto *variants = layout_member(*geometry, "convex_variants");
            const auto *offsets = layout_member(*geometry, "round_vertex_offsets");
            if (!variants || !variants->is_array() || variants->get_array().empty() || !offsets ||
                !offsets->is_array() || offsets->get_array().size() != layout.round_vertex_offsets.size()) {
                failure = {code, "Missing FF25 convex variant or local vertex evidence"};
                return false;
            }
            for (const auto &entry : variants->get_array()) {
                std::uint8_t value;
                if (!serialization::read_integer_value(entry, value) || !layout.shape_types.contains(value) ||
                    std::ranges::find(layout.convex_projection, value) != layout.convex_projection.end()) {
                    failure = {code, "Invalid or duplicate FF25 convex variant"};
                    return false;
                }
                layout.convex_projection.push_back(value);
            }
            for (std::size_t i = 0; i < layout.round_vertex_offsets.size(); ++i) {
                if (!serialization::read_integer_value(offsets->get_array()[i], layout.round_vertex_offsets[i])) {
                    failure = {code, "Invalid FF25 rounded shape vertex offset"};
                    return false;
                }
            }
            const std::array roles = {layout.convex, layout.sphere, layout.capsule, layout.cylinder, layout.box};
            for (const auto role : roles) {
                if (std::ranges::count(roles, role) != 1 ||
                    std::ranges::find(layout.convex_projection, role) == layout.convex_projection.end()) {
                    failure = {code, "FF25 geometry roles must reference distinct convex variants"};
                    return false;
                }
            }
            return true;
        }

        bool read_properties(const Value &document, Layouts &layout, diagnostics::Failure &failure) {
            constexpr auto filename = "ff25-physics-asset-tag0.toml";
            constexpr auto code = "invalid_ff25_physics_tag0_layout";
            const auto *properties = layout_member(document, "shape_property");
            const auto *wire = layout_member(document, "wire");
            if (!properties || !number(*properties, "compressed_mass", layout.compressed_mass) ||
                !numbered_names(document, "property_type", layout.property_types) ||
                !numbered_names(document, "motor_type", layout.motor_variants) || !wire || !wire->is_object()) {
                failure = {code, "Missing FF25 typed shape properties or motor layouts"};
                return false;
            }
            const auto &shape_mass = layout.record("ShapeMass");
            if (shape_mass.at("compressedMassProperties") < layout.record("Property").size ||
                shape_mass.fields.at("compressedMassProperties").width != layout.record("CompressedMass").size) {
                failure = {code, "FF25 compressed mass declaration disagrees with the shape property"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader reader{*wire, filename, code};
            const auto motor_base = layout.record("MotorBase").size;
            for (const auto &[tag, name] : layout.motor_variants) {
                auto [entry, inserted] = layout.projections.try_emplace(name);
                if (!inserted ||
                    !reader.record(name, false, {}, {{"minForce", 4}, {"maxForce", 4}}, entry->second, failure)) {
                    if (failure.code.empty()) {
                        failure = {code, std::format("Duplicate FF25 motor layout {}", name)};
                    }
                    return false;
                }
                if (entry->second.size < motor_base || !std::ranges::all_of(entry->second.words, [&](const auto &word) {
                    return word.offset >= motor_base;
                })) {
                    failure = {code, std::format("FF25 motor layout {} overlaps its base", name)};
                    return false;
                }
            }
            return true;
        }

        bool read_constraints(const Value &document, Layouts &layout, diagnostics::Failure &failure) {
            constexpr auto code = "invalid_ff25_physics_tag0_layout";
            const auto *selection = layout_member(document, "constraint_projection");
            const auto *sequences = layout_member(document, "constraint_sequence");
            if (!selection || !number(*selection, "limited_hinge", layout.limited_hinge) ||
                !number(*selection, "ragdoll", layout.ragdoll) || layout.limited_hinge == layout.ragdoll ||
                !sequences || !sequences->is_object()) {
                failure = {code, "Missing FF25 constraint roles and atom sequences"};
                return false;
            }
            const auto &records = layout.projections;
            const auto stiffness = records.find("AtomStiffness");
            if (stiffness == records.end() || !stiffness->second.fields.contains("paddings")) {
                failure = {code, "Missing FF25 constraint stiffness padding field"};
                return false;
            }
            const auto types = std::span{layout.types};
            const auto base_size = layout.record("ConstraintData").size;
            for (const auto &[key, definition] : sequences->get_object()) {
                unsigned value;
                const auto end = key.data() + key.size();
                const auto parsed = std::from_chars(key.data(), end, value);
                if (parsed.ec != std::errc{} || parsed.ptr != end || value > UINT8_MAX) {
                    failure = {code, "Invalid FF25 constraint type index"};
                    return false;
                }
                const auto type = layout.constraint_types.find(static_cast<std::uint8_t>(value));
                const auto native = type == layout.constraint_types.end()
                    ? types.end()
                    : std::ranges::find(types, type->second, &Type::name);
                const auto *atoms = layout_member(definition, "atoms");
                if (native == types.end() || !atoms || !atoms->is_array() || atoms->get_array().empty()) {
                    failure = {code, std::format("Invalid FF25 atom sequence for constraint {}", key)};
                    return false;
                }
                ConstraintSequence sequence;
                sequence.native_type = static_cast<std::uint16_t>(native - types.begin());
                std::uint64_t offset = 0, size;
                std::uint16_t target;
                if (!resolve_field(types, sequence.native_type, "atoms", offset, size, target) || offset < base_size ||
                    offset > native->extent || size > native->extent - offset) {
                    failure = {code, std::format("Invalid FF25 atom range for constraint {}", key)};
                    return false;
                }
                sequence.offset = offset;
                sequence.size = size;
                for (const auto &entry : atoms->get_array()) {
                    ConstraintAtom atom;
                    if (!string_field(entry, "member", atom.name) || !number(entry, "tag", atom.tag)) {
                        failure = {code, std::format("Missing FF25 atom member or tag in constraint {}", key)};
                        return false;
                    }
                    const auto *field = member_of(types, target, atom.name);
                    const auto projection = field ? records.find(types[field->type].name) : records.end();
                    const auto valid = projection != records.end() && projection->second.fields.contains("type") &&
                        projection->second.fields.at("type").width == 2;
                    if (!valid || field->offset + projection->second.size > sequence.size ||
                        projection->second.size != types[field->type].extent ||
                        std::ranges::find(sequence.atoms, atom.name, &ConstraintAtom::name) != sequence.atoms.end()) {
                        failure = {
                            code, std::format("Invalid FF25 atom projection {} in constraint {}", atom.name, key)};
                        return false;
                    }
                    const auto &projected = projection->second;
                    for (const auto &[name, width] :
                        std::initializer_list<std::pair<std::string_view, std::size_t>>{{"transformA", 64},
                            {"transformB", 64},
                            {"target_bRca", 48},
                            {"stiffness", stiffness->second.size},
                            {"motor", 8},
                            {"motors", 24}}) {
                        if (const auto slot = projected.fields.find(name);
                            slot != projected.fields.end() && (slot->second.width != width || slot->second.padding)) {
                            failure = {code, std::format("Invalid FF25 atom field {}.{}", atom.name, name)};
                            return false;
                        }
                    }
                    atom.native_type = field->type;
                    atom.offset = sequence.offset + field->offset;
                    atom.size = projection->second.size;
                    atom.tag_offset = projection->second.at("type");
                    sequence.atoms.push_back(std::move(atom));
                }
                if (!layout.constraint_sequences.try_emplace(static_cast<std::uint8_t>(value), std::move(sequence))
                        .second) {
                    failure = {code, "Duplicate FF25 constraint atom sequence"};
                    return false;
                }
            }
            const auto hinge = layout.constraint_sequences.find(layout.limited_hinge);
            if (hinge == layout.constraint_sequences.end() || !layout.constraint_sequences.contains(layout.ragdoll)) {
                failure = {code, "Missing FF25 limited hinge or ragdoll sequence"};
                return false;
            }
            const auto limit = std::ranges::find(hinge->second.atoms, "angLimit", &ConstraintAtom::name);
            if (limit != hinge->second.atoms.end()) {
                const auto &angles = layout.record(types[limit->native_type].name);
                if (angles.fields.contains("minAngle") && angles.fields.at("minAngle").width == 4 &&
                    angles.fields.contains("maxAngle") && angles.fields.at("maxAngle").width == 4) {
                    return true;
                }
            }
            failure = {code, "FF25 limited hinge requires both angle limits"};
            return false;
        }
    }

    bool read_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        Layouts &output,
        diagnostics::Failure &failure) {
        constexpr auto filename = "ff25-physics-asset-tag0.toml";
        constexpr auto code = "invalid_ff25_physics_tag0_layout";
        Value document;
        if (!iw_fastfile::read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        const auto *table = layout_member(document, "type");
        std::uint32_t version;
        if (!number(document, "schema_version", version) || version != 1 || !table || !table->is_array() ||
            table->get_array().empty() || table->get_array().size() > std::numeric_limits<std::uint16_t>::max()) {
            failure = {code, "The FF25 collision TAG0 type table is missing or out of range"};
            return false;
        }
        Layouts layout;
        layout.types.resize(table->get_array().size() + 1);
        for (const auto &entry : table->get_array()) {
            std::uint16_t id = 0;
            if (!number(entry, "id", id) || !id || id >= layout.types.size() || !layout.types[id].name.empty() ||
                !load_type(entry, layout.types[id])) {
                failure = {code, std::format("Invalid or duplicate FF25 collision TAG0 type {}", id)};
                return false;
            }
        }
        const auto types = std::span{layout.types};
        for (const auto &type : types.subspan(1)) {
            if (!check_type(types, type)) {
                failure = {
                    code, std::format("Invalid FF25 collision TAG0 member extent or type reference in {}", type.name)};
                return false;
            }
        }
        for (const auto &type : types.subspan(1)) {
            std::size_t remaining = types.size();
            for (auto scope = type.parent; scope; scope = types[scope].parent) {
                if (!--remaining) {
                    failure = {code, std::format("Cyclic FF25 collision TAG0 parent chain in {}", type.name)};
                    return false;
                }
            }
        }
        if (!read_projections(document, layout, failure) || !read_variants(document, layout, failure) ||
            !read_constraints(document, layout, failure) || !read_properties(document, layout, failure)) {
            return false;
        }
        output = std::move(layout);
        return true;
    }
}
