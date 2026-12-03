#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/factory.hpp>

namespace qcodex::preview {
    bool normalize_settings(const SettingsSchema &,
        const Configuration &,
        Configuration &operation_output,
        diagnostics::Failure &operation_failure);
}
