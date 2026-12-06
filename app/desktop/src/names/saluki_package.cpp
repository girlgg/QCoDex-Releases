#include "saluki_package.hpp"
#include <qcodex/compression/lz4.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QtEndian>
#include <algorithm>
#include <cstring>
#include <vector>

namespace qcodex::desktop {
    namespace {
        constexpr quint64 mask = 0x7fffffffffffffff;
        constexpr qint64 size_limit = 512 * 1024 * 1024;

        quint64 name_key(QByteArrayView label, bool bone, bool fastfile, bool legacy = false, bool alias = false) {
            quint64 value = bone || legacy || alias ? 0xcbf29ce484222325 : 0x47f5817a5ef961ba;
            const bool asset = !bone && !fastfile && !legacy && !alias;
            bool previous_slash = false;
            for (unsigned char byte : label) {
                if (byte >= 'A' && byte <= 'Z') {
                    byte += 'a' - 'A';
                }
                if (!bone && !alias && byte == '\\') {
                    byte = '/';
                }
                const bool slash = byte == '/';
                if (asset && slash && previous_slash) {
                    continue;
                }
                previous_slash = slash;
                const int code = asset && byte >= 128 ? int(byte) - 256 : byte;
                value = (value ^ quint64(code)) * 0x100000001b3;
            }
            return value & mask;
        }

        bool convert_file(const QByteArray &bytes, bool bone, bool fastfile, bool alias, QFile &csv, quint64 &accepted,
            diagnostics::Failure &failure, std::stop_token stop) {
            if (bytes.size() < 16 || QByteArrayView(bytes).first(4) != "PNDB") {
                return false;
            }
            const quint32 count = qFromLittleEndian<quint32>(bytes.constData() + 4);
            const quint32 packed_size = qFromLittleEndian<quint32>(bytes.constData() + 8);
            const quint32 raw_size = qFromLittleEndian<quint32>(bytes.constData() + 12);
            if (bytes.size() != 16 + qint64(packed_size) || raw_size > size_limit || quint64(count) * 9 > raw_size) {
                return false;
            }
            if (count == 0 && raw_size == 0 && packed_size == 0) {
                return true;
            }
            std::vector<std::uint8_t> raw;
            const auto *packed = reinterpret_cast<const std::uint8_t *>(bytes.constData() + 16);
            if (!compression::decode_lz4({packed, packed_size}, raw_size, raw, failure, stop)) {
                return false;
            }
            const auto *keys = raw.data() + raw.size() - std::size_t(count) * 8;
            const auto *at = raw.data();
            QByteArray buffer;
            buffer.reserve(256 * 1024);
            for (quint32 index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto *end = static_cast<const std::uint8_t *>(std::memchr(at, 0, keys - at));
                if (!end) {
                    return false;
                }
                const QByteArrayView label(reinterpret_cast<const char *>(at), end - at);
                at = end + 1;
                if (label.isEmpty() || std::ranges::any_of(label, [](unsigned char c) { return c < 32 || c == 127; })) {
                    continue;
                }
                QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
                const QString decoded = decoder(label);
                if (decoder.hasError() || decoded.isEmpty()) {
                    continue;
                }
                const quint64 original = qFromLittleEndian<quint64>(keys + std::size_t(index) * 8) & mask;
                const quint64 key = name_key(label, bone, fastfile, false, alias);
                if (original != (key & mask) &&
                    (bone || fastfile || alias || original != name_key(label, false, false, true))) {
                    continue;
                }
                buffer += QByteArray::number(key, 16).rightJustified(16, '0');
                buffer += ",\"";
                buffer += label.toByteArray().replace("\"", "\"\"");
                buffer += "\"\n";
                ++accepted;
                if (buffer.size() >= 256 * 1024) {
                    if (csv.write(buffer) != buffer.size()) {
                        return false;
                    }
                    buffer.clear();
                }
            }
            return at == keys && csv.write(buffer) == buffer.size() && csv.flush();
        }
    }

    bool prepare_saluki_csv(const QString &input, const QString &output, std::string &revision,
        diagnostics::Failure &failure, std::stop_token stop) {
        const QDir package(input);
        const QDir destination(output);
        const auto files = package.entryList({"*.cdb"}, QDir::Files, QDir::Name);
        const QRegularExpression localized_sound(QStringLiteral("^fnv1a_[a-z]+_xsounds\\.cdb$"));
        QCryptographicHash digest(QCryptographicHash::Sha1);
        digest.addData(QByteArrayView("saluki-qcodex-ff25-v3\0", 22));
        quint64 accepted = 0;
        for (const auto *group : {"animpkgs", "bones", "fastfiles", "soundbanks_aliases", "soundbanks",
                 "xanims", "ximages", "xmaterials", "xmodels", "xsounds"}) {
            const auto category = QString::fromLatin1(group);
            const auto stem = QStringLiteral("fnv1a_") + category;
            QFile csv(destination.filePath(stem + "_v2.csv"));
            for (const auto &name : files) {
                if (name != stem + ".cdb" && name != stem + "_v2.cdb" &&
                    !(category == "xsounds" && localized_sound.match(name).hasMatch())) {
                    continue;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                QFile source(package.filePath(name));
                const auto invalid_package = [&] {
                    if (failure.code.empty()) {
                        failure = {"saluki_package_invalid",
                            localization::message("message.dictionary-controller.invalid_saluki_file", {name.toStdString()})};
                    }
                    return false;
                };
                if (!source.open(QIODevice::ReadOnly) || source.size() > size_limit ||
                    (!csv.isOpen() && !csv.open(QIODevice::WriteOnly))) {
                    return invalid_package();
                }
                const QByteArray bytes = source.readAll();
                if (source.error() != QFileDevice::NoError ||
                    !convert_file(bytes, category == "bones", category == "fastfiles", category == "soundbanks_aliases",
                        csv, accepted, failure, stop)) {
                    return invalid_package();
                }
                digest.addData(name.toUtf8());
                digest.addData(QByteArrayView("\0", 1));
                digest.addData(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256));
            }
        }
        if (!accepted) {
            failure = {"saluki_package_empty", localization::message("message.dictionary-controller.empty_saluki_package")};
            return false;
        }
        revision = digest.result().toHex().toStdString();
        return true;
    }
}
