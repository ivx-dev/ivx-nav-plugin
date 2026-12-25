// A sign of assets/icons in one colour. Godwit's components/Icon.qml and src/iconprovider.cpp in one item, so that the view
// needs nothing installed in the shell's engine.
#pragma once
#include <QColor>
#include <QQuickPaintedItem>

namespace navigation {

class Icon : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(int size READ size WRITE setSize NOTIFY changed)
public:
    explicit Icon(QQuickItem* parent = nullptr);
    int size() const { return int(implicitWidth()); }
    void setSize(int size);
    void paint(QPainter* painter) override;

signals:
    void changed();

private:
    QString m_name;
    QColor m_color{"white"};
};

}  // namespace navigation
