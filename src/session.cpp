#include "session.h"
#include "screenutil.h"
#include "theme.h"
#include "icons.h"

#include <QPainter>
#include <QGuiApplication>
#include <QScreen>
#include <QClipboard>
#include <QApplication>
#include <QDebug>
#include <QtMath>
#include <QFontMetrics>
#include <QLineF>
#include <QPainterPath>
#include <QTextLayout>
#include <QTextOption>
#include <cmath>

static const QColor kMask(8, 10, 17, 148);
static const QColor kAccent(96, 150, 255);
static const QColor kFrame(124, 169, 255);

static qreal angleDeg(const QPointF& c, const QPointF& p) {
    return qRadiansToDegrees(std::atan2(p.y() - c.y(), p.x() - c.x()));
}

CaptureSession::CaptureSession(const QImage& fullImage, const QList<ScreenShot>& shots,
                               Mode mode, QObject* parent)
    : QObject(parent), m_full(fullImage), m_shots(shots), m_desk(virtualDesktopRect()), m_mode(mode) {
    if (!m_shots.isEmpty()) {
        QRect desk;
        for (const ScreenShot& s : m_shots)
            desk = desk.united(s.logicalRect);
        if (!desk.isEmpty())
            m_desk = desk;
    }
    qInfo() << "Session 桌面:" << m_desk << "图片:" << m_full.size() << "逐屏快照:" << m_shots.size();
}

QRect CaptureSession::screenRect(QScreen* s) const {
    return logicalScreenGeometry(s);
}

QRect CaptureSession::activeScreenRect() const {
    return m_desk;
}

bool CaptureSession::hasSelection() const {
    const QRect r = selection();
    return m_hasSel && r.width() > 4 && r.height() > 4;
}

void CaptureSession::beginSelection(const QPoint& global) {
    m_editing = -1;
    m_selected = -1;
    m_anns.clear();
    m_hasResult = false;
    m_resultText.clear();
    m_processing = false;
    m_picker = false;
    m_selecting = true;
    m_hasSel = false;
    m_start = global;
    m_sel = QRect(global, global);
    emit changed();
}

void CaptureSession::updateSelection(const QPoint& global) {
    if (!m_selecting)
        return;
    m_sel = QRect(m_start, global).normalized();
    emit changed();
}

void CaptureSession::endSelection() {
    if (!m_selecting)
        return;
    m_selecting = false;
    if (selection().width() > 4 && selection().height() > 4) {
        m_hasSel = true;
        m_tool = Move;
        if (m_mode == Translate || m_mode == Ocr) {
            m_processing = true;
            emit changed();
            emit aiRequested(currentResult(), selection(), int(m_mode == Translate ? 0 : 1));
            return;
        }
        emit selectionChanged(currentResult(), selection());
    } else {
        m_hasSel = false;
    }
    emit changed();
}

void CaptureSession::cancelSelection() {
    m_selecting = false;
    m_hasSel = false;
    m_sel = QRect();
    emit changed();
}

int CaptureSession::selectionHandleAt(const QPoint& global) const {
    if (!hasSelection())
        return NoHandle;
    const QRect s = selection();
    const QPointF pts[8] = {
        QPointF(s.topLeft()), QPointF(s.topRight()), QPointF(s.bottomLeft()), QPointF(s.bottomRight()),
        QPointF(s.center().x(), s.top()), QPointF(s.center().x(), s.bottom()),
        QPointF(s.left(), s.center().y()), QPointF(s.right(), s.center().y())
    };
    const int hs[8] = {TopLeft, TopRight, BottomLeft, BottomRight, Top, Bottom, Left, Right};
    for (int i = 0; i < 8; ++i) {
        if (QLineF(global, pts[i]).length() < 14.0)
            return hs[i];
    }
    return NoHandle;
}

