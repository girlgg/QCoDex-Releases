#pragma once
#include <QUrl>
#include <string_view>
namespace qcodex::desktop {
    QUrl export_page(std::string_view id);
}
