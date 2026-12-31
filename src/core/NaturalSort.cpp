#include "NaturalSort.h"

#include <QLocale>

namespace mitemite {

QLocale collationLocaleFromEnv()
{
    for (const char *var : {"LC_ALL", "LC_COLLATE", "LANG"}) {
        QByteArray value = qgetenv(var);
        if (value.isEmpty())
            continue;
        const qsizetype dot = value.indexOf('.');
        if (dot >= 0)
            value.truncate(dot);
        if (value == "C" || value == "POSIX")
            return QLocale::c();
        return QLocale(QString::fromLatin1(value));
    }
    return QLocale::system().collation();
}

NaturalSort::NaturalSort() : NaturalSort(collationLocaleFromEnv())
{
}

NaturalSort::NaturalSort(const QLocale &locale) : m_collator(locale)
{
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
}

int NaturalSort::compare(const QString &a, const QString &b) const
{
    // Base name is up to the first dot that is not leading, as QString::section with SkipEmpty | IncludeLeadingSep
    constexpr QString::SectionFlags flags = QString::SectionSkipEmpty | QString::SectionIncludeLeadingSep;
    const QString baseA = a.section(u'.', 0, 0, flags);
    const QString baseB = b.section(u'.', 0, 0, flags);
    int res = m_collator.compare(baseA, baseB);
    if (res == 0 && (baseA.size() != a.size() || baseB.size() != b.size()))
        res = m_collator.compare(a.sliced(baseA.size()), b.sliced(baseB.size()));
    if (res != 0)
        return res;
    // Names equal up to case: keep a stable, deterministic order
    return QString::compare(a, b, Qt::CaseSensitive);
}

} // namespace mitemite
