#include "MapCanvas.h"

#include "Files.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <algorithm>
#include <cmath>
#include <utility>

namespace navigation {
namespace {

constexpr int Least = 64;               // pixels: the library draws nothing smaller
constexpr double Jump = 300;            // metres: further than this is another place and not a movement
constexpr qint64 LongestSpan = 1500;    // ms: a fix that comes later than this is not waited for
constexpr double ZoomLeast = 3, ZoomMost = 18;
constexpr qint64 Back = 300;            // ms: the way back to the vehicle
// How often the map is drawn while it follows the car, or draws for itself; a hand's movements are drawn with every picture of the
// screen. A picture of the map is some hundred orders to the graphics and dear, and the screen's other parts do not wait for it.
constexpr double Beat = 1000.0 / 30;    // ms: each second picture of a screen of 60 a second
constexpr double Quick = 1000.0 / 60;   // ms, on the way back to the vehicle
constexpr qint64 Early = 25;            // ms at least after the last picture, by whomever that was asked for
constexpr qint64 Fade = 100;            // ms, for what the map draws for itself beside the movement: names that come and go
// Degrees. Nearer than zoom 15 our tiles (of zoom 14) are stretched, and MapLibre 4.0 then takes the names of every picture for new ones and
// works out anew which of them have room, unless the map is tilted: then every 0.3 s, as elsewhere (render_orchestrator.cpp,
// placementUpdatePeriodOverride). A tilt of this much moves nothing by a tenth of a pixel.
constexpr double Hair = 0.01;
constexpr double Seen = 0.5;            // pixels of the screen: a movement of less is not drawn, it waits for the next

QString read(const QString& style) { return style.isEmpty() || style.startsWith('{') ? style : navigation::style(style); }
double turn(double from, double to) { return std::remainder(to - from, 360.0); }

// Draws in the scene's own OpenGL context, on its render thread, while the application's thread waits.
class MapNode : public QSGSimpleTextureNode {
public:
    explicit MapNode(std::shared_ptr<QMapLibre::Map> map) : m_map(std::move(map)) {
        setTextureCoordinatesTransform(MirrorVertically);
        setFiltering(QSGTexture::Linear);
        m_map->createRenderer(nullptr);
        QOpenGLContext::currentContext()->functions()->glGenFramebuffers(1, &m_fbo);
    }
    ~MapNode() override {
        m_map->destroyRenderer();
        if (auto* context = QOpenGLContext::currentContext()) context->functions()->glDeleteFramebuffers(1, &m_fbo);
    }
    const QMapLibre::Map* map() const { return m_map.get(); }
    void render(QQuickWindow* window, QSize size, qreal ratio) {
        auto* gl = QOpenGLContext::currentContext()->functions();
        GLint before = 0;
        gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
        window->beginExternalCommands();
        if (size != m_size || ratio != m_ratio) {  // with each call of it the library throws its texture and its depth away and makes new ones
            m_map->resize(size, ratio);
            m_map->updateRenderer(size, ratio, m_fbo);
            m_size = size;
            m_ratio = ratio;
        } else {
            gl->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        }
        m_map->render();
        gl->glFlush();
        window->endExternalCommands();
        gl->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(before));
        const GLuint id = m_map->getFramebufferTextureId();
        const QSize pixels = size * ratio;
        if (id && (id != m_id || pixels != m_pixels)) {
            std::unique_ptr<QSGTexture> made(QNativeInterface::QSGOpenGLTexture::fromNative(id, window, pixels));
            setTexture(made.get());
            m_texture = std::move(made);
            m_id = id;
            m_pixels = pixels;
        }
        if (m_texture) setRect(QRectF({}, size));
        markDirty(DirtyMaterial);
    }

private:
    std::shared_ptr<QMapLibre::Map> m_map;
    std::unique_ptr<QSGTexture> m_texture;
    GLuint m_fbo = 0, m_id = 0;
    QSize m_size, m_pixels;
    qreal m_ratio = 0;
};

}  // namespace