void CaptureSession::beginSelectionMove(const QPoint& global) {
    if (!hasSelection() || m_hasResult)
        return;
    m_selMoving = true;
    m_selLast = global;
    m_selected = -1;
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::updateSelectionMove(const QPoint& global) {
    if (!m_selMoving)
        return;
    const QPoint wanted = global - m_selLast;
    QRect s = selection();
    QRect ns = s.translated(wanted);
    int dx = 0, dy = 0;
    if (ns.left() < m_desk.left())
        dx = m_desk.left() - ns.left();
    if (ns.right() > m_desk.right())
        dx = m_desk.right() - ns.right();
    if (ns.top() < m_desk.top())
        dy = m_desk.top() - ns.top();
    if (ns.bottom() > m_desk.bottom())
        dy = m_desk.bottom() - ns.bottom();
    QPoint actual = wanted + QPoint(dx, dy);
    if (actual.isNull()) {
        m_selLast = global;
        return;
    }
    m_sel = s.translated(actual);
    for (Ann& a : m_anns) {
        a.rect.translate(actual);
        a.a += actual;
        a.b += actual;
        for (QPointF& pt : a.path)
            pt += actual;
    }
    m_selLast = global;
    emit changed();
}

void CaptureSession::beginSelectionResize(int handle, const QPoint& global) {
    if (!hasSelection() || m_hasResult)
        return;
    m_selResizing = true;
    m_selHandle = handle;
    m_selResizeOrig = selection();
    m_selLast = global;
    m_selected = -1;
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::updateSelectionResize(const QPoint& global) {
    if (!m_selResizing)
        return;
    // 每次从按下手柄时的原始矩形重新计算，而不是基于上一次的结果。
    // 这样拖过对边（翻转方向）后仍以原来的固定边为锚点，不会跳变。
    QRect r = m_selResizeOrig;
    switch (m_selHandle) {
    case TopLeft: r.setTopLeft(global); break;
    case TopRight: r.setTopRight(global); break;
    case BottomLeft: r.setBottomLeft(global); break;
    case BottomRight: r.setBottomRight(global); break;
    case Top: r.setTop(global.y()); break;
    case Bottom: r.setBottom(global.y()); break;
    case Left: r.setLeft(global.x()); break;
    case Right: r.setRight(global.x()); break;
    default: break;
    }
    const QRect orig = m_selResizeOrig;
    QRect n = r.normalized();
    const bool leftEdge = m_selHandle == Left || m_selHandle == TopLeft ||
                          m_selHandle == BottomLeft;
    const bool rightEdge = m_selHandle == Right || m_selHandle == TopRight ||
                           m_selHandle == BottomRight;
    if (leftEdge && n.width() < 8) {
        // 左/上边被拖动：保留原始右边为固定锚点，在另一侧补足最小宽度。
        if (r.left() <= orig.right())
            n.setLeft(n.right() - 7);
        else
            n.setRight(n.left() + 7);
    } else if (rightEdge && n.width() < 8) {
        if (r.right() >= orig.left())
            n.setRight(n.left() + 7);
        else
            n.setLeft(n.right() - 7);
    } else if (n.width() < 8) {
        n.setWidth(8);
    }
    const bool topEdge = m_selHandle == Top || m_selHandle == TopLeft ||
                         m_selHandle == TopRight;
    const bool bottomEdge = m_selHandle == Bottom || m_selHandle == BottomLeft ||
                            m_selHandle == BottomRight;
    if (topEdge && n.height() < 8) {
        if (r.top() <= orig.bottom())
            n.setTop(n.bottom() - 7);
        else
            n.setBottom(n.top() + 7);
    } else if (bottomEdge && n.height() < 8) {
        if (r.bottom() >= orig.top())
            n.setBottom(n.top() + 7);
        else
            n.setTop(n.bottom() - 7);
    } else if (n.height() < 8) {
        n.setHeight(8);
    }
    if (n.left() < m_desk.left()) n.setLeft(m_desk.left());
    if (n.top() < m_desk.top()) n.setTop(m_desk.top());
    if (n.right() > m_desk.right()) n.setRight(m_desk.right());
    if (n.bottom() > m_desk.bottom()) n.setBottom(m_desk.bottom());
    if (n.width() < 8) n.setWidth(8);
    if (n.height() < 8) n.setHeight(8);
    m_sel = n;
    emit changed();
}

void CaptureSession::nudgeSelection(const QPoint& delta) {
    if (!hasSelection() || m_hasResult)
        return;
    QRect s = selection().translated(delta);
    if (s.left() < m_desk.left()) s.moveLeft(m_desk.left());
    if (s.top() < m_desk.top()) s.moveTop(m_desk.top());
    if (s.right() > m_desk.right()) s.moveRight(m_desk.right());
    if (s.bottom() > m_desk.bottom()) s.moveBottom(m_desk.bottom());
    const QPoint actual = s.topLeft() - selection().topLeft();
    m_sel = s;
    for (Ann& a : m_anns) {
        a.rect.translate(actual);
        a.a += actual;
        a.b += actual;
        for (QPointF& pt : a.path)
            pt += actual;
    }
    emit changed();
}

void CaptureSession::setTool(Tool t) {
    if (m_tool == t)
        return;
    m_tool = t;
    if (t == Text)
        m_picker = false;
    emit changed();
}

void CaptureSession::setColor(const QColor& c) {
    m_color = c;
    if (m_selected >= 0 && m_selected < m_anns.size()) {
        m_anns[m_selected].color = c;
    }
    emit changed();
}

void CaptureSession::setWidth(qreal w) {
    m_width = qBound(1.0, w, 48.0);
    if (m_selected >= 0 && m_selected < m_anns.size()) {
        Ann& a = m_anns[m_selected];
        if (a.tool == Text)
            a.width = qMax(8.0, m_width * 6.0);
        else
            a.width = m_width;
    }
    emit changed();
}

void CaptureSession::setProcessing(bool on) {
    if (m_processing == on)
        return;
    m_processing = on;
    emit changed();
}

void CaptureSession::setResult(const QString& text, bool translation) {
    m_resultText = text;
    m_resultIsTranslation = translation;
    m_hasResult = true;
    m_processing = false;
    m_editing = -1;
    m_selected = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::clearResult() {
    if (!m_hasResult)
        return;
    m_hasResult = false;
    m_resultText.clear();
    m_processing = false;
    emit changed();
}

QRect CaptureSession::editingRect() const {
    if (!editingText())
        return QRect();
    return m_anns[m_editing].rect.toRect();
}

const CaptureSession::Ann* CaptureSession::selectedAnn() const {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return nullptr;
    if (m_anns[m_selected].locked)
        return nullptr;
    return &m_anns[m_selected];
}

QRect CaptureSession::selectedRect() const {
    const Ann* a = selectedAnn();
    return a ? a->rect.toRect() : QRect();
}

qreal CaptureSession::selectedRotation() const {
    const Ann* a = selectedAnn();
    return a ? a->rotation : 0;
}

QRect CaptureSession::sourceRect(const QRect& global) const {
    return sourceRectFor(m_full, global);
}

QRect CaptureSession::sourceRectFor(const QImage& img, const QRect& global) const {
    const double sx = double(img.width()) / qMax(1, m_desk.width());
    const double sy = double(img.height()) / qMax(1, m_desk.height());
    return QRect(qRound((global.x() - m_desk.x()) * sx),
                 qRound((global.y() - m_desk.y()) * sy),
                 qRound(global.width() * sx), qRound(global.height() * sy));
}

QImage CaptureSession::displayImage() const {
    if (m_display.isNull()) {
        // 只缩放一次：选区和遮罩的屏幕绘制都基于这张逻辑分辨率图，
        // 避免每次鼠标移动都重采样 7680x2160 原图。
        m_display = m_full.scaled(m_desk.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (m_display.isNull())
            m_display = m_full;
    }
    return m_display;
}

QImage CaptureSession::dimmedImage() const {
    if (m_dimmed.isNull()) {
        m_dimmed = displayImage().copy();
        QPainter p(&m_dimmed);
        p.fillRect(m_dimmed.rect(), kMask);
        p.end();
    }
    return m_dimmed;
}

QImage CaptureSession::screenImage(QScreen* s, bool dimmed) const {
    const QRect sr = screenRect(s);
    auto& cache = dimmed ? m_screenDim : m_screenNormal;
    auto it = cache.constFind(s);
    if (it != cache.constEnd())
        return it.value();

    // Windows：直接用该屏原始物理图，叠加层 1:1 清晰显示。
    for (const ScreenShot& sh : m_shots) {
        if (sh.screen != s)
            continue;
        const double dpr = s->devicePixelRatio();
        const QSize sz(qRound(sr.width() * dpr), qRound(sr.height() * dpr));
        QImage out = sh.physical;
        if (out.size() != sz)
            out = out.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        out = out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        out.setDevicePixelRatio(1.0);
        if (dimmed) {
            QPainter dp(&out);
            dp.fillRect(out.rect(), kMask);
            dp.end();
        }
        cache.insert(s, out);
        return out;
    }

    // 从原始高分辨率图切出本屏，缩放到 Qt 后备缓冲的物理像素尺寸；
    // 之后每帧都是 1:1 blit，不再做缩放。
    const QRect src = sourceRectFor(m_full, sr);
    QImage base = m_full.copy(src);
    const double dpr = s->devicePixelRatio();
    const QSize sz(qRound(sr.width() * dpr), qRound(sr.height() * dpr));
    QImage out = base.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (out.isNull())
        out = base;
    out.setDevicePixelRatio(1.0);
    if (dimmed) {
        QPainter dp(&out);
        dp.fillRect(out.rect(), kMask);
        dp.end();
    }
    cache.insert(s, out);
    return out;
}

QPointF CaptureSession::rotCenter(const Ann& a) const {
    return a.rect.center();
}

QPointF CaptureSession::rotatePoint(const QPointF& p, const QPointF& c, qreal deg) const {
    const qreal rad = qDegreesToRadians(deg);
    const qreal cs = std::cos(rad), sn = std::sin(rad);
    const qreal dx = p.x() - c.x(), dy = p.y() - c.y();
    return QPointF(c.x() + dx * cs - dy * sn, c.y() + dx * sn + dy * cs);
}

QRectF CaptureSession::rotatedBounds(const Ann& a) const {
    const QPointF c = rotCenter(a);
    const QPointF pts[4] = {
        rotatePoint(a.rect.topLeft(), c, a.rotation),
        rotatePoint(a.rect.topRight(), c, a.rotation),
        rotatePoint(a.rect.bottomLeft(), c, a.rotation),
        rotatePoint(a.rect.bottomRight(), c, a.rotation)
    };
    QRectF r(pts[0], pts[0]);
    for (int i = 1; i < 4; ++i)
        r = r.united(QRectF(pts[i], pts[i]));
    return r;
}

void CaptureSession::beginAnnotation(const QPoint& global) {
    if (!hasSelection())
        return;
    if (m_tool == Text) {
        beginText(global);
        return;
    }
    Ann a;
    a.tool = m_tool;
    a.a = global;
    a.b = global;
    a.rect = QRectF(global, QSizeF(0, 0));
    a.color = m_color;
    a.width = m_width;
    if (m_tool == Pen)
        a.path.append(global);
    if (m_tool == Mosaic)
        a.solidMosaic = m_mosaicSolid;
    m_anns.append(a);
    m_selected = m_anns.size() - 1;
    m_drawing = true;
    emit changed();
}

void CaptureSession::updateAnnotation(const QPoint& global) {
    if (!m_drawing || m_anns.isEmpty())
        return;
    Ann& a = m_anns.last();
    if (a.tool == Pen) {
        a.path.append(global);
        a.rect = a.path.boundingRect();
    } else {
        a.b = global;
        a.rect = QRectF(a.a, global).normalized();
    }
    emit changed();
}

void CaptureSession::finishAnnotation() {
    if (!m_drawing)
        return;
    m_drawing = false;
    if (!m_anns.isEmpty()) {
        Ann& a = m_anns.last();
        if (a.tool != Text && a.rect.width() < 2 && a.rect.height() < 2) {
            m_anns.removeLast();
            m_selected = -1;
        } else if (a.tool == Pen) {
            // 画笔即时生效：固化并取消选中，不显示任何操作按钮；不满意用撤销
            a.locked = true;
            m_selected = -1;
        }
    }
    emit changed();
}

void CaptureSession::beginText(const QPoint& global) {
    if (!hasSelection())
        return;
    int idx = annotationAt(global);
    if (idx >= 0 && m_anns[idx].tool == Text) {
        m_selected = idx;
        m_editing = idx;
        emit changed();
        emit textEditingStarted();
        return;
    }
    Ann a;
    a.tool = Text;
    a.rect = QRectF(global, QSizeF(220, 48));
    a.a = a.rect.topLeft();
    a.b = a.rect.bottomRight();
    a.color = m_color;
    a.width = qMax(12.0, m_width * 6.0);
    a.bold = m_textBold;
    a.italic = m_textItalic;
    a.outline = m_textOutline;
    a.outlineColor = m_textOutlineColor;
    a.outlineWidth = m_textOutlineWidth;
    m_anns.append(a);
    m_selected = m_anns.size() - 1;
    m_editing = m_selected;
    emit changed();
    emit textEditingStarted();
}

void CaptureSession::setEditingText(const QString& text) {
    if (!editingText())
        return;
    m_anns[m_editing].text = text;
    emit changed();
}

void CaptureSession::commitEditingText() {
    if (!editingText())
        return;
    if (m_anns[m_editing].text.trimmed().isEmpty()) {
        m_anns.removeAt(m_editing);
        m_selected = -1;
    }
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::cancelEditingText() {
    if (!editingText())
        return;
    if (m_anns[m_editing].text.trimmed().isEmpty()) {
        m_anns.removeAt(m_editing);
        m_selected = -1;
    }
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

int CaptureSession::annotationAt(const QPoint& global) const {
    for (int i = m_anns.size() - 1; i >= 0; --i) {
        const Ann& a = m_anns[i];
        if (a.locked)
            continue;
        const QPointF local = rotatePoint(global, rotCenter(a), -a.rotation);
        if (a.tool == Pen) {
            if (a.path.size() > 1) {
                const QRectF br = a.path.boundingRect().adjusted(-8, -8, 8, 8);
                if (br.contains(local))
                    return i;
            }
        } else if (a.rect.adjusted(-4, -4, 4, 4).contains(local)) {
            return i;
        }
    }
    return -1;
}

int CaptureSession::handleAt(const QPoint& global) const {
    int idx = m_selected;
    if (editingText())
        idx = m_editing;
    if (idx < 0 || idx >= m_anns.size())
        return NoHandle;
    const Ann& a = m_anns[idx];
    if (a.locked)
        return NoHandle;
    if (a.tool == Pen)
        return NoHandle;   // 画笔即时生效，不提供任何手柄
    // 画笔不提供矩形框；其它标注（含箭头）保留缩放手柄
    const bool frameTools = a.tool == Rect || a.tool == Ellipse || a.tool == Arrow || a.tool == Mosaic || a.tool == Text;
    const QPointF c = rotCenter(a);
    const QPointF tl = rotatePoint(a.rect.topLeft(), c, a.rotation);
    const QPointF tr = rotatePoint(a.rect.topRight(), c, a.rotation);
    const QPointF bl = rotatePoint(a.rect.bottomLeft(), c, a.rotation);
    const QPointF br = rotatePoint(a.rect.bottomRight(), c, a.rotation);
    const QPointF t = rotatePoint(QPointF(c.x(), a.rect.top()), c, a.rotation);
    const QPointF b = rotatePoint(QPointF(c.x(), a.rect.bottom()), c, a.rotation);
    const QPointF l = rotatePoint(QPointF(a.rect.left(), c.y()), c, a.rotation);
    const QPointF r = rotatePoint(QPointF(a.rect.right(), c.y()), c, a.rotation);

    const qreal rad = qDegreesToRadians(a.rotation);
    const QPointF up(-std::sin(rad), -std::cos(rad));
    const QPointF right(std::cos(rad), std::sin(rad));
    const QPointF checkPos = tr + up * 16.0 + right * 16.0;
    const QPointF rotPos = br + right * 22.0 + up * -22.0;
    const QPointF delPos = bl - right * 18.0 + up * 18.0;

    auto near = [&](const QPointF& p) {
        return QLineF(global, p).length() < 16.0;
    };
    if (near(checkPos))
        return Check;
    if (near(rotPos))
        return Rotate;
    if (near(delPos))
        return Delete;
    if (!frameTools)
        return NoHandle;
    if (near(tl)) return TopLeft;
    if (near(tr)) return TopRight;
    if (near(bl)) return BottomLeft;
    if (near(br)) return BottomRight;
    if (near(t)) return Top;
    if (near(b)) return Bottom;
    if (near(l)) return Left;
    if (near(r)) return Right;
    return NoHandle;
}

void CaptureSession::moveSelected(const QPoint& global, const QPoint& delta) {
    Q_UNUSED(global);
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    Ann& a = m_anns[m_selected];
    a.rect.translate(delta);
    a.a += delta;
    a.b += delta;
    for (QPointF& p : a.path)
        p += delta;
    emit changed();
}

void CaptureSession::beginAnnotationResize(int handle) {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    const Ann& a = m_anns[m_selected];
    if (a.locked || a.tool == Pen)
        return;
    m_resizeHandle = handle;
    m_resizeOrig = a.rect;
    m_resizeOrigA = a.a;
    m_resizeOrigB = a.b;
}

void CaptureSession::resizeSelected(int handle, const QPoint& global) {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    Ann& a = m_anns[m_selected];
    if (a.locked || a.tool == Pen)
        return;
    if (m_resizeHandle != handle)
        beginAnnotationResize(handle);
    const QPointF c = rotCenter(a);
    const QPointF local = rotatePoint(global, c, -a.rotation);
    const QRectF orig = m_resizeOrig;
    QRectF r = orig;
    switch (handle) {
    case TopLeft: r.setTopLeft(local); break;
    case TopRight: r.setTopRight(local); break;
    case BottomLeft: r.setBottomLeft(local); break;
    case BottomRight: r.setBottomRight(local); break;
    case Top: r.setTop(local.y()); break;
    case Bottom: r.setBottom(local.y()); break;
    case Left: r.setLeft(local.x()); break;
    case Right: r.setRight(local.x()); break;
    default: break;
    }
    // r 保留拖动后的原始方向（可以宽/高为负），用它映射箭头端点，
    // 这样拖过对边时固定端仍在原位、箭头自然翻转，水平/垂直箭头也不会被拉成对角线。
    const QRectF raw = r;
    QRectF nr = r.normalized();
    if (nr.width() < 1.0) nr.setWidth(1.0);
    if (nr.height() < 1.0) nr.setHeight(1.0);
    // 旋转后的对象：局部坐标里缩放会让中心偏移，直接改 rect 会把旋转支点一起带走，
    // 导致固定不动的那条对边在屏幕上“跑位”。这里补偿中心偏移，保证对边锚点世界坐标不变。
    QPointF rotateShift(0, 0);
    if (!qFuzzyIsNull(a.rotation)) {
        const QPointF oldCenter = orig.center();
        const QPointF rawCenter = nr.center();
        rotateShift = rotatePoint(rawCenter, oldCenter, a.rotation) - rawCenter;
    }
    nr.translate(rotateShift);
    a.rect = nr;
    if (a.tool == Arrow) {
        auto mapPoint = [&](const QPointF& p) {
            const qreal fx = orig.width() > 0 ? (p.x() - orig.left()) / orig.width() : 0.5;
            const qreal fy = orig.height() > 0 ? (p.y() - orig.top()) / orig.height() : 0.5;
            return QPointF(raw.left() + fx * raw.width(), raw.top() + fy * raw.height()) + rotateShift;
        };
        a.a = mapPoint(m_resizeOrigA);
        a.b = mapPoint(m_resizeOrigB);
    } else {
        a.a = nr.topLeft();
        a.b = nr.bottomRight();
    }
    emit changed();
}

void CaptureSession::beginRotate(const QPoint& global) {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    const Ann& a = m_anns[m_selected];
    m_rotateStartAngle = angleDeg(rotCenter(a), global);
    m_rotateStartValue = a.rotation;
}

void CaptureSession::updateRotate(const QPoint& global) {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    Ann& a = m_anns[m_selected];
    const qreal cur = angleDeg(rotCenter(a), global);
    // 指针跨过 atan2 的 ±180° 分界线时补偿 360°，避免对象突然整圈跳转。
    qreal delta = cur - m_rotateStartAngle;
    while (delta > 180.0) delta -= 360.0;
    while (delta < -180.0) delta += 360.0;
    qreal value = m_rotateStartValue + delta;
    if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier)
        value = qRound(value / 15.0) * 15.0;
    while (value > 180.0) value -= 360.0;
    while (value < -180.0) value += 360.0;
    a.rotation = value;
    emit changed();
}

void CaptureSession::selectAnn(int index) {
    if (index < 0 || index >= m_anns.size())
        return;
    m_selected = index;
    m_editing = -1;
    emit changed();
}

void CaptureSession::deselect() {
    m_selected = -1;
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::undo() {
    if (editingText()) {
        cancelEditingText();
        return;
    }
    for (int i = m_anns.size() - 1; i >= 0; --i) {
        // 画笔即时生效但可用撤销移除；已打勾确认的其它标注不再被撤销
        if (m_anns[i].locked && m_anns[i].tool != Pen)
            continue;
        m_anns.removeAt(i);
        m_selected = -1;
        m_resizeHandle = NoHandle;
        emit changed();
        break;
    }
}

void CaptureSession::commitSelected() {
    if (editingText()) {
        const int idx = m_editing;
        const bool empty = m_anns[idx].text.trimmed().isEmpty();
        commitEditingText();
        if (empty || idx < 0 || idx >= m_anns.size())
            return;
        m_anns[idx].locked = true;
        m_selected = -1;
        emit changed();
        return;
    }
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    m_anns[m_selected].locked = true;
    m_selected = -1;
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

void CaptureSession::deleteSelected() {
    if (m_selected < 0 || m_selected >= m_anns.size())
        return;
    m_anns.removeAt(m_selected);
    m_selected = -1;
    m_resizeHandle = NoHandle;
    m_editing = -1;
    emit textEditingFinished();
    emit changed();
}

static int textStyleIndex(int editing, int selected, const QList<CaptureSession::Ann>& anns) {
    int idx = editing >= 0 ? editing : selected;
    if (idx < 0 || idx >= anns.size() || anns[idx].tool != CaptureSession::Text)
        return -1;
    return idx;
}

bool CaptureSession::textBold() const {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    return idx >= 0 ? m_anns[idx].bold : m_textBold;
}

bool CaptureSession::textItalic() const {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    return idx >= 0 ? m_anns[idx].italic : m_textItalic;
}

bool CaptureSession::textOutline() const {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    return idx >= 0 ? m_anns[idx].outline : m_textOutline;
}

QColor CaptureSession::textOutlineColor() const {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    return idx >= 0 ? m_anns[idx].outlineColor : m_textOutlineColor;
}

void CaptureSession::setTextOutlineColor(const QColor& c) {
    if (!c.isValid())
        return;
    m_textOutlineColor = c;
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    if (idx >= 0)
        m_anns[idx].outlineColor = c;
    emit changed();
}

qreal CaptureSession::textOutlineWidth() const {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    return idx >= 0 ? m_anns[idx].outlineWidth : m_textOutlineWidth;
}

void CaptureSession::setOutlineWidth(qreal w) {
    m_textOutlineWidth = qBound(0.5, w, 8.0);
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    if (idx >= 0)
        m_anns[idx].outlineWidth = m_textOutlineWidth;
    emit changed();
}

void CaptureSession::setMosaicSolid(bool solid) {
    m_mosaicSolid = solid;
    if (m_selected >= 0 && m_selected < m_anns.size() && m_anns[m_selected].tool == Mosaic)
        m_anns[m_selected].solidMosaic = solid;
    emit changed();
}

void CaptureSession::toggleTextBold() {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    m_textBold = !(idx >= 0 ? m_anns[idx].bold : m_textBold);
    if (idx >= 0)
        m_anns[idx].bold = m_textBold;
    emit changed();
}

void CaptureSession::toggleTextItalic() {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    m_textItalic = !(idx >= 0 ? m_anns[idx].italic : m_textItalic);
    if (idx >= 0)
        m_anns[idx].italic = m_textItalic;
    emit changed();
}

void CaptureSession::toggleTextOutline() {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns);
    m_textOutline = !(idx >= 0 ? m_anns[idx].outline : m_textOutline);
    if (idx >= 0)
        m_anns[idx].outline = m_textOutline;
    emit changed();
}

void CaptureSession::scaleSelected(qreal factor) {
    const int idx = textStyleIndex(m_editing, m_selected, m_anns) >= 0 && editingText()
                        ? m_editing
                        : m_selected;
    if (idx < 0 || idx >= m_anns.size())
        return;
    Ann& a = m_anns[idx];
    if (a.locked || a.tool == Pen)
        return;
    const QPointF c = rotCenter(a);
    const QRectF old = a.rect;
    qreal w = old.width() * factor;
    qreal h = old.height() * factor;
    const qreal minW = a.tool == Text ? 60.0 : 10.0;
    const qreal minH = a.tool == Text ? 24.0 : 10.0;
    w = qMax(minW, w);
    h = qMax(minH, h);
    const QRectF nr(c.x() - w / 2.0, c.y() - h / 2.0, w, h);
    if (a.tool == Arrow && old.width() > 0 && old.height() > 0) {
        auto mapPoint = [&](const QPointF& p) {
            return QPointF(nr.left() + (p.x() - old.left()) / old.width() * nr.width(),
                           nr.top() + (p.y() - old.top()) / old.height() * nr.height());
        };
        a.a = mapPoint(a.a);
        a.b = mapPoint(a.b);
    } else {
        a.a = nr.topLeft();
        a.b = nr.bottomRight();
        for (QPointF& p : a.path)
            p = QPointF(nr.left() + (p.x() - old.left()) / qMax(1.0, old.width()) * nr.width(),
                        nr.top() + (p.y() - old.top()) / qMax(1.0, old.height()) * nr.height());
    }
    if (a.tool == Text) {
        a.width = qBound(8.0, a.width * factor, 200.0);
        a.outlineWidth = qBound(0.5, a.outlineWidth * factor, 8.0);
    }
    a.rect = nr;
    emit changed();
}

void CaptureSession::setPicker(bool on) {
    if (on && !m_picker)
        m_toolBeforePicker = m_tool;
    m_picker = on;
    if (on) {
        m_tool = Move;
        m_editing = -1;
    } else if (m_tool == Move) {
        // 取色结束后回到取色前的工具，直接继续绘制（纯色马赛克/文字描边都能用）。
        m_tool = m_toolBeforePicker;
    }
    emit changed();
}

void CaptureSession::setPickerPos(const QPoint& global) {
    m_pickerPos = global;
    if (m_picker)
        emit changed();
}

QColor CaptureSession::colorAt(const QPoint& global) const {
    const QRect src = sourceRect(QRect(global, QSize(1, 1)));
    if (!m_full.rect().contains(src.topLeft()))
        return QColor();
    return m_full.pixelColor(src.topLeft());
}

void CaptureSession::copyColorAt(const QPoint& global) {
    const QColor c = colorAt(global);
    if (!c.isValid())
        return;
    QApplication::clipboard()->setText(c.name(QColor::HexRgb));
    m_color = c;
    if (m_selected >= 0 && m_selected < m_anns.size())
        m_anns[m_selected].color = c;
    qInfo() << "取色:" << c.name(QColor::HexRgb) << c.name(QColor::HexArgb) << c;
}

QImage CaptureSession::currentResult() const {
    if (!hasSelection())
        return QImage();
    const QRect sel = selection();

    // Windows：按各屏原始物理图合成，保留 4K/高 DPI 原始分辨率。
    if (!m_shots.isEmpty()) {
        qreal k = 1.0;
        for (const ScreenShot& sh : m_shots) {
            if (sh.logicalRect.intersects(sel))
                k = qMax(k, sh.scale);
        }
        QImage out(qRound(sel.width() * k), qRound(sel.height() * k),
                   QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::black);
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        for (const ScreenShot& sh : m_shots) {
            const QRect inter = sel.intersected(sh.logicalRect);
            if (inter.isEmpty() || sh.physical.isNull())
                continue;
            const QRectF srcF((inter.x() - sh.logicalRect.x()) * sh.scale,
                              (inter.y() - sh.logicalRect.y()) * sh.scale,
                              inter.width() * sh.scale, inter.height() * sh.scale);
            const QRectF dstF((inter.x() - sel.x()) * k, (inter.y() - sel.y()) * k,
                              inter.width() * k, inter.height() * k);
            p.drawImage(dstF, sh.physical, srcF);
        }
        const double sx = double(out.width()) / qMax(1, sel.width());
        const double sy = double(out.height()) / qMax(1, sel.height());
        p.scale(sx, sy);
        p.translate(-sel.topLeft());
        for (const Ann& a : m_anns)
            drawAnn(p, a, false, m_full);
        p.end();
        out.setDevicePixelRatio(sx);
        return out;
    }

    QImage out = m_full.copy(sourceRect(sel));
    if (out.isNull())
        return out;
    const double sx = double(out.width()) / qMax(1, sel.width());
    const double sy = double(out.height()) / qMax(1, sel.height());
    QPainter p(&out);
    p.scale(sx, sy);
    p.translate(-sel.topLeft());
    for (const Ann& a : m_anns)
        drawAnn(p, a, false, m_full);
    p.end();
    out.setDevicePixelRatio(sx);
    return out;
}

// 把可换行文字排版成矢量字形路径：描边是真正沿字形轮廓的圆角描边，
// 粗细、颜色可控，不会出现旧版八方向偏移绘制的锯齿和粗细不均。
static QPainterPath textGlyphPath(const CaptureSession::Ann& a)
{
    QPainterPath path;
    if (a.text.isEmpty())
        return path;
    QFont f;
    f.setPixelSize(qMax(10, qRound(a.width)));
    f.setBold(a.bold);
    f.setItalic(a.italic);
    QTextLayout layout(a.text, f);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    qreal y = 0;
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(qMax(1.0, a.rect.width()));
        line.setPosition(QPointF(0, y));
        const int start = line.textStart();
        const int len = line.textLength();
        if (len > 0) {
            const QString part = a.text.mid(start, len);
            // addText 的坐标是基线；QTextLine::ascent() 给出同一基线位置。
            path.addText(a.rect.topLeft() + line.position() + QPointF(0, line.ascent()), f, part);
        }
        y += line.height();
    }
    layout.endLayout();
    return path;
}

void CaptureSession::drawAnn(QPainter& p, const Ann& a, bool editing, const QImage& source) const {
    const QPointF c = rotCenter(a);
    p.save();
    p.translate(c);
    p.rotate(a.rotation);
    p.translate(-c);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(a.color, qMax(1.0, a.width)));
    switch (a.tool) {
    case Move:
        break;
    case Rect:
        p.setBrush(Qt::NoBrush);
        p.drawRect(a.rect);
        break;
    case Ellipse:
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(a.rect);
        break;
    case Arrow: {
        const QPointF aa = a.a;
        const QPointF bb = a.b;
        p.drawLine(aa, bb);
        const QLineF line(aa, bb);
        const qreal ang = std::atan2(-line.dy(), line.dx());
        const qreal len = qMax(12.0, a.width * 5);
        const QPointF p1 = bb - QPointF(std::cos(ang - M_PI / 7) * len, -std::sin(ang - M_PI / 7) * len);
        const QPointF p2 = bb - QPointF(std::cos(ang + M_PI / 7) * len, -std::sin(ang + M_PI / 7) * len);
        p.drawLine(bb, p1);
        p.drawLine(bb, p2);
        break;
    }
    case Pen:
        if (a.path.size() > 1)
            p.drawPolyline(a.path.constData(), a.path.size());
        break;
    case Mosaic: {
        if (a.solidMosaic) {
            // 纯色模式：用不透明的单一颜色整块覆盖，完全不保留底下像素。
            // 想保留画面做模糊/像素化时切回“像素化马赛克”模式即可。
            QColor solid = a.color;
            solid.setAlpha(255);
            p.save();
            p.setPen(Qt::NoPen);
            p.fillRect(a.rect, solid);
            p.restore();
        } else {
            QImage sub = source.copy(sourceRectFor(source, a.rect.toRect()));
            if (!sub.isNull()) {
                const QImage small = sub.scaled(qMax(1, sub.width() / 10), qMax(1, sub.height() / 10),
                                               Qt::IgnoreAspectRatio, Qt::FastTransformation);
                p.drawImage(a.rect, small.scaled(sub.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation));
            }
        }
        break;
    }
    case Text:
        if (!editing) {
            const QPainterPath path = textGlyphPath(a);
            if (!path.isEmpty()) {
                p.save();
                if (a.outline && a.outlineWidth > 0) {
                    p.setBrush(Qt::NoBrush);
                    p.setPen(QPen(a.outlineColor, a.outlineWidth * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.strokePath(path, p.pen());
                }
                p.setPen(Qt::NoPen);
                p.fillPath(path, a.color);
                p.restore();
            }
        }
        break;
    }
    p.restore();
}

void CaptureSession::paint(QPainter& p, QScreen* screen, const QRect& dirtyLocal) const {
    if (m_full.isNull())
        return;
    const QRect sr = screenRect(screen);
    const QRect logicalScreen(QPoint(0, 0), sr.size());

    const QImage bg = screenImage(screen, true);
    if (!bg.isNull()) {
        QRect bgTarget = logicalScreen;
        if (!dirtyLocal.isEmpty())
            bgTarget = dirtyLocal.intersected(logicalScreen);
        if (!bgTarget.isEmpty()) {
            const double bx = double(bg.width()) / qMax(1, logicalScreen.width());
            const double by = double(bg.height()) / qMax(1, logicalScreen.height());
            const QRect bgSrc(qRound(bgTarget.x() * bx), qRound(bgTarget.y() * by),
                              qRound(bgTarget.width() * bx), qRound(bgTarget.height() * by));
            p.drawImage(bgTarget, bg, bgSrc);
        }
    }

    p.save();
    p.translate(-sr.topLeft());
    p.setClipRect(sr);

    const QImage normal = screenImage(screen, false);
    const double sx = double(normal.width()) / qMax(1, sr.width());
    const double sy = double(normal.height()) / qMax(1, sr.height());
    auto drawNormalPart = [&](const QRect& part) {
        if (part.isEmpty())
            return;
        const QRect src(qRound((part.x() - sr.x()) * sx),
                        qRound((part.y() - sr.y()) * sy),
                        qRound(part.width() * sx), qRound(part.height() * sy));
        p.drawImage(part, normal, src);
    };

    const QRect sel = selection();
    const QImage disp = displayImage();

    if (m_hasResult) {
        if (!sel.isEmpty()) {
            drawNormalPart(sel);
            p.fillRect(sel, QColor(0, 0, 0, 170));
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(kAccent, 2));
            p.drawRect(sel.adjusted(0, 0, -1, -1));
            const QRect panel = sel.adjusted(4, 4, -4, -4);
            QFont f;
            f.setPixelSize(qMax(12, qMin(22, int(sel.height() / 8))));
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(panel, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_resultText);
        }
        p.restore();
        return;
    }

    if (m_selecting || m_hasSel) {
        if (!sel.isEmpty())
            drawNormalPart(sel);
        for (const Ann& a : m_anns)
            drawAnn(p, a, a.tool == Text && m_editing >= 0 && &a == &m_anns[m_editing], disp);
        if (!sel.isEmpty()) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(kAccent, 1.25));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(sel).adjusted(0.5, 0.5, -0.5, -0.5));
            const QFont f = Theme::uiFont(12, QFont::DemiBold);
            const QFontMetrics fm(f);
            const QString sizeText = QStringLiteral("%1 × %2").arg(sel.width()).arg(sel.height());
            const QRectF pill(sel.left() + 10, sel.top() + 10, fm.horizontalAdvance(sizeText) + 22, 25);
            p.setPen(QPen(QColor(124, 169, 255, 95), 1));
            p.setBrush(QColor(17, 21, 32, 228));
            p.drawRoundedRect(pill, 12, 12);
            p.setFont(f);
            p.setPen(QColor(214, 228, 255));
            p.drawText(pill, Qt::AlignCenter, sizeText);
            p.restore();
        }
    }
    p.restore();
}

void CaptureSession::paintSelectionHandles(QPainter& p, QScreen* screen) const {
    if (!hasSelection() || m_hasResult)
        return;
    const QRect sr = screenRect(screen);
    const QRect s = selection();
    p.save();
    p.translate(-sr.topLeft());
    p.setClipRect(sr);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(53, 108, 222), 1));
    p.setBrush(QColor(246, 249, 255));
    const QPoint pts[8] = {
        s.topLeft(), s.topRight(), s.bottomLeft(), s.bottomRight(),
        QPoint(s.center().x(), s.top()), QPoint(s.center().x(), s.bottom()),
        QPoint(s.left(), s.center().y()), QPoint(s.right(), s.center().y())
    };
    for (const QPoint& pt : pts) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawRoundedRect(QRectF(pt.x() - 4.0, pt.y() - 3.0, 8.5, 8.5), 2.4, 2.4);
        p.setPen(QPen(QColor(53, 108, 222), 1));
        p.setBrush(QColor(246, 249, 255));
        p.drawRoundedRect(QRectF(pt.x() - 3.5, pt.y() - 3.5, 7.5, 7.5), 2.0, 2.0);
    }
    p.restore();
}

