#pragma once
#include <qcodex/source/context.hpp>
namespace qcodex::desktop {
    inline bool same_preview_installation(const source::SourceContext &a, const source::SourceContext &b) {
        return a == b;
    }
}
