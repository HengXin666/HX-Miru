// Prints the application KDE opens each argument with, the way Dolphin's double-click picks it
// (KApplicationTrader::preferredService over the current ksycoca). An argument with a dot is a file name
// whose type comes from its extension (the first image or video type when the extension is shared, as .ts is with
// Qt Linguist files; a file manager sniffs the content there); anything else is a MIME type name
#include <KApplicationTrader>
#include <QCoreApplication>
#include <QMimeDatabase>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QMimeDatabase db;
    for (const QString &arg : app.arguments().mid(1)) {
        // a type this shared-mime-info does not know prints as application/octet-stream
        QString mime = db.mimeTypeForName(arg).isValid() ? db.mimeTypeForName(arg).name() : QStringLiteral("application/octet-stream");
        if (arg.contains(u'.')) {
            const QList<QMimeType> candidates = db.mimeTypesForFileName(arg);
            mime = candidates.isEmpty() ? QStringLiteral("application/octet-stream") : candidates.first().name();
            for (const QMimeType &t : candidates)
                if (t.name().startsWith(u"image/") || t.name().startsWith(u"video/")) {
                    mime = t.name();
                    break;
                }
        }
        const KService::Ptr service = KApplicationTrader::preferredService(mime);
        std::printf("%s %s %s\n", qPrintable(arg), qPrintable(mime),
                    service ? qPrintable(service->storageId()) : "-");
    }
    return 0;
}
