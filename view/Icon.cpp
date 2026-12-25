#include "Icon.h"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

namespace navigation {

Icon::Icon(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setSize(24);
    connect(this, &Icon::changed, this, [this] { update(); });
}

void Icon::setSize(int size) {
    setImplicitSize(size, size);
    emit changed();
}

void Icon::paint(QPainter* painter) {
    if (m_name.isEmpty()) return;
    QFile file(":/qt/qml/Navigation/View/assets/icons/" + m_name + ".svg");
    if (!file.open(QIODevice::ReadOnly)) return qWarning("no sign '%s'", qPrintable(m_name));
    // Filled Ionicons inherit their fill from the root element; outline ones stroke with currentColor.
    const QByteArray hex = m_color.name(QColor::HexRgb).toLatin1();
    QByteArray svg = file.readAll();
    svg.replace("currentColor", hex);
    svg.replace("<svg ", "<svg fill=\"" + hex + "\" ");
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setOpacity(m_color.alphaF());
    QSvgRenderer(svg).render(painter, boundingRect());
}

}  // namespace navigation
