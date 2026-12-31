// Prints the application KDE opens each argument with, the way Dolphin's double-click picks it
// (KApplicationTrader::preferredService over the current ksycoca). An argument with a dot is a file name
// whose type comes from its extension; anything else is a MIME type name
#include <KApplicationTrader>
#include <QCoreApplication>
#include <QMimeDatabase>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QMimeDatabase db;
    for (const QString &arg : app.arguments().mid(1)) {
        const QString mime = arg.contains(u'.') ? db.mimeTypeForFile(arg, QMimeDatabase::MatchExtension).name()
                                                : db.mimeTypeForName(arg).name();
        const KService::Ptr service = KApplicationTrader::preferredService(mime);
        std::printf("%s %s %s\n", qPrintable(arg), qPrintable(mime),
                    service ? qPrintable(service->storageId()) : "-");
    }
    return 0;
}
