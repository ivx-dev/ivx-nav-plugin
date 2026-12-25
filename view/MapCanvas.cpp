#include "MapCanvas.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <algorithm>
#include <cmath>

namespace navigation {
namespace {

QString s_token;
constexpr int Least = 64;               // pixels: the library draws nothing smaller
constexpr double Jump = 300;            // metres: further than this is another place and not a movement
constexpr qint64 LongestSpan = 1500;    // ms: a fix that comes later than this is not waited for
constexpr double ZoomLeast = 2, ZoomMost = 20;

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
        m_map->resize(size, ratio);
        m_map->updateRenderer(size, ratio, m_fbo);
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
    QSize m_pixels;
};

}  // namespace

MapCanvas::MapCanvas(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
MapCanvas::~MapCanvas() = default;

void MapCanvas::setProviderToken(const QString& token) { s_token = token; }

void MapCanvas::componentComplete() {
    QQuickItem::componentComplete();
    make();
}

void MapCanvas::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange && data.window) make();
}

// Once it has a style, a size and a window.
void MapCanvas::make() {
    if (m_map || m_style.isEmpty() || !isComponentComplete() || !window() || width() < 1 || height() < 1) return;
    const Provider provider{m_style, s_token};
    if (provider.mapbox() && provider.token.isEmpty()) {
        m_fault = "key";
        emit loadedChanged();
        return;
    }
    const QSize size = QSizeF(width(), height()).toSize().expandedTo({Least, Least});
    // The scene's node may hold it last, on the render thread: it ends where it was made.
    m_map = {new QMapLibre::Map(nullptr, settings(provider), size, window()->effectiveDevicePixelRatio()),
             [](QMapLibre::Map* map) { map->deleteLater(); }};
    m_map->setConnectionEstablished();
    connect(m_map.get(), &QMapLibre::Map::needsRendering, this, &QQuickItem::update);
    connect(m_map.get(), &QMapLibre::Map::mapChanged, this, &MapCanvas::onChange);
    connect(m_map.get(), &QMapLibre::Map::mapLoadingFailed, this, [this](auto, const QString& why) {
        qWarning("the map: %s", qPrintable(clean(why)));
        m_fault = navigation::fault(why);
        emit loadedChanged();
    });
    if (m_style.startsWith('{')) m_map->setStyleJson(m_style);
    else m_map->setStyleUrl(m_style);
    camera();
}

void MapCanvas::setStyle(const QString& style) {
    if (style == m_style) return;
    m_style = style;
    emit styleChanged();
    m_loaded = m_styled = false;
    m_fault.clear();
    emit loadedChanged();
    m_map.reset();  // another style may be another provider's, and the settings are its own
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
        m_fault.clear();
        emit loadedChanged();
    }
    update();
}

void MapCanvas::setFix(const QVariant& fix) {
    m_fix = fix;
    const QVariantMap at = fix.toMap();
    if (at.contains("latitude") && at.contains("longitude")) {
        const Place to{at["latitude"].toDouble(), at["longitude"].toDouble(), at.value("heading", m_to.heading).toDouble()};
        const double metres = std::hypot((to.latitude - m_shown.latitude) * 111320,
                                         (to.longitude - m_shown.longitude) * 111320 * std::cos(to.latitude * M_PI / 180));
        m_span = m_placed && metres < Jump ? std::min(m_since.elapsed(), LongestSpan) : 0;
        m_from = m_shown;
        m_to = to;
        m_placed = true;
        m_since.start();
        move(true);
        if (!m_span) step();
    }
    emit fixChanged();
}

void MapCanvas::step() {
    if (!m_placed) return;
    const double t = m_span ? std::min(1.0, double(m_since.elapsed()) / double(m_span)) : 1;
    m_shown = {std::lerp(m_from.latitude, m_to.latitude, t), std::lerp(m_from.longitude, m_to.longitude, t),
               m_from.heading + turn(m_from.heading, m_to.heading) * t};
    if (t >= 1) move(false);
    camera();
}

void MapCanvas::move(bool on) {
    if (on == m_moving) return;
    m_moving = on;
    emit movingChanged();
}

void MapCanvas::camera() {
    if (!m_map) return;
    if (m_follow && m_placed) {
        // The margins put the camera's centre where the vehicle stands.
        const double x = (2 * m_anchor.x() - 1) * width(), y = (2 * m_anchor.y() - 1) * height();
        m_map->setMargins(QMarginsF(std::max(0., x), std::max(0., y), std::max(0., -x), std::max(0., -y)).toMargins());
        QMapLibre::CameraOptions to;
        to.center = QVariant::fromValue(QMapLibre::Coordinate(m_shown.latitude, m_shown.longitude));
        to.zoom = m_zoom;
        to.bearing = m_shown.heading;
        to.pitch = m_pitch;
        m_map->jumpTo(to);
    }
    emit viewChanged();
    update();
}

QPointF MapCanvas::vehicle() const {
    return m_map && m_placed ? m_map->pixelForCoordinate({m_shown.latitude, m_shown.longitude}) : QPointF(-1000, -1000);
}
double MapCanvas::bearing() const { return m_map ? m_map->bearing() : 0; }

void MapCanvas::setRoute(const QVariantList& route) {
    if (route == m_route) return;
    m_route = route;
    drawRoute();
    emit routeChanged();
}

// Under the names of the streets.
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
        QString names;
        const auto layers = QJsonDocument::fromJson(m_map->styleJson().toUtf8())["layers"].toArray();
        for (const auto& one : layers)
            if (const auto layer = one.toObject(); layer["type"].toString() == "symbol") { names = layer["id"].toString(); break; }
        const auto add = [&](const char* id, const QColor& color, double wide) {
            m_map->addLayer(id, {{"type", "line"}, {"source", "ivx-route"}}, names);
            m_map->setLayoutProperty(id, "line-join", "round");
            m_map->setLayoutProperty(id, "line-cap", "round");
            m_map->setPaintProperty(id, "line-color", color);
            m_map->setPaintProperty(id, "line-width", wide);
        };
        add("ivx-route-edge", m_routeEdge, 13);
        add("ivx-route", m_routeColor, 8);
    }
    update();
}

void MapCanvas::setFollow(bool on) {
    if (on == m_follow) return;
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
    emit viewChanged();
    update();
}

void MapCanvas::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickItem::geometryChange(now, before);
    if (now.size() == before.size()) return;
    make();
    if (!m_map || now.isEmpty()) return;
    m_map->resize(now.size().toSize().expandedTo({Least, Least}), window() ? window()->effectiveDevicePixelRatio() : 1);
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
    node->render(window(), QSizeF(width(), height()).toSize().expandedTo({Least, Least}), window()->effectiveDevicePixelRatio());
    return node;
}

}  // namespace navigation