MapCanvas::MapCanvas(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_later.setSingleShot(true);
    m_later.setTimerType(Qt::PreciseTimer);
    m_next.setSingleShot(true);
    m_next.setTimerType(Qt::PreciseTimer);
    connect(&m_next, &QTimer::timeout, this, [this] { advance(false); });
    m_clock.start();
    connect(&m_later, &QTimer::timeout, this, [this] { if (m_wanted) want(); });
}
MapCanvas::~MapCanvas() = default;

void MapCanvas::componentComplete() {
    QQuickItem::componentComplete();
    make();
}

void MapCanvas::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange && data.window) make();
    if (change == ItemVisibleHasChanged) tick();
}

// Once it has a style, a size and a window.
void MapCanvas::make() {
    if (m_map || m_style.isEmpty() || !isComponentComplete() || !window() || width() < 1 || height() < 1) return;
    const QSize size = QSizeF(width(), height()).toSize().expandedTo({Least, Least});
    // The scene's node may hold it last, on the render thread: it ends where it was made.
    m_map = {new QMapLibre::Map(nullptr, settings(), size, window()->effectiveDevicePixelRatio()),
             [](QMapLibre::Map* map) { map->deleteLater(); }};
    m_map->setConnectionEstablished();
    connect(m_map.get(), &QMapLibre::Map::needsRendering, this, &MapCanvas::want);
    connect(m_map.get(), &QMapLibre::Map::mapChanged, this, &MapCanvas::onChange);
    connect(m_map.get(), &QMapLibre::Map::mapLoadingFailed, this, [this](auto, const QString& why) {
        qWarning("the map: %s", qPrintable(why));
        m_failed = true;
        emit loadedChanged();
    });
    const QString text = read(m_style);
    if (text.isEmpty()) {
        qWarning("the map: its style cannot be read");
        m_failed = true;
        emit loadedChanged();
    } else {
        dress(text);
    }
    camera();
}

// The map in this style, the text of one. Where it is looked at does not change with it; the way is drawn anew (onChange).
void MapCanvas::dress(const QString& style) {
    const auto said = QJsonDocument::fromJson(style.toUtf8()).object();
    const auto at = said["center"].toArray();
    const double home = at.size() == 2 ? said["zoom"].toDouble() : 0, longitude = at[0].toDouble(), latitude = at[1].toDouble();
    const bool other = home != m_home || longitude != m_homeLongitude || latitude != m_homeLatitude;
    m_home = home, m_homeLongitude = longitude, m_homeLatitude = latitude;
    m_map->setStyleJson(style);
    if (!other) return;  // day and night are of one region
    camera();
    emit homeChanged();
}

void MapCanvas::setStyle(const QString& style) {
    if (style == m_style) return;
    m_style = style;
    emit styleChanged();
    m_loaded = m_failed = m_styled = false;
    emit loadedChanged();
    // Day and night: the same map, so that a hand's place, its zoom and its turn stay (IVX-HMI-DAY).
    if (const QString text = m_map ? read(style) : QString(); !text.isEmpty()) return dress(text), update();
    m_map.reset();
    make();
    update();
}

void MapCanvas::onChange(QMapLibre::Map::MapChange change) {
    using Map = QMapLibre::Map;
    if (change == Map::MapChangeDidFinishLoadingStyle) {
        m_styled = true;
        drawRoute();
    } else if (change == Map::MapChangeDidFinishLoadingMap && !m_loaded) {
        m_loaded = true;
        m_failed = false;
        emit loadedChanged();
    }
    // No update() here: each picture tells of itself (MapChangeDidFinishRenderingFrame), and the next would follow on it for ever.
    // What the map itself has to draw it says by needsRendering.
}

