// Loads the Christmas images the way the installed app does: from compiled resources,
// through the image plugins, including Santa's animation. The QML harness reads from disk
// and cannot catch a missing resource or plugin. No window is created.
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <cstdio>
#include <memory>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    int images = 0;
    for (QDirIterator it(":/companion/resources/seasonal"); it.hasNext();) {
        const QString path = it.next();
        if (!path.endsWith(".webp"))
            continue;
        QImageReader reader(path);
        if (reader.read().isNull()) {
            std::printf("FAIL %s: %s\n", qPrintable(path), qPrintable(reader.errorString()));
            return 1;
        }
        ++images;
    }
    if (images < 29) {
        std::printf("FAIL only %d seasonal images (expected >= 29 with multi-pose Santa)\n", images);
        return 1;
    }

    QFile manifestFile(":/companion/resources/seasonal/santa-clips.json");
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        std::printf("FAIL missing :/companion/resources/seasonal/santa-clips.json\n");
        return 1;
    }
    const QJsonObject manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();
    const QJsonArray clips = manifest.value("clips").toArray();
    const QJsonObject poses = manifest.value("poses").toObject();
    // 0.23.2: 12 clipes (cerveja, guitarra, canto e cócegas somados aos oito anteriores).
    if (clips.size() != 12 || poses.size() < 14) {
        std::printf("FAIL santa-clips.json invalid: clips=%d poses=%d\n", int(clips.size()), int(poses.size()));
        return 1;
    }

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nAnimatedImage { source: 'qrc:/companion/resources/seasonal/santa.webp'; cache: false; asynchronous: true }",
                      QUrl("qrc:/seasonal-check.qml"));
    std::unique_ptr<QObject> santa(component.create());
    if (!santa) {
        std::printf("FAIL %s\n", qPrintable(component.errorString()));
        return 1;
    }
    const int status = santa->property("status").toInt();
    const int frames = santa->property("frameCount").toInt();
    if (status != 1 || frames != 81) {
        std::printf("FAIL Santa status=%d frames=%d\n", status, frames);
        return 1;
    }

    for (const QJsonValue &entryVal : clips) {
        const QJsonObject entry = entryVal.toObject();
        const QString qrc = entry.value("qrc").toString();
        const int expectedFrames = entry.value("frames").toInt();
        QQmlComponent clipComp(&engine);
        const QByteArray qml = QStringLiteral("import QtQuick\nAnimatedImage { source: '%1'; cache: false; asynchronous: false }").arg(qrc).toUtf8();
        clipComp.setData(qml, QUrl("qrc:/seasonal-clip-check.qml"));
        std::unique_ptr<QObject> obj(clipComp.create());
        if (!obj) {
            std::printf("FAIL clip %s: %s\n", qPrintable(qrc), qPrintable(clipComp.errorString()));
            return 1;
        }
        const int cs = obj->property("status").toInt();
        const int cf = obj->property("frameCount").toInt();
        if (cs != 1 || cf != expectedFrames || cf < 16) {
            std::printf("FAIL clip %s status=%d frames=%d expected=%d\n", qPrintable(qrc), cs, cf, expectedFrames);
            return 1;
        }
    }

    std::printf("SEASONAL_RESOURCES_PASS %d images, Santa %d frames, %d multi-pose clips\n", images, frames, int(clips.size()));
    return 0;
}
