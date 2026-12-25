// The view's tests: tst_*.qml with a finger, offline; and what may leave the machine.
#include "Drive.h"
#include "MapCanvas.h"
#include "Town.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QtQuickTest>

class Bench : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE QString town() const { return town::style(); }
    Q_INVOKABLE QObject* drive() { return new Drive(this); }
    Q_INVOKABLE int refused() const { return navigation::refused(); }
    Q_INVOKABLE int requests() const { return navigation::requests(); }
    Q_INVOKABLE QString fault(const QString& said) const { return navigation::fault(said); }
    Q_INVOKABLE QString clean(const QString& s) const { return navigation::clean(s); }
    // What the map's library may fetch with this style and token: the address as it is, or a host that does not exist.
    Q_INVOKABLE QString through(const QString& style, const QString& token, const QString& address) const {
        return QString::fromStdString(navigation::settings({style, token}).resourceTransform()(address.toStdString()));
    }
};

class Setup : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable() { QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL); }
    void qmlEngineAvailable(QQmlEngine* engine) { engine->rootContext()->setContextProperty("bench", new Bench); }
};

QUICK_TEST_MAIN_WITH_SETUP(views, Setup)
#include "main.moc"
