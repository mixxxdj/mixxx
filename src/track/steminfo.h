#pragma once

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "engine/engine.h"
#include "proto/stems.pb.h"

namespace mixxx {
class Stem {
  public:
    Stem(QString label = QString(), const QColor& color = QColor())
            : m_label(std::move(label)),
              m_color(color) {
    }

    const QString& getLabel() const {
        return m_label;
    }
    void setLabel(QString label) {
        m_label = std::move(label);
    }

    const QColor& getColor() const {
        return m_color;
    }
    void setColor(const QColor& color) {
        m_color = color;
    }

    bool isValid() const {
        return !m_label.isEmpty() && m_color.isValid();
    }

  private:
    QString m_label;
    QColor m_color;
};

/// Metadata of a STEM file. It always describes all stems, so use
/// std::optional<StemInfo> to express that there is none.
class StemInfo {
  public:
    using Stems = std::array<Stem, kMaxSupportedStems>;

    struct Compressor {
        bool enabled{false};
        float ratio{10};
        float output_gain{0};
        float release{1};
        float attack{0.0001f};
        float input_gain{0};
        float threshold{0};
        float hp_cutoff{20};
        float dry_wet{100};
    };

    struct Limiter {
        bool enabled{false};
        float release{1};
        float threshold{0};
        float ceiling{0};
    };

    struct MasteringDSP {
        Compressor compressor;
        Limiter limiter;

        static MasteringDSP fromJson(const QJsonObject&);
        static MasteringDSP fromProto(const track::io::MasteringDSP&);
        QJsonObject toJson() const;
        track::io::MasteringDSP toProto() const;
    };

    /// Placeholder names and colors, for STEM files that don't provide any.
    StemInfo();
    StemInfo(Stems stems, const MasteringDSP& masteringDsp)
            : m_stems(std::move(stems)),
              m_masteringDsp(masteringDsp) {
    }

    static std::optional<StemInfo> fromByteArray(
            const QByteArray& stemInfoSerialized);

    QByteArray toByteArray() const;

    static constexpr int size() {
        return kMaxSupportedStems;
    }
    const Stem& operator[](std::size_t stemIdx) const {
        return m_stems[stemIdx];
    }
    Stem& operator[](std::size_t stemIdx) {
        return m_stems[stemIdx];
    }
    Stems::const_iterator begin() const {
        return m_stems.cbegin();
    }
    Stems::const_iterator end() const {
        return m_stems.cend();
    }

    bool isValid() const {
        return std::all_of(begin(), end(), [](const auto& stem) {
            return stem.isValid();
        });
    }

    const MasteringDSP& masteringDSP() const {
        return m_masteringDsp;
    }

    static constexpr int kSupportedVersion = 1;
    static const QColor kStemDefaultColor[kMaxSupportedStems];
    static const QString kStemDefaultLabel[kMaxSupportedStems];

  private:
    friend bool operator==(
            const StemInfo& lhs,
            const StemInfo& rhs);

    Stems m_stems;
    MasteringDSP m_masteringDsp{};
};

bool operator==(
        const Stem& lhs,
        const Stem& rhs);

inline bool operator!=(
        const Stem& lhs,
        const Stem& rhs) {
    return !(lhs == rhs);
}

QDebug operator<<(QDebug debug, const Stem& stemInfo);

inline bool operator==(
        const StemInfo& lhs,
        const StemInfo& rhs) {
    const auto& lhsCompressor = lhs.m_masteringDsp.compressor;
    const auto& rhsCompressor = rhs.m_masteringDsp.compressor;
    const auto& lhsLimiter = lhs.m_masteringDsp.limiter;
    const auto& rhsLimiter = rhs.m_masteringDsp.limiter;
    return lhs.m_stems == rhs.m_stems &&
            lhsCompressor.enabled == rhsCompressor.enabled &&
            lhsCompressor.ratio == rhsCompressor.ratio &&
            lhsCompressor.output_gain == rhsCompressor.output_gain &&
            lhsCompressor.release == rhsCompressor.release &&
            lhsCompressor.attack == rhsCompressor.attack &&
            lhsCompressor.input_gain == rhsCompressor.input_gain &&
            lhsCompressor.threshold == rhsCompressor.threshold &&
            lhsCompressor.hp_cutoff == rhsCompressor.hp_cutoff &&
            lhsCompressor.dry_wet == rhsCompressor.dry_wet &&
            lhsLimiter.enabled == rhsLimiter.enabled &&
            lhsLimiter.release == rhsLimiter.release &&
            lhsLimiter.threshold == rhsLimiter.threshold &&
            lhsLimiter.ceiling == rhsLimiter.ceiling;
}

inline bool operator!=(
        const StemInfo& lhs,
        const StemInfo& rhs) {
    return !(lhs == rhs);
}

QDebug operator<<(QDebug debug, const StemInfo& stemInfo);

StemInfo::MasteringDSP operator<<(StemInfo::MasteringDSP dsp,
        const QJsonObject& data);
} // namespace mixxx

Q_DECLARE_METATYPE(mixxx::Stem);
Q_DECLARE_METATYPE(mixxx::StemInfo);
