// The view's tests: tst_*.qml with a finger, offline.
#include "Drive.h"
#include "Files.h"
#include "Items.h"
#include "MapCanvas.h"
#include "Town.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QtQuickTest>

class Bench : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE QString town(bool night = true) const { return town::style(night); }
    Q_INVOKABLE QObject* drive() { return new Drive(this); }
    Q_INVOKABLE int held() const { return navigation::held(); }
    // What the map's library makes of this address.
    Q_INVOKABLE QString through(const QString& address) const {
        return QString::fromStdString(navigation::settings().resourceTransform()(address.toStdString()));
    }
};

class Setup : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable() { QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL); }
    void qmlEngineAvailable(QQmlEngine* engine) { navigation_items(); engine->rootContext()->setContextProperty("bench", new Bench); }
};

QUICK_TEST_MAIN_WITH_SETUP(views, Setup)
#include "main.moc"
