// The stand-in vehicle and the stand-in presenter: a drive, played, through the invented town or along a route Valhalla
// gave (maps/routes.py). `state` has the names the presenter's state has, so that the view is the same in the car.
#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QTimer>
#include <QVariant>
#include <QtQml/qqmlregistration.h>
#include <vector>

class Drive : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QVariantList route READ route NOTIFY routeChanged)
    Q_PROPERTY(double metres READ metres WRITE setMetres NOTIFY changed)        // along the way
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool lost MEMBER m_lost WRITE setLost NOTIFY changed)            // the position's source says nothing
    Q_PROPERTY(double speed MEMBER m_speed NOTIFY speedChanged)                 // metres a second, on the straight
    Q_PROPERTY(int rate MEMBER m_rate NOTIFY rateChanged)                       // positions a second
public:
    explicit Drive(QObject* parent = nullptr);
    QVariantMap state() const;
    QVariantList route() const;
    double metres() const { return m_at; }
    double length() const { return m_way.back().along; }
    void setMetres(double at);
    bool load(const QString& folder);                    // its routes; the first is driven
    Q_INVOKABLE void ask(const QString& what, const QVariant& value);           // what a person asked for on the view
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool on);
    void setLost(bool lost);

signals:
    void changed();
    void routeChanged();
    void runningChanged();
    void speedChanged();
    void rateChanged();

private:
    struct Point { QPointF at; double along; };
    struct Turn { QString turn, road; double along; };
    struct Way { QString id, name, where; double seconds; std::vector<Point> way; std::vector<Turn> turns; };
    void take(const Way& way);
    void tick();
    size_t leg() const;
    double heading() const;
    std::vector<Way> m_ways;
    std::vector<Point> m_way;
    std::vector<Turn> m_turns;
    QString m_destination = "Old Library", m_phase = "guiding", m_query;
    QTimer m_timer;
    QElapsedTimer m_since;
    double m_seconds = 0, m_at = 0, m_speed = 13.9;
    int m_rate = 10;
    bool m_lost = false;
    QPointF m_last;
};
