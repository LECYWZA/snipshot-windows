#include "icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QPolygonF>
#include <QFont>
#include <QtMath>

namespace {

QPolygonF starPolygon()
{
    QPolygonF poly;
    for (int i = 0; i < 10; ++i) {
        const qreal angle = -M_PI / 2.0 + i * M_PI / 5.0;
        const qreal r = (i % 2 == 0) ? 9.0 : 4.1;
        poly << QPointF(12.0 + r * std::cos(angle), 12.2 + r * std::sin(angle));
    }
    return poly;
}

} // namespace

void Icons::draw(QPainter& p, Id id, const QRectF& rect, const QColor& color, qreal stroke)
{
    if (rect.width() <= 0 || rect.height() <= 0)
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(rect.topLeft());
    p.scale(rect.width() / 24.0, rect.height() / 24.0);
    const qreal sw = qMax(0.7, stroke * 24.0 / rect.width());
    QPen pen(color, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    auto line = [&](qreal x1, qreal y1, qreal x2, qreal y2) { p.drawLine(QPointF(x1, y1), QPointF(x2, y2)); };
    auto polyline = [&](std::initializer_list<QPointF> pts) { p.drawPolyline(pts.begin(), int(pts.size())); };

    switch (id) {
    case Id::Move:
        line(12, 3, 12, 21); line(3, 12, 21, 12);
        polyline({QPointF(9, 6), QPointF(12, 3), QPointF(15, 6)});
        polyline({QPointF(9, 18), QPointF(12, 21), QPointF(15, 18)});
        polyline({QPointF(6, 9), QPointF(3, 12), QPointF(6, 15)});
        polyline({QPointF(18, 9), QPointF(21, 12), QPointF(18, 15)});
        break;
    case Id::Rect:
        p.drawRoundedRect(QRectF(4, 5.2, 16, 13.6), 2.2, 2.2);
        break;
    case Id::Ellipse:
        p.drawEllipse(QPointF(12, 12), 8.3, 8.3);
        break;
    case Id::Arrow:
        p.setPen(QPen(color, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        line(4.5, 19.5, 19.2, 4.8);
        polyline({QPointF(11.0, 4.8), QPointF(19.2, 4.8), QPointF(19.2, 13.0)});
        break;
    case Id::Pen: {
        QPainterPath path;
        path.moveTo(4, 20);
        path.lineTo(5.2, 15.2);
        path.lineTo(15.8, 4.6);
        path.quadTo(17, 3.4, 18.2, 4.6);
        path.lineTo(19.4, 5.8);
        path.quadTo(20.6, 7.0, 19.4, 8.2);
        path.lineTo(8.8, 18.8);
        path.closeSubpath();
        p.drawPath(path);
        line(5.2, 15.2, 8.8, 18.8);
        line(15.8, 4.6, 19.4, 8.2);
        break;
    }
    case Id::Mosaic: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                if ((r + c) % 2 == 0) {
                    const qreal x = 4.2 + c * 5.4;
                    const qreal y = 4.2 + r * 5.4;
                    p.drawRoundedRect(QRectF(x, y, 4.7, 4.7), 0.9, 0.9);
                }
            }
        }
        p.setPen(QPen(color, sw * 0.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3.5, 3.5, 17, 17), 2.2, 2.2);
        break;
    }
    case Id::Text:
        line(5, 6, 19, 6);
        line(12, 6, 12, 19);
        line(9, 19, 15, 19);
        break;
    case Id::Picker:
        p.save();
        p.translate(12, 12);
        p.rotate(-45);
        p.drawRoundedRect(QRectF(-3.0, -10.0, 6.0, 12.5), 2.6, 2.6);
        line(-4.0, 3.0, 4.0, 3.0);
        polyline({QPointF(-1.6, 3.0), QPointF(0, 8.4), QPointF(1.6, 3.0)});
        p.restore();
        break;
    case Id::Minus:
        line(5.5, 12, 18.5, 12);
        break;
    case Id::Plus:
        line(5.5, 12, 18.5, 12); line(12, 5.5, 12, 18.5);
        break;
    case Id::Expand:
        polyline({QPointF(9, 4), QPointF(4, 4), QPointF(4, 9)});
        polyline({QPointF(15, 4), QPointF(20, 4), QPointF(20, 9)});
        polyline({QPointF(4, 15), QPointF(4, 20), QPointF(9, 20)});
        polyline({QPointF(20, 15), QPointF(20, 20), QPointF(15, 20)});
        break;
    case Id::Collapse:
        polyline({QPointF(4, 9), QPointF(9, 9), QPointF(9, 4)});
        polyline({QPointF(20, 9), QPointF(15, 9), QPointF(15, 4)});
        polyline({QPointF(4, 15), QPointF(9, 15), QPointF(9, 20)});
        polyline({QPointF(20, 15), QPointF(15, 15), QPointF(15, 20)});
        break;
    case Id::Save:
        p.drawRoundedRect(QRectF(4, 4, 16, 16), 2.2, 2.2);
        line(8, 4, 8, 9); line(8, 9, 15.5, 9); line(15.5, 9, 15.5, 4);
        p.drawRoundedRect(QRectF(7.5, 13, 9, 7), 1.2, 1.2);
        break;
    case Id::Copy: {
        p.drawRoundedRect(QRectF(8, 8, 12, 12), 2.0, 2.0);
        QPainterPath path;
        path.moveTo(15.5, 8);
        path.lineTo(15.5, 6.5);
        path.quadTo(15.5, 4, 13, 4);
        path.lineTo(6.5, 4);
        path.quadTo(4, 4, 4, 6.5);
        path.lineTo(4, 13);
        path.quadTo(4, 15.5, 6.5, 15.5);
        path.lineTo(8, 15.5);
        p.drawPath(path);
        break;
    }
    case Id::Pin: {
        QPainterPath path;
        path.moveTo(8.5, 3.8);
        path.lineTo(15.5, 3.8);
        path.lineTo(15.5, 9.0);
        path.lineTo(18.0, 11.8);
        path.lineTo(18.0, 13.3);
        path.lineTo(13.1, 13.3);
        path.lineTo(13.1, 19.0);
        path.lineTo(12.0, 21.5);
        path.lineTo(10.9, 19.0);
        path.lineTo(10.9, 13.3);
        path.lineTo(6.0, 13.3);
        path.lineTo(6.0, 11.8);
        path.lineTo(8.5, 9.0);
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case Id::Translate: {
        QFont f = p.font();
        f.setPixelSize(13);
        f.setBold(true);
        f.setFamily(QStringLiteral("Segoe UI"));
        p.setFont(f);
        p.drawText(QRectF(2.0, 0.5, 12.0, 13.0), Qt::AlignCenter, QStringLiteral("A"));
        QFont fc = f;
        fc.setFamily(QStringLiteral("Microsoft YaHei UI"));
        fc.setPixelSize(12);
        p.setFont(fc);
        p.drawText(QRectF(10.0, 8.5, 12.5, 14.0), Qt::AlignCenter, QStringLiteral("文"));
        break;
    }
    case Id::Ocr:
        polyline({QPointF(4, 9), QPointF(4, 4), QPointF(9, 4)});
        polyline({QPointF(15, 4), QPointF(20, 4), QPointF(20, 9)});
        polyline({QPointF(20, 15), QPointF(20, 20), QPointF(15, 20)});
        polyline({QPointF(9, 20), QPointF(4, 20), QPointF(4, 15)});
        line(7.2, 9.5, 16.8, 9.5); line(7.2, 12.5, 16.8, 12.5); line(7.2, 15.5, 13.5, 15.5);
        break;
    case Id::Undo: {
        QPainterPath path;
        path.moveTo(8.5, 5.0);
        path.lineTo(3.8, 10.2);
        path.lineTo(9.5, 14.2);
        path.moveTo(4.2, 10.2);
        path.lineTo(13.5, 10.2);
        path.cubicTo(18.2, 10.2, 20.5, 12.8, 20.5, 15.8);
        path.cubicTo(20.5, 18.8, 18.0, 20.5, 14.5, 20.5);
        p.drawPath(path);
        break;
    }
    case Id::Check:
        p.setPen(QPen(color, sw * 1.08, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        polyline({QPointF(5.0, 12.6), QPointF(9.8, 17.2), QPointF(19.2, 6.8)});
        break;
    case Id::Rotate: {
        p.setPen(QPen(color, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QRectF arcRect(4.3, 4.3, 15.4, 15.4);
        p.drawArc(arcRect, 30 * 16, 285 * 16);
        const qreal a = qDegreesToRadians(30.0);
        const QPointF tip(12 + 7.7 * std::cos(a), 12 - 7.7 * std::sin(a));
        const QPointF tangent(-std::sin(a), -std::cos(a));
        const QPointF normal(-tangent.y(), tangent.x());
        const QPointF b1 = tip - tangent * 4.3 + normal * 2.8;
        const QPointF b2 = tip - tangent * 4.3 - normal * 2.8;
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        QPolygonF tri;
        tri << tip << b1 << b2;
        p.drawPolygon(tri);
        break;
    }
    case Id::Trash:
        line(4.5, 7, 19.5, 7);
        polyline({QPointF(9, 7), QPointF(9, 4.5), QPointF(15, 4.5), QPointF(15, 7)});
        polyline({QPointF(6.5, 7), QPointF(7.5, 20), QPointF(16.5, 20), QPointF(17.5, 7)});
        line(10, 11, 10.3, 16.5); line(14, 11, 13.7, 16.5);
        break;
    case Id::Close:
        line(6, 6, 18, 18); line(18, 6, 6, 18);
        break;
    case Id::Search:
        p.drawEllipse(QPointF(10.4, 10.4), 6.1, 6.1);
        line(15.0, 15.0, 20, 20);
        break;
    case Id::Star:
        p.drawPolygon(starPolygon());
        break;
    case Id::StarFilled: {
        const QPolygonF star = starPolygon();
        p.setPen(QPen(color, sw * 0.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(color);
        p.drawPolygon(star);
        break;
    }
    case Id::ChevronDown:
        polyline({QPointF(6.5, 9), QPointF(12, 14.5), QPointF(17.5, 9)});
        break;
    case Id::Eye: {
        QPainterPath path;
        path.moveTo(2.5, 12);
        path.cubicTo(5.4, 6.5, 8.6, 4.5, 12, 4.5);
        path.cubicTo(15.4, 4.5, 18.6, 6.5, 21.5, 12);
        path.cubicTo(18.6, 17.5, 15.4, 19.5, 12, 19.5);
        path.cubicTo(8.6, 19.5, 5.4, 17.5, 2.5, 12);
        path.closeSubpath();
        p.drawPath(path);
        p.drawEllipse(QPointF(12, 12), 3.0, 3.0);
        break;
    }
    case Id::EyeOff: {
        QPainterPath path;
        path.moveTo(2.5, 12);
        path.cubicTo(5.4, 6.5, 8.6, 4.5, 12, 4.5);
        path.cubicTo(15.4, 4.5, 18.6, 6.5, 21.5, 12);
        path.cubicTo(18.6, 17.5, 15.4, 19.5, 12, 19.5);
        path.cubicTo(8.6, 19.5, 5.4, 17.5, 2.5, 12);
        path.closeSubpath();
        p.drawPath(path);
        p.drawEllipse(QPointF(12, 12), 2.6, 2.6);
        line(4, 4, 20, 20);
        break;
    }
    case Id::Refresh: {
        p.drawArc(QRectF(4.5, 4.5, 15, 15), 35 * 16, 290 * 16);
        polyline({QPointF(15.8, 3.6), QPointF(19.3, 8.6), QPointF(13.2, 9.4)});
        break;
    }
    case Id::Settings:
        line(4, 6.5, 20, 6.5); line(4, 12, 20, 12); line(4, 17.5, 20, 17.5);
        p.setBrush(color);
        p.drawEllipse(QPointF(8.5, 6.5), 2.0, 2.0);
        p.drawEllipse(QPointF(15.5, 12), 2.0, 2.0);
        p.drawEllipse(QPointF(10.5, 17.5), 2.0, 2.0);
        break;
    case Id::Keyboard:
        p.drawRoundedRect(QRectF(3, 6, 18, 12), 2.3, 2.3);
        for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 4; ++c)
                p.drawPoint(QPointF(7.2 + c * 3.2, 9.7 + r * 2.9));
        line(8, 15.3, 16, 15.3);
        break;
    case Id::Clipboard:
        p.drawRoundedRect(QRectF(5, 5, 14, 16), 2.3, 2.3);
        p.drawRoundedRect(QRectF(8.5, 3, 7, 4), 1.5, 1.5);
        line(8.5, 11.5, 15.5, 11.5); line(8.5, 15.3, 13.8, 15.3);
        break;
    case Id::Video:
        p.drawRoundedRect(QRectF(3, 6.5, 12.5, 11), 2.3, 2.3);
        polyline({QPointF(15.5, 11), QPointF(21, 8), QPointF(21, 16), QPointF(15.5, 13)});
        break;
    case Id::Info:
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        p.setBrush(color);
        p.drawEllipse(QPointF(12, 8), 1.05, 1.05);
        p.setBrush(Qt::NoBrush);
        line(12, 11.2, 12, 16.5);
        break;
    case Id::Folder: {
        QPainterPath path;
        path.moveTo(3.5, 6.5);
        path.quadTo(3.5, 5, 5, 5);
        path.lineTo(9.2, 5);
        path.lineTo(11.2, 7.2);
        path.lineTo(19, 7.2);
        path.quadTo(20.5, 7.2, 20.5, 8.7);
        path.lineTo(20.5, 18);
        path.quadTo(20.5, 19.5, 19, 19.5);
        path.lineTo(5, 19.5);
        path.quadTo(3.5, 19.5, 3.5, 18);
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    }
    p.restore();
}

QPixmap Icons::pixmap(Id id, int size, const QColor& color, qreal dpr)
{
    const int physical = qMax(1, qRound(size * dpr));
    QPixmap pm(physical, physical);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    draw(p, id, QRectF(0, 0, physical, physical), color, 1.75 * dpr);
    p.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QIcon Icons::icon(Id id, const QColor& color, int size)
{
    QIcon ic;
    for (qreal dpr : {1.0, 1.5, 2.0})
        ic.addPixmap(pixmap(id, size, color, dpr));
    return ic;
}

QPixmap Icons::appLogo(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 256.0, size / 256.0);

    const QRectF tile(12, 12, 232, 232);
    QPainterPath bg;
    bg.addRoundedRect(tile, 58, 58);
    QLinearGradient g(tile.topLeft(), tile.bottomRight());
    g.setColorAt(0.0, QColor(79, 132, 255));
    g.setColorAt(0.55, QColor(52, 157, 255));
    g.setColorAt(1.0, QColor(36, 202, 242));
    p.fillPath(bg, g);

    // 柔和顶部高光
    QLinearGradient gloss(tile.topLeft(), tile.bottomLeft());
    gloss.setColorAt(0.0, QColor(255, 255, 255, 38));
    gloss.setColorAt(0.55, QColor(255, 255, 255, 0));
    p.fillPath(bg, gloss);

    QPen pen(QColor(255, 255, 255, 245), 22, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    // 取景框四角
    p.drawPolyline(QVector<QPointF>{{62, 110}, {62, 62}, {110, 62}});
    p.drawPolyline(QVector<QPointF>{{146, 62}, {194, 62}, {194, 110}});
    p.drawPolyline(QVector<QPointF>{{194, 146}, {194, 194}, {146, 194}});
    p.drawPolyline(QVector<QPointF>{{110, 194}, {62, 194}, {62, 146}});
    // 中心快门圆与高光点
    p.setPen(QPen(QColor(255, 255, 255, 240), 18));
    p.drawEllipse(QPointF(128, 128), 31, 31);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 245));
    p.drawEllipse(QPointF(128, 128), 11, 11);
    p.end();
    return pm;
}

QIcon Icons::appIcon()
{
    QIcon ic;
    for (int s : {16, 20, 24, 32, 40, 48, 64, 128, 256})
        ic.addPixmap(appLogo(s));
    return ic;
}
