// File name ordering that matches Dolphin's "Sort by name" with natural sorting on
#pragma once

#include <QCollator>
#include <QString>

namespace mitemite {

class NaturalSort
{
public:
    // Locale from LC_ALL / LC_COLLATE / LANG, as Dolphin does
    NaturalSort();
    explicit NaturalSort(const QLocale &locale);

    // < 0, 0, > 0 like strcmp; base name first, then extension, then case, as KFileItemModel::stringCompare
    int compare(const QString &a, const QString &b) const;
    bool operator()(const QString &a, const QString &b) const { return compare(a, b) < 0; }

private:
    QCollator m_collator;
};

// Locale Dolphin would collate with: LC_ALL, then LC_COLLATE, then LANG
QLocale collationLocaleFromEnv();

} // namespace mitemite