// The map has something to draw: tiles that came, names that fade. While the car drives it says so after every picture.
void MapCanvas::want() {
    m_wanted = true;
    const bool drives = m_moving || (m_since.isValid() && m_since.elapsed() < LongestSpan);
    const qint64 rest = m_sinceDrawn.isValid() ? (drives ? Fade : Early) - m_sinceDrawn.elapsed() : 0;
    if (rest <= 0) update();
    else if (!m_later.isActive()) m_later.start(int(rest));
}

void MapCanvas::setFix(const QVariant& fix) {
    m_fix = fix;
    const QVariantMap at = fix.toMap();
    if (at.contains("latitude") && at.contains("longitude")) {
        const Place to{at["latitude"].toDouble(), at["longitude"].toDouble(), at.value("heading", m_to.heading).toDouble()};
        // The state comes again for other reasons too, and of a car that stands: the same place is no movement.
        if (m_placed && to == m_to) return emit fixChanged();
        if (m_placed) travel();      // where it is by now, and not where its last step was
        const double metres = apart(m_shown, to);
        m_span = m_placed && metres < Jump ? std::min(m_since.elapsed(), LongestSpan) : 0;
        m_from = m_shown;
        m_to = to;
        const bool first = !std::exchange(m_placed, true);
        m_since.start();
        move(true);
        if (!m_span) advance(true);
        tick();
        if (first) emit placedChanged();
    }
    emit fixChanged();
}

// The movement's next step, at the next of even beats: counted from one beginning and not from the last step, so that the steps keep
// their distance to the screen's pictures. No FrameAnimation: while one runs, Qt draws the whole screen anew at every beat of it.
void MapCanvas::tick() {
    if (!m_moving || !isVisible()) return m_next.stop();
    const double beat = m_backSince.isValid() && m_backSince.elapsed() < Back ? Quick : Beat, now = double(m_clock.nsecsElapsed()) / 1e6;
    m_next.start(std::max(1, int(std::lround((std::floor(now / beat + 0.1) + 1) * beat - now))));
}

void MapCanvas::advance(bool now) {
    if (!m_placed) return;
    step(now);
    tick();
}

// Where the vehicle is shown at this moment; how much of its way from one position to the next that is.
double MapCanvas::travel() {
    const double t = m_span ? std::min(1.0, double(m_since.nsecsElapsed()) / 1e6 / double(m_span)) : 1;
    m_shown = {std::lerp(m_from.latitude, m_to.latitude, t), std::lerp(m_from.longitude, m_to.longitude, t),
               m_from.heading + turn(m_from.heading, m_to.heading) * t};
    return t;
}

void MapCanvas::step(bool now) {
    const double t = travel();
    const bool back = m_backSince.isValid() && m_backSince.elapsed() < Back;
    if (m_backSince.isValid() && !back) m_backSince.invalidate(), now = true;     // there: once more, at its place
    const bool early = !now && !back && m_sinceDrawn.isValid() && m_sinceDrawn.elapsed() < Early;
    const bool seen = now || back || away() >= Seen;
    if (t >= 1 && !back && !(seen && early)) move(false);
    if (!seen || early) return;
    if (m_follow) return camera();
    m_pictured = m_shown;       // the map stands, the vehicle alone moves over it
    emit viewChanged();
}

double MapCanvas::apart(const Place& a, const Place& b) {
    return std::hypot((b.latitude - a.latitude) * 111320, (b.longitude - a.longitude) * 111320 * std::cos(b.latitude * M_PI / 180));
}

// How far what is shown is from what was drawn, in pixels of the screen, where it is farthest.
double MapCanvas::away() const {
    if (!m_pictured) return INFINITY;
    const double metres = 40075016.7 / 512 * std::cos(m_shown.latitude * M_PI / 180) / std::exp2(m_zoom);   // a pixel's
    double far = apart(*m_pictured, m_shown) / metres;
    if (m_follow) far += std::abs(turn(m_pictured->heading, m_shown.heading)) * m_turned * M_PI / 180 * std::hypot(width(), height()) / 2;
    return far / std::cos(m_pitch * M_PI / 180) * (window() ? window()->effectiveDevicePixelRatio() : 1);
}

