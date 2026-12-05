#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <QString>
#include <stop_token>
#include <string>

namespace qcodex::desktop {
    bool prepare_saluki_csv(const QString &input, const QString &output, std::string &revision,
        diagnostics::Failure &, std::stop_token);
}
