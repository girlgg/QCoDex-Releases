#include <qcodex/material_library/bundle.hpp>
namespace qcodex::material_library {
    const material::Bundle &material_declarations() {
        static const auto value = [] {
            material::Bundle bundle;
            const auto &resources = material_bundle();
            bundle.id = resources.id;
            bundle.revision = resources.revision;
            for (const auto &[path, text] : resources.files) {
                if ((path.starts_with("programs/") || path.starts_with("features/")) && path.ends_with(".json")) {
                    bundle.files.emplace(path, text);
                }
            }
            return bundle;
        }();
        return value;
    }
}