void MapCanvas::move(bool on) {
    if (on == m_moving) return;
    m_moving = on;
    emit movingChanged();
}

void MapCanvas::camera() {
    if (!m_map) return;
    // The margins put the camera's centre where the vehicle stands.
    const double x = (2 * m_anchor.x() - 1) * width(), y = (2 * m_anchor.y() - 1) * height();
    m_map->setMargins(QMarginsF(std::max(0., x), std::max(0., y), std::max(0., -x), std::max(0., -y)).toMargins());
    QMapLibre::CameraOptions to;
    to.zoom = m_zoom;
    to.pitch = std::max(Hair, m_pitch);
    if (m_follow && m_placed) {
        const double away = m_backSince.isValid() ? std::max(0.0, 1 - double(m_backSince.elapsed()) / Back) : 0;
        to.center = QVariant::fromValue(QMapLibre::Coordinate(m_shown.latitude + m_awayLatitude * away, m_shown.longitude + m_awayLongitude * away));
        to.bearing = turn(0, m_shown.heading) * m_turned;
    } else if (m_turned == 0) {
        to.bearing = 0.0;
        if (m_follow && m_home > 0) to.center = QVariant::fromValue(QMapLibre::Coordinate(m_homeLatitude, m_homeLongitude));
    }
    m_map->jumpTo(to);
    if (m_placed) m_pictured = m_shown;
    emit viewChanged();
    update();
}

QPointF MapCanvas::vehicle() const {
    return m_map && m_pictured ? m_map->pixelForCoordinate({m_pictured->latitude, m_pictured->longitude}) : QPointF(-1000, -1000);
}
double MapCanvas::bearing() const { return m_map ? m_map->bearing() : 0; }

void MapCanvas::setLine(const QColor& line) {
    if (line == m_line) return;
    m_line = line;
    if (m_map && m_styled && m_map->layerExists("ivx-route")) {
        m_map->setPaintProperty("ivx-route", "line-color", m_line);
        update();
    }
    emit lineChanged();
}

void MapCanvas::setRoute(const QVariantList& route) {
    if (route == m_route) return;
    m_route = route;
    drawRoute();
    emit routeChanged();
}

// Over everything, as Godwit draws it.
void MapCanvas::drawRoute() {
    if (!m_map || !m_styled) return;
    QJsonArray line;
    for (const auto& p : std::as_const(m_route)) {
        const auto at = p.toList();
        if (at.size() == 2) line.append(QJsonArray{at[1].toDouble(), at[0].toDouble()});
    }
    QJsonObject shape{{"type", "FeatureCollection"}, {"features", QJsonArray()}};
    if (line.size() > 1)
        shape["features"] = QJsonArray{QJsonObject{{"type", "Feature"}, {"properties", QJsonObject()},
                                                   {"geometry", QJsonObject{{"type", "LineString"}, {"coordinates", line}}}}};
    m_map->updateSource("ivx-route", {{"type", "geojson"}, {"data", QJsonDocument(shape).toJson(QJsonDocument::Compact)}});
    if (!m_map->layerExists("ivx-route")) {
        m_map->addLayer("ivx-route", {{"type", "line"}, {"source", "ivx-route"}});
        m_map->setLayoutProperty("ivx-route", "line-join", "round");
        m_map->setLayoutProperty("ivx-route", "line-cap", "round");
        m_map->setPaintProperty("ivx-route", "line-color", m_line);
        m_map->setPaintProperty("ivx-route", "line-width", 7);
        m_map->setPaintProperty("ivx-route", "line-opacity", 0.9);
    }
    update();
}

