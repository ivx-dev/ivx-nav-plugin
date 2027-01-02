// The map in a Qt Quick scene: MapLibre Native draws into a texture. It draws what it is told and decides nothing.
#pragma once
#include <QColor>
#include <QElapsedTimer>
#include <QMapLibre/Map>
#include <QQuickItem>
#include <QTimer>
#include <QVariant>
#include <atomic>
#include <memory>
#include <optional>

namespace navigation {

class MapCanvas : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString style MEMBER m_style WRITE setStyle NOTIFY styleChanged)
    // latitude, longitude, heading: the vehicle's last position, or undefined. Between two of them it is moved evenly.
    Q_PROPERTY(QVariant fix MEMBER m_fix WRITE setFix NOTIFY fixChanged)
    // [[latitude, longitude], ...]: the way to draw, empty for none.
    Q_PROPERTY(QVariantList route MEMBER m_route WRITE setRoute NOTIFY routeChanged)
    Q_PROPERTY(QColor line MEMBER m_line WRITE setLine NOTIFY lineChanged)            // the route's, by day or by night (Theme.way)
    Q_PROPERTY(bool follow MEMBER m_follow WRITE setFollow NOTIFY followChanged)
    Q_PROPERTY(double zoom MEMBER m_zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(double pitch MEMBER m_pitch WRITE setPitch NOTIFY pitchChanged)
    Q_PROPERTY(QPointF anchor MEMBER m_anchor WRITE setAnchor NOTIFY anchorChanged)  // where the vehicle stands, 0 to 1
    Q_PROPERTY(double turned MEMBER m_turned WRITE setTurned NOTIFY turnedChanged)  // 0: north is up, 1: the heading is
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    // Until there is a fix the map shows its own region: the style's `center` at this `zoom` (maps/build.sh); 0: it says none.
    Q_PROPERTY(double home READ home NOTIFY homeChanged)
    Q_PROPERTY(bool placed READ placed NOTIFY placedChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY loadedChanged)  // the style could not be read
    Q_PROPERTY(bool moving READ moving NOTIFY movingChanged)
    Q_PROPERTY(QPointF vehicle READ vehicle NOTIFY viewChanged)      // on the item
    Q_PROPERTY(double bearing READ bearing NOTIFY viewChanged)
    Q_PROPERTY(int drawn READ drawn NOTIFY viewChanged)               // the pictures of the map so far, for tests and for measuring
public:
    explicit MapCanvas(QQuickItem* parent = nullptr);
    ~MapCanvas() override;

    void setStyle(const QString& style);
    void setFix(const QVariant& fix);
    void setRoute(const QVariantList& route);
    void setLine(const QColor& line);
    void setFollow(bool on);
    void setZoom(double zoom);
    void setPitch(double pitch);
    void setAnchor(QPointF anchor);
    void setTurned(double turned);
    bool loaded() const { return m_loaded; }
    bool failed() const { return m_failed; }
    double home() const { return m_home; }
    bool placed() const { return m_placed; }
    bool moving() const { return m_moving; }
    QPointF vehicle() const;
    double bearing() const;
    int drawn() const { return m_drawn; }

    Q_INVOKABLE void step() { advance(false); }             // once a frame while `moving`; not each one is drawn
    Q_INVOKABLE void drag(QPointF by);                      // a hand on the map: it no longer follows
    Q_INVOKABLE void pinch(double by, QPointF about);
    Q_INVOKABLE void overview();                            // the whole route

signals:
    void styleChanged();
    void fixChanged();
    void routeChanged();
    void lineChanged();
    void followChanged();
    void zoomChanged();
    void pitchChanged();
    void anchorChanged();
    void turnedChanged();
    void loadedChanged();
    void homeChanged();
    void placedChanged();
    void movingChanged();
    void viewChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    struct Place { double latitude = 0, longitude = 0, heading = 0; bool operator==(const Place&) const = default; };
    static double apart(const Place& a, const Place& b);    // metres
    void make();
    void dress(const QString& style);
    void camera();
    void drawRoute();
    void onChange(QMapLibre::Map::MapChange change);
    void move(bool on);
    void advance(bool now);
    double away() const;
    void want();

    std::shared_ptr<QMapLibre::Map> m_map;
    QString m_style;
    QVariant m_fix;
    QVariantList m_route;
    QColor m_line{"#52A441"};
    QPointF m_anchor{0.5, 0.5};
    double m_zoom = 15, m_pitch = 0, m_turned = 0;
    double m_home = 0, m_homeLatitude = 0, m_homeLongitude = 0;
    bool m_follow = true, m_loaded = false, m_failed = false, m_styled = false, m_moving = false, m_placed = false;
    bool m_sized = false;  // it has another size than the map was drawn with
    Place m_from, m_to, m_shown;
    std::optional<Place> m_pictured;                        // as the map has it, for its next picture
    double m_awayLatitude = 0, m_awayLongitude = 0;  // of the camera from the vehicle, when following began again
    QElapsedTimer m_since, m_backSince, m_sinceDrawn;
    QTimer m_later;
    bool m_wanted = false;
    qint64 m_span = 0;
    std::atomic<int> m_drawn = 0;  // by the drawing thread
};

}  // namespace navigation