void CaptureSession::paintHandles(QPainter& p, QScreen* screen) const {
    int idx = editingText() ? m_editing : m_selected;
    if (idx < 0 || idx >= m_anns.size())
        return;
    const QRect sr = screenRect(screen);
    const Ann& a = m_anns[idx];
    if (a.locked)
        return;
    if (a.tool == Pen)
        return;   // 画笔不做选中编辑
    const bool frameTools = a.tool == Rect || a.tool == Ellipse || a.tool == Arrow || a.tool == Mosaic || a.tool == Text;
    const QPointF c = rotCenter(a);
    p.save();
    p.translate(-sr.topLeft());
    p.setClipRect(sr);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(137, 177, 255, 165), 1.1, Qt::CustomDashLine));
    QPen framePen = p.pen();
    framePen.setDashPattern({5.0, 4.0});
    p.setPen(framePen);
    p.setBrush(Qt::NoBrush);
    p.translate(c);
    p.rotate(a.rotation);
    p.translate(-c);
    if (frameTools)
        p.drawRect(a.rect);

    const QPointF tl = a.rect.topLeft();
    const QPointF tr = a.rect.topRight();
    const QPointF bl = a.rect.bottomLeft();
    const QPointF br = a.rect.bottomRight();
    const QPointF t(c.x(), a.rect.top());
    const QPointF b(c.x(), a.rect.bottom());
    const QPointF l(a.rect.left(), c.y());
    const QPointF r(a.rect.right(), c.y());
    auto handle = [&](const QPointF& pt) {
        p.setPen(QPen(QColor(46, 98, 208), 1));
        p.setBrush(QColor(247, 250, 255));
        p.drawRoundedRect(QRectF(pt.x() - 3.5, pt.y() - 3.5, 7.0, 7.0), 1.8, 1.8);
    };
    if (frameTools) {
        handle(tl); handle(tr); handle(bl); handle(br);
        handle(t); handle(b); handle(l); handle(r);
    }

    // 旋转图标（右下角外侧）与确认勾（右上角外侧）
    const qreal rad = qDegreesToRadians(a.rotation);
    const QPointF right(std::cos(rad), std::sin(rad));
    const QPointF up(-std::sin(rad), -std::cos(rad));
    const QPointF rot = br + right * 22.0 - up * 22.0;
    const QPointF check = tr + right * 18.0 + up * 18.0;
    const QPointF del = bl - right * 18.0 + up * 18.0;
    auto orb = [&](const QPointF& pos) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 82));
        p.drawEllipse(pos + QPointF(0, 1.5), 10.8, 10.8);
        p.setBrush(QColor(23, 27, 40, 246));
        p.setPen(QPen(QColor(255, 255, 255, 52), 1));
        p.drawEllipse(pos, 9.5, 9.5);
    };
    orb(check);
    Icons::draw(p, Icons::Id::Check, QRectF(check.x() - 6.3, check.y() - 6.3, 12.6, 12.6), Theme::success(), 1.9);
    orb(rot);
    Icons::draw(p, Icons::Id::Rotate, QRectF(rot.x() - 6.5, rot.y() - 6.5, 13, 13), QColor(158, 192, 255), 1.8);
    orb(del);
    Icons::draw(p, Icons::Id::Trash, QRectF(del.x() - 6.3, del.y() - 6.3, 12.6, 12.6), QColor(255, 128, 128), 1.65);
    p.restore();
}

void CaptureSession::requestAction(int action) {
    if (!hasSelection())
        return;
    emit actionRequested(action, currentResult(), selection());
}