void MapCanvas::setFollow(bool on) {
    if (on == m_follow) return;
    if (on && m_map && m_placed) {
        const auto at = m_map->coordinateForPixel({m_anchor.x() * width(), m_anchor.y() * height()});
        m_awayLatitude = at.first - m_shown.latitude, m_awayLongitude = at.second - m_shown.longitude;
        m_backSince.start();
        move(true);
        tick();
    }
    m_follow = on;
    if (on) camera();
    emit followChanged();
}
void MapCanvas::setZoom(double zoom) {
    zoom = std::clamp(zoom, ZoomLeast, ZoomMost);
    if (zoom == m_zoom) return;
    m_zoom = zoom;
    camera();
    emit zoomChanged();
}
void MapCanvas::setPitch(double pitch) {
    if (pitch == m_pitch) return;
    m_pitch = pitch;
    camera();
    emit pitchChanged();
}
void MapCanvas::setTurned(double turned) {
    if (turned == m_turned) return;
    m_turned = turned;
    camera();
    emit turnedChanged();
}
void MapCanvas::setAnchor(QPointF anchor) {
    if (anchor == m_anchor) return;
    m_anchor = anchor;
    camera();
    emit anchorChanged();
}

void MapCanvas::drag(QPointF by) {
    if (!m_map) return;
    setFollow(false);
    m_map->moveBy(by);
    emit viewChanged();
    update();
}

void MapCanvas::pinch(double by, QPointF about) {
    if (m_follow) return setZoom(m_zoom + std::log2(by));  // about the vehicle
    if (!m_map) return;
    by = std::exp2(std::clamp(m_zoom + std::log2(by), ZoomLeast, ZoomMost) - m_zoom);
    m_map->scaleBy(by, about);
    m_zoom = m_map->zoom();
    emit zoomChanged();
    emit viewChanged();
    update();
}

void MapCanvas::overview() {
    if (!m_map || m_route.size() < 2) return;
    double south = 90, north = -90, west = 180, east = -180;
    for (const auto& p : std::as_const(m_route)) {
        const auto at = p.toList();
        south = std::min(south, at[0].toDouble()), north = std::max(north, at[0].toDouble());
        west = std::min(west, at[1].toDouble()), east = std::max(east, at[1].toDouble());
    }
    setFollow(false);
    m_map->setMargins({40, 70, 40, 50});
    const auto to = m_map->coordinateZoomForBounds({south, west}, {north, east}, 0, 0);
    QMapLibre::CameraOptions camera;
    camera.center = QVariant::fromValue(to.first);
    camera.zoom = to.second;
    camera.bearing = 0.0;
    camera.pitch = 0.0;
    m_map->jumpTo(camera);
    m_zoom = to.second;
    emit zoomChanged();
    emit viewChanged();
    update();
}

void MapCanvas::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickItem::geometryChange(now, before);
    if (now.size() == before.size()) return;
    make();
    if (!m_map || now.isEmpty()) return;
    // The map takes its size where it is drawn (MapNode::render): its renderer belongs to that thread and ends the program when
    // it is touched from this one. The camera is set for the new size, and once more when the map has it.
    m_sized = true;
    camera();
}

QSGNode* MapCanvas::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<MapNode*>(old);
    if (node && node->map() != m_map.get()) {
        delete node;
        node = nullptr;
    }
    if (!m_map || width() < 1 || height() < 1 || !QOpenGLContext::currentContext()) {
        delete node;
        return nullptr;
    }
    if (!node) node = new MapNode(m_map);
    ++m_drawn;
    m_wanted = false;
    m_sinceDrawn.start();
    node->render(window(), QSizeF(width(), height()).toSize().expandedTo({Least, Least}), window()->effectiveDevicePixelRatio());
    if (std::exchange(m_sized, false)) QMetaObject::invokeMethod(this, &MapCanvas::camera, Qt::QueuedConnection);
    return node;
}

}  // namespace navigation
