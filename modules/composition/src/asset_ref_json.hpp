#pragma once
#include <qcodex/asset/source_ref.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/path.hpp>
template<> struct glz::meta<qcodex::asset::AssetRef> {
    using T = qcodex::asset::AssetRef;
    static constexpr auto read_path = [](T &value, const std::string &text, glz::context &context) {
        qcodex::diagnostics::Failure failure;
        if (!qcodex::io::decode_path(text, value.source_path, failure)) {
            context.error = glz::error_code::syntax_error;
        } else {
            value.source_path.make_preferred();
        }
    };
    static constexpr auto write_path = [](const T &value) {
        const auto text = value.source_path.generic_u8string();
        return std::string(reinterpret_cast<const char *>(text.data()), text.size());
    };
    static constexpr auto value = glz::object("identity",
        &T::identity,
        "adapter_revision",
        &T::adapter_revision,
        "reader_revision",
        &T::reader_revision,
        "catalog_id",
        &T::catalog_id,
        "source_id",
        &T::source_id,
        "asset_id",
        &T::asset_id,
        "source_generation",
        qcodex::serialization::IntegerField<&T::source_generation>::value,
        "ordinal",
        qcodex::serialization::IntegerField<&T::ordinal>::value,
        "source_path",
        glz::custom<read_path, write_path>,
        "source_revision",
        &T::source_revision,
        "type_id",
        &T::type_id,
        "source_observation",
        &T::source_observation,
        "native_key",
        &T::native_key,
        "payload",
        &T::payload,
        "object_key",
        &T::object_key);
};
