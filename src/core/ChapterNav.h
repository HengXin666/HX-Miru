// Chapter jumps for the player: which chapter 上一章 / 下一章 lands on, from mpv's chapter-list
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace mitemite {

struct Chapter
{
    double time = 0;
    QString title;
};

// mpv chapter-list ([{time, title}]) sorted by time; entries without a number time are dropped
QList<Chapter> parseChapters(const QVariantList &chapterList);

struct ChapterJump
{
    int index = -1; // into the sorted chapters; -1: nowhere to go
    double time = 0;
    QString title;
};

// 下一章 (dir > 0): the first chapter starting after position. 上一章 (dir < 0): the start of the current chapter
// when more than kRestartSeconds into it, else the chapter before; none before the first chapter's first seconds
ChapterJump chapterTarget(const QList<Chapter> &chapters, double position, int dir);

constexpr double kRestartSeconds = 3.0;

// QML singleton ChapterNav: target(chapters, position, dir) -> { index, time, title, count }
class ChapterNav : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap target(const QVariantList &chapterList, double position, int dir) const;
};

} // namespace mitemite
