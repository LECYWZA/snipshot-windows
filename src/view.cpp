#include "view.h"
#include "session.h"
#include "screenutil.h"
#include "theme.h"
#include "icons.h"

#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QTextEdit>
#include <QColorDialog>
#include <QMenu>
#include <QToolTip>
#include <QToolButton>
#include <QWidgetAction>
#include <QGridLayout>
#include <QLinearGradient>
#include <QClipboard>
#include <QApplication>
#include <QScreen>
#include <QWindow>
#include <QTimer>
#include <QDebug>
#include <QElapsedTimer>
#include <QFont>
#include <QPainterPath>
#include <cmath>
#include <functional>

static const QColor kAccent(96, 150, 255);
static const QStringList kToolNames{
    QStringLiteral("移动"), QStringLiteral("矩形"), QStringLiteral("椭圆"), QStringLiteral("箭头"),
    QStringLiteral("画笔"), QStringLiteral("马赛克 / 纯色遮盖"), QStringLiteral("文字"), QStringLiteral("取色"),
    QStringLiteral("颜色"), QStringLiteral("减小粗细"), QStringLiteral("增大粗细"),
    QStringLiteral("粗体 (Ctrl+B)"), QStringLiteral("斜体 (Ctrl+I)"), QStringLiteral("文字描边开关"),
    QStringLiteral("马赛克样式"), QStringLiteral("文字描边颜色"),
    QStringLiteral("减小描边粗细"), QStringLiteral("增大描边粗细")
};
static const QStringList kActionNames{
    QStringLiteral("保存"), QStringLiteral("复制"), QStringLiteral("贴图"),
    QStringLiteral("翻译"), QStringLiteral("OCR"), QStringLiteral("撤销"),
    QStringLiteral("保存 (Enter)"), QStringLiteral("复制 (Ctrl+C)"), QStringLiteral("贴图 (F2)"),
    QStringLiteral("翻译"), QStringLiteral("提取文字"), QStringLiteral("撤销 (Ctrl+Z)")
};

namespace {
constexpr int kShadow = 6;
constexpr int kPadX = 7;
constexpr int kSurfaceH = 40;
constexpr int kButtonH = 34;
constexpr int kToolbarGap = 6;

struct ToolSlot {
    int index;
    int width;
    int gapBefore;
};

QList<ToolSlot> toolbarSlots(bool tools, const std::function<bool(int)>& visible)
{
    if (!tools) {
        return {
            {0, 78, 0}, {1, 66, 2}, {2, 66, 2},
            {3, 76, 9}, {4, 64, 2}, {5, 36, 9}
        };
    }
    const int widths[18] = {36, 36, 36, 36, 36, 36, 36, 36, 38, 28, 28, 32, 32, 32, 38, 32, 28, 28};
    const int gaps[18] = {0, 9, 2, 2, 2, 2, 2, 9, 9, 8, 28, 9, 2, 2, 9, 9, 8, 28};
    QList<ToolSlot> out;
    for (int i = 0; i < 18; ++i) {
        if (!visible(i))
            continue;
        out.append({i, widths[i], gaps[i]});
    }
    return out;
}

int slotsWidth(const QList<ToolSlot>& specs)
{
    int w = 0;
    bool first = true;
    for (const ToolSlot& s : specs) {
        if (!first)
            w += s.gapBefore;
        w += s.width;
        first = false;
    }
    return w;
}
}

OverlayView::OverlayView(CaptureSession* session, QScreen* screen, QWidget* parent)
    : QWidget(parent), m_session(session), m_screen(screen) {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    winId();
    if (windowHandle()) {
        connect(windowHandle(), &QWindow::screenChanged, this, [this](QScreen* s) {
            if (s && s != m_screen && geometry() == s->geometry()) {
                m_screen = s;
                update();
                syncEditor();
            }
        });
    }
    // Windows 下 showFullScreen() 会把窗口吸到“当前屏幕”，负坐标副屏容易跑到主屏；
    // 这里改成无边框、铺满目标屏几何区域的普通窗口，定位稳定且照样盖住任务栏。
    setGeometry(logicalScreenGeometry(screen));
    qInfo() << "OverlayView 请求屏幕:" << (screen ? screen->name() : QStringLiteral("?"))
            << logicalScreenGeometry(screen);
    show();
    raise();
    if (windowHandle())
        windowHandle()->setScreen(screen);
    setGeometry(logicalScreenGeometry(screen));
    QTimer::singleShot(200, this, [this]() {
        if (windowHandle() && windowHandle()->screen()) {
            qInfo() << "OverlayView 实际屏幕:" << windowHandle()->screen()->name()
                    << windowHandle()->screen()->geometry() << "窗口:" << geometry();
        }
    });
    connect(m_session, &CaptureSession::changed, this, &OverlayView::onSessionChanged);
    connect(m_session, &CaptureSession::textEditingStarted, this, [this]() { syncEditor(); });
    connect(m_session, &CaptureSession::textEditingFinished, this, [this]() {
        destroyEditor();
        update();
    });
}

OverlayView::~OverlayView() {
    destroyEditor();
}

void OverlayView::setActive(bool on) {
    if (m_active == on)
        return;
    if (!on)
        destroyEditor();
    m_active = on;
    if (on) {
        show();
        raise();
        if (windowHandle())
            windowHandle()->requestActivate();
        setFocus();
        syncEditor();
    }
    update();
}

QPoint OverlayView::toGlobal(const QPoint& local) const {
    return local + m_session->screenRect(m_screen).topLeft();
}

bool OverlayView::toolbarShown() const {
    return m_active && m_session && m_session->mode() == CaptureSession::Snip
           && m_session->hasSelection() && !m_session->hasResult()
           && !m_session->processing();
}

QRect OverlayView::toolbarRect(bool tools) const {
    return toolbarRectFor(m_session->selection(), tools);
}

static Qt::CursorShape handleCursor(int h) {
    switch (h) {
    case CaptureSession::TopLeft:
    case CaptureSession::BottomRight:
        return Qt::SizeFDiagCursor;
    case CaptureSession::TopRight:
    case CaptureSession::BottomLeft:
        return Qt::SizeBDiagCursor;
    case CaptureSession::Left:
    case CaptureSession::Right:
        return Qt::SizeHorCursor;
    case CaptureSession::Top:
    case CaptureSession::Bottom:
        return Qt::SizeVerCursor;
    case CaptureSession::Rotate:
        return Qt::PointingHandCursor;
    case CaptureSession::Check:
    case CaptureSession::Delete:
        return Qt::PointingHandCursor;
    default:
        return Qt::ArrowCursor;
    }
}

void OverlayView::updateCursorAt(const QPoint& g) {
    if (!m_session) {
        setCursor(Qt::CrossCursor);
        return;
    }
    if (m_session->pickerActive()) {
        setCursor(Qt::CrossCursor);
        return;
    }
    if (m_session->hasSelection()) {
        if (toolbarShown()
            && (toolbarRect(true).contains(g) || toolbarRect(false).contains(g))) {
            setCursor(Qt::ArrowCursor);
            return;
        }
        const int sh = m_session->selectionHandleAt(g);
        if (sh != CaptureSession::NoHandle) {
            setCursor(handleCursor(sh));
            return;
        }
        const int h = m_session->handleAt(g);
        if (h != CaptureSession::NoHandle) {
            setCursor(handleCursor(h));
            return;
        }
        if (m_session->selection().contains(g)) {
            if (m_session->hasResult()) {
                setCursor(Qt::ArrowCursor);
                return;
            }
            switch (m_session->tool()) {
            case CaptureSession::Move:
                setCursor(Qt::SizeAllCursor);
                break;
            case CaptureSession::Text:
                setCursor(Qt::IBeamCursor);
                break;
            default:
                setCursor(Qt::CrossCursor);
                break;
            }
            return;
        }
    }
    setCursor(Qt::CrossCursor);
}

void OverlayView::updateHover(const QPoint& local) {
    if (!toolbarShown()) {
        if (m_hoverToolIdx == -1 && m_hoverActionIdx == -1)
            return;
        m_hoverToolIdx = -1;
        m_hoverActionIdx = -1;
        update();
        return;
    }
    const int t = toolbarHit(local, true);
    const int a = toolbarHit(local, false);
    if (t == m_hoverToolIdx && a == m_hoverActionIdx)
        return;
    m_hoverToolIdx = t;
    m_hoverActionIdx = a;
    if (t >= 0) {
        QString tip = kToolNames.value(t);
        if (t == 14)
            tip = m_session->mosaicSolid()
                      ? QStringLiteral("当前：纯色遮盖 · 不透明覆盖（点击切回像素化马赛克）")
                      : QStringLiteral("当前：像素化马赛克（点击切换为纯色遮盖）");
        QToolTip::showText(QCursor::pos(), tip, this, QRect(), 2500);
    }
    else if (a >= 0)
        QToolTip::showText(QCursor::pos(), kActionNames.value(6 + a), this, QRect(), 2500);
    else
        QToolTip::hideText();
    const QRect scr = m_session->screenRect(m_screen);
    update(toolbarRect(true).translated(-scr.topLeft()));
    update(toolbarRect(false).translated(-scr.topLeft()));
}

bool OverlayView::toolIndexVisible(int idx) const
{
    if (!m_session || idx < 0 || idx > 17)
        return false;
    if (idx < 8)
        return true;
    if (m_session->pickerActive())
        return false;
    const CaptureSession::Tool tool = m_session->tool();
    if (idx <= 10) {
        if (tool == CaptureSession::Move)
            return false;
        // 像素化马赛克只取画面颜色；切到纯色遮盖后才显示颜色选择。
        // 纯色是整块不透明填充，不需要粗细按钮；马赛克覆盖范围由拖拽矩形决定。
        if (tool == CaptureSession::Mosaic) {
            if (idx == 8)
                return m_session->mosaicSolid();
            return false;
        }
        return true;
    }
    const CaptureSession::Ann* sel = m_session->selectedAnn();
    const bool textContext = tool == CaptureSession::Text || m_session->editingText()
                             || (sel && sel->tool == CaptureSession::Text);
    if (idx <= 13)
        return textContext;
    if (idx == 14)
        return tool == CaptureSession::Mosaic;
    return textContext && m_session->textOutline();
}

QSize OverlayView::toolbarSize(bool tools) const
{
    std::function<bool(int)> visible = [this](int i) { return toolIndexVisible(i); };
    if (tools) {
        return QSize(slotsWidth(toolbarSlots(true, visible)) + 2 * (kShadow + kPadX),
                     kSurfaceH + 2 * kShadow);
    }
    return QSize(slotsWidth(toolbarSlots(false, visible)) + 2 * (kShadow + kPadX),
                 kSurfaceH + 2 * kShadow);
}

QList<QRect> OverlayView::toolbarButtonRects(bool tools) const
{
    QList<QRect> rects;
    const int count = tools ? 18 : 6;
    for (int i = 0; i < count; ++i)
        rects.append(QRect());
    if (!m_session)
        return rects;
    std::function<bool(int)> visible = [this](int i) { return toolIndexVisible(i); };
    const QList<ToolSlot> specs = toolbarSlots(tools, visible);
    const QRect tb = toolbarRect(tools);
    int x = tb.left() + kShadow + kPadX;
    const int y = tb.top() + kShadow + (kSurfaceH - kButtonH) / 2;
    bool first = true;
    for (const ToolSlot& s : specs) {
        if (!first)
            x += s.gapBefore;
        rects[s.index] = QRect(x, y, s.width, kButtonH);
        x += s.width;
        first = false;
    }
    return rects;
}

QRect OverlayView::toolbarRectFor(const QRect& sel, bool tools) const {
    const QRect scr = m_session->screenRect(m_screen);
    const QSize sz = toolbarSize(tools);
    const int w = sz.width(), h = sz.height(), gap = kToolbarGap;
    auto place = [&](int width, int y) {
        int x = sel.right() - width + 1;
        if (x + width - 1 > scr.right())
            x = scr.right() - width + 1;
        if (x < scr.left())
            x = scr.left();
        if (y < scr.top())
            y = scr.top();
        if (y + h - 1 > scr.bottom())
            y = scr.bottom() - h + 1;
        return QRect(x, y, width, h);
    };
    if (tools) {
        // 优先放在选区上方；上方放不下时改放到选区下方；都不行才贴进选区内。
        int y = sel.top() - h - gap;
        if (y < scr.top()) {
            y = sel.bottom() + gap + 1;
            if (y + h - 1 > scr.bottom())
                y = sel.top() + gap;
        }
        return place(w, y);
    }
    // 操作栏默认放在选区下方；和工具条冲突时紧贴着它排成两行，
    // 尽量不盖住选区内容（靠屏幕顶部/底部时尤其明显）。
    const QRect tool = toolbarRectFor(sel, true);
    const bool toolAbove = tool.bottom() < sel.top();
    const bool toolBelow = tool.top() > sel.bottom();
    int y = toolBelow ? tool.bottom() + gap + 1 : sel.bottom() + gap + 1;
    if (y + h - 1 > scr.bottom()) {
        if (toolAbove) {
            const int stacked = tool.top() - gap - h;
            y = stacked >= scr.top() ? stacked : sel.bottom() - h - gap;
        } else {
            y = sel.bottom() - h - gap;
        }
    }
    return place(w, y);
}

int OverlayView::toolbarHit(const QPoint& local, bool tools) const {
    const QPoint g = toGlobal(local);
    const QList<QRect> rects = toolbarButtonRects(tools);
    for (int i = 0; i < rects.size(); ++i) {
        if (!rects.at(i).isNull() && rects.at(i).contains(g))
            return i;
    }
    return -1;
}

void OverlayView::toolbarClick(int idx, bool tools) {
    if (!tools) {
        switch (idx) {
        case 0: m_session->requestAction(0); break;
        case 1: m_session->requestAction(1); break;
        case 2: m_session->requestAction(2); break;
        case 3: m_session->requestAction(3); break;
        case 4: m_session->requestAction(4); break;
        case 5: m_session->undo(); break;
        default: break;
        }
        return;
    }
    if (idx <= 7 && m_session->editingText())
        m_session->commitEditingText();
    switch (idx) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6:
        m_session->setPicker(false);
        m_session->setTool(CaptureSession::Tool(idx));
        break;
    case 7:
        m_session->setPicker(!m_session->pickerActive());
        break;
    case 8:
        showColorMenu();
        break;
    case 9:
        m_session->setWidth(m_session->width() - 1.0);
        break;
    case 10:
        m_session->setWidth(m_session->width() + 1.0);
        break;
    case 11:
        m_session->toggleTextBold();
        break;
    case 12:
        m_session->toggleTextItalic();
        break;
    case 13:
        m_session->toggleTextOutline();
        break;
    case 14:
        m_session->setMosaicSolid(!m_session->mosaicSolid());
        break;
    case 15:
        showColorMenu(true);
        break;
    case 16:
        m_session->setOutlineWidth(m_session->textOutlineWidth() - 0.5);
        break;
    case 17:
        m_session->setOutlineWidth(m_session->textOutlineWidth() + 0.5);
        break;
    default:
        break;
    }
    if (tools)
        updateCursorAt(QCursor::pos());
}

void OverlayView::showColorMenu(bool outline) {
    QMenu menu(this);
    const QColor presets[] = {
        QColor("#FF5D6C"), QColor("#FF9F43"), QColor("#FFD166"), QColor("#2ED3A0"), QColor("#36C5F0"),
        QColor("#4C8DFF"), QColor("#A78BFA"), QColor("#F472B6"), QColor("#F8FAFC"), QColor("#1F2430")
    };
    auto* paletteWidget = new QWidget(&menu);
    paletteWidget->setAttribute(Qt::WA_TranslucentBackground);
    auto* grid = new QGridLayout(paletteWidget);
    grid->setContentsMargins(10, 8, 10, 8);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    int col = 0, row = 0;
    for (const QColor& c : presets) {
        auto* btn = new QToolButton(paletteWidget);
        btn->setFixedSize(30, 30);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(c.name(QColor::HexRgb));
        btn->setStyleSheet(QStringLiteral(
                               "QToolButton { background: %1; border: 1px solid rgba(255,255,255,60); border-radius: 8px; }"
                               "QToolButton:hover { border: 2px solid #FFFFFF; }"
                               "QToolButton:pressed { border: 2px solid #4C8DFF; }")
                               .arg(c.name(QColor::HexRgb)));
        connect(btn, &QToolButton::clicked, &menu, [this, &menu, c, outline]() {
            if (outline)
                m_session->setTextOutlineColor(c);
            else
                m_session->setColor(c);
            menu.close();
        });
        grid->addWidget(btn, row, col);
        if (++col == 5) {
            col = 0;
            ++row;
        }
    }
    auto* paletteAction = new QWidgetAction(&menu);
    paletteAction->setDefaultWidget(paletteWidget);
    menu.addAction(paletteAction);
    menu.addSeparator();
    QAction* custom = menu.addAction(Icons::icon(Icons::Id::Picker, Theme::accentText(), 16),
                                     outline ? QStringLiteral("自定义描边颜色…") : QStringLiteral("自定义颜色…"));
    connect(custom, &QAction::triggered, this, [this, outline]() {
        const QColor c = QColorDialog::getColor(outline ? m_session->textOutlineColor() : m_session->color(), this,
                                                outline ? QStringLiteral("选择描边颜色") : QStringLiteral("选择颜色"),
                                                QColorDialog::ShowAlphaChannel);
        if (c.isValid()) {
            if (outline)
                m_session->setTextOutlineColor(c);
            else
                m_session->setColor(c);
        }
    });
    menu.exec(QCursor::pos());
}

void OverlayView::drawToolbar(QPainter& p, bool tools) {
    const QRect outer = toolbarRect(tools);
    const QList<QRect> rects = toolbarButtonRects(tools);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF surface = QRectF(outer).adjusted(kShadow, kShadow, -kShadow, -kShadow);

    // 轻量投影与带细微高光的深色磨砂面板。
    p.setPen(Qt::NoPen);
    for (int i = 3; i >= 1; --i) {
        p.setBrush(QColor(0, 0, 0, 18 + i * 5));
        p.drawRoundedRect(surface.adjusted(-i * 0.6, 1.0 + i * 0.4, i * 0.6, 1.0 + i * 0.6),
                          12 + i, 12 + i);
    }
    QLinearGradient panel(surface.topLeft(), surface.bottomLeft());
    panel.setColorAt(0.0, QColor(33, 37, 51, 248));
    panel.setColorAt(0.55, QColor(27, 31, 43, 248));
    panel.setColorAt(1.0, QColor(21, 24, 35, 248));
    p.setBrush(panel);
    p.setPen(QPen(QColor(255, 255, 255, 30), 1));
    p.drawRoundedRect(surface.adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);

    // 相邻可见按钮之间留出 9px 分组间距时画细分隔线，隐藏按钮不会留下空槽。
    int previousVisible = -1;
    for (int i = 0; i < rects.size(); ++i) {
        if (rects.at(i).isNull())
            continue;
        if (previousVisible >= 0) {
            const int gap = rects.at(i).left() - rects.at(previousVisible).right() - 1;
            if (gap >= 8 && gap <= 10) {
                const qreal x = (rects.at(previousVisible).right() + rects.at(i).left()) / 2.0;
                p.setPen(QPen(QColor(255, 255, 255, 24), 1));
                p.drawLine(QPointF(x + 0.5, surface.top() + 11), QPointF(x + 0.5, surface.bottom() - 11));
            }
        }
        previousVisible = i;
    }

    const Icons::Id toolIcons[8] = {
        Icons::Id::Move, Icons::Id::Rect, Icons::Id::Ellipse, Icons::Id::Arrow,
        Icons::Id::Pen, Icons::Id::Mosaic, Icons::Id::Text, Icons::Id::Picker
    };
    const Icons::Id actionIcons[6] = {
        Icons::Id::Save, Icons::Id::Copy, Icons::Id::Pin,
        Icons::Id::Translate, Icons::Id::Ocr, Icons::Id::Undo
    };
    for (int i = 0; i < rects.size(); ++i) {
        const QRect r = rects.at(i);
        if (r.isNull())
            continue;
        const QRectF br = QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool hovered = tools ? (i == m_hoverToolIdx) : (i == m_hoverActionIdx);
        const bool pressed = tools ? (i == m_pressedToolIdx) : (i == m_pressedActionIdx);
        bool active = false;
        if (tools) {
            if (i <= 6)
                active = m_session->tool() == CaptureSession::Tool(i) && !m_session->pickerActive();
            else if (i == 7)
                active = m_session->pickerActive();
            else if (i == 11)
                active = m_session->textBold();
            else if (i == 12)
                active = m_session->textItalic();
            else if (i == 13)
                active = m_session->textOutline();
            else if (i == 14)
                active = m_session->mosaicSolid();
        }

        QColor bg(Qt::transparent), border(Qt::transparent), fg(190, 198, 216);
        if (tools) {
            if (active) {
                bg = QColor(76, 141, 255, 54);
                border = QColor(107, 160, 255, 120);
                fg = QColor(168, 200, 255);
            } else if (pressed) {
                bg = QColor(255, 255, 255, 30);
                border = QColor(255, 255, 255, 30);
                fg = Qt::white;
            } else if (hovered) {
                bg = QColor(255, 255, 255, 18);
                border = QColor(255, 255, 255, 24);
                fg = Theme::text();
            }
        } else if (i == 0) {
            bg = pressed ? QColor(61, 121, 230) : hovered ? QColor(103, 160, 255) : QColor(76, 141, 255);
            border = QColor(127, 176, 255);
            fg = Qt::white;
        } else {
            if (pressed) {
                bg = QColor(255, 255, 255, 30);
                border = QColor(255, 255, 255, 30);
            } else if (hovered) {
                bg = QColor(255, 255, 255, 18);
                border = QColor(255, 255, 255, 24);
            }
            fg = (i == 3 || i == 4) ? QColor(160, 195, 255) : (i == 5 ? Theme::textSecondary() : QColor(214, 221, 235));
            if (hovered || pressed)
                fg = Theme::text();
        }
        if (bg.alpha() > 0) {
            p.setBrush(bg);
            p.setPen(border.alpha() > 0 ? QPen(border, 1) : Qt::NoPen);
            p.drawRoundedRect(br, 8, 8);
        }

        if (tools && i < 8) {
            Icons::draw(p, toolIcons[i], QRectF(r.center().x() - 9.0, r.center().y() - 9.0, 18, 18), fg, 1.7);
        } else if (tools && i == 8) {
            const QRectF sw(r.center().x() - 9.0, r.center().y() - 9.0, 18, 18);
            p.setBrush(m_session->color());
            p.setPen(QPen(QColor(255, 255, 255, 86), 1));
            p.drawRoundedRect(sw, 5, 5);
        } else if (tools && (i == 9 || i == 10)) {
            Icons::draw(p, i == 9 ? Icons::Id::Minus : Icons::Id::Plus,
                        QRectF(r.center().x() - 8.0, r.center().y() - 8.0, 16, 16), fg, 1.9);
        } else if (tools && i == 14) {
            Icons::draw(p, Icons::Id::Mosaic,
                        QRectF(r.center().x() - 9.0, r.center().y() - 9.0, 18, 18), fg, 1.7);
            if (m_session->mosaicSolid()) {
                p.setPen(QPen(QColor(255, 255, 255, 150), 1));
                p.setBrush(m_session->color());
                p.drawRoundedRect(QRectF(r.right() - 11.0, r.bottom() - 11.0, 7, 7), 1.6, 1.6);
            }
        } else if (tools && i == 15) {
            const QRectF sw(r.center().x() - 9.0, r.center().y() - 9.0, 18, 18);
            p.setBrush(QColor(22, 27, 40));
            p.setPen(QPen(m_session->textOutlineColor(), qBound(2.0, m_session->textOutlineWidth(), 4.5)));
            p.drawRoundedRect(sw.adjusted(1, 1, -1, -1), 4.5, 4.5);
        } else if (tools && (i == 16 || i == 17)) {
            Icons::draw(p, i == 16 ? Icons::Id::Minus : Icons::Id::Plus,
                        QRectF(r.center().x() - 8.0, r.center().y() - 8.0, 16, 16), fg, 1.9);
        } else if (tools && i >= 11 && i <= 13) {
            QFont f = Theme::uiFont(15, i == 11 ? QFont::Bold : QFont::Normal);
            f.setItalic(i == 12);
            p.setFont(f);
            p.setPen(fg);
            p.drawText(QRectF(r), Qt::AlignCenter, i == 11 ? QStringLiteral("B")
                                                    : i == 12 ? QStringLiteral("I")
                                                              : QStringLiteral("A"));
        } else {
            QFont f = Theme::uiFont(12, i == 0 ? QFont::DemiBold : QFont::Normal);
            p.setFont(f);
            const QFontMetrics fm(f);
            const QString label = kActionNames.value(i);
            if (i == 5) {
                Icons::draw(p, actionIcons[i], QRectF(r.center().x() - 8.5, r.center().y() - 8.5, 17, 17), fg, 1.7);
            } else {
                const int iconW = 16;
                const int gap = 5;
                const int total = iconW + gap + fm.horizontalAdvance(label);
                const int sx = r.left() + (r.width() - total) / 2;
                Icons::draw(p, actionIcons[i],
                            QRectF(sx, r.center().y() - 8.0, iconW, iconW), fg, 1.65);
                p.setPen(fg);
                p.drawText(QRectF(sx + iconW + gap, r.top(), total - iconW - gap + 2, r.height()),
                           Qt::AlignLeft | Qt::AlignVCenter, label);
            }
        }
    }
    // 粗细数值显示在 − / + 两个按钮之间。
    if (tools && rects.size() > 10 && !rects.at(9).isNull() && !rects.at(10).isNull()) {
        const QRect valueRect(rects.at(9).right() + 1, rects.at(9).top(),
                             rects.at(10).left() - rects.at(9).right() - 1, rects.at(9).height());
        p.setFont(Theme::uiFont(12, QFont::DemiBold));
        p.setPen(Theme::textSecondary());
        p.drawText(valueRect, Qt::AlignCenter, QString::number(qRound(m_session->width())));
    }
    if (tools && rects.size() > 17 && !rects.at(16).isNull() && !rects.at(17).isNull()) {
        const QRect valueRect(rects.at(16).right() + 1, rects.at(16).top(),
                             rects.at(17).left() - rects.at(16).right() - 1, rects.at(16).height());
        p.setFont(Theme::uiFont(11, QFont::DemiBold));
        p.setPen(Theme::textSecondary());
        p.drawText(valueRect, Qt::AlignCenter, QString::number(m_session->textOutlineWidth(), 'f', 1));
    }
    p.restore();
}

void OverlayView::drawPicker(QPainter& p) {
    const QPoint g = m_session->pickerPos();
    const QColor c = m_session->colorAt(g);
    if (!c.isValid())
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // 取色环
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(10, 12, 18, 190), 3));
    p.drawEllipse(QPointF(g), 9.5, 9.5);
    p.setPen(QPen(QColor(255, 255, 255, 235), 1.4));
    p.drawEllipse(QPointF(g), 9.5, 9.5);
    p.drawLine(QPointF(g.x() - 3, g.y()), QPointF(g.x() + 3, g.y()));
    p.drawLine(QPointF(g.x(), g.y() - 3), QPointF(g.x(), g.y() + 3));

    const QSize panelSize(230, 88);
    QRect panel(g.x() + 20, g.y() + 20, panelSize.width(), panelSize.height());
    const QRect scr = m_session->screenRect(m_screen);
    if (panel.right() > scr.right())
        panel.moveRight(g.x() - 20);
    if (panel.bottom() > scr.bottom())
        panel.moveBottom(g.y() - 20);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 72));
    p.drawRoundedRect(QRectF(panel).translated(0, 3).adjusted(-2, -2, 2, 2), 14, 14);
    p.setBrush(QColor(23, 27, 39, 248));
    p.setPen(QPen(QColor(255, 255, 255, 32), 1));
    p.drawRoundedRect(QRectF(panel).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    const QRectF sw(panel.left() + 12, panel.top() + 12, 48, 48);
    p.setBrush(c);
    p.setPen(QPen(QColor(255, 255, 255, 95), 1));
    p.drawRoundedRect(sw, 8, 8);
    p.setFont(Theme::uiFont(14, QFont::DemiBold));
    p.setPen(Theme::text());
    p.drawText(QRectF(panel.left() + 72, panel.top() + 12, 146, 23), Qt::AlignLeft | Qt::AlignVCenter,
               c.name(QColor::HexRgb).toUpper());
    p.setFont(Theme::uiFont(11));
    p.setPen(Theme::textMuted());
    p.drawText(QRectF(panel.left() + 72, panel.top() + 35, 150, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("RGBA  %1, %2, %3, %4").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha()));
    p.setPen(QPen(QColor(255, 255, 255, 20), 1));
    p.drawLine(QPointF(panel.left() + 12, panel.top() + 67.5), QPointF(panel.right() - 12, panel.top() + 67.5));
    p.setFont(Theme::uiFont(11));
    p.setPen(Theme::textSecondary());
    p.drawText(QRectF(panel.left() + 12, panel.top() + 69, 206, 16), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("单击复制色值  ·  Esc 退出"));
    p.restore();
}

void OverlayView::drawResultHint(QPainter& p) {
    const QRect sel = m_session->selection();
    if (sel.isEmpty())
        return;
    const QString hint = QStringLiteral("Ctrl+C 复制 • Esc 关闭");
    const QFont f = Theme::uiFont(12);
    const QFontMetrics fm(f);
    QRect r(sel.left(), sel.top() - 34, fm.horizontalAdvance(hint) + 24, 26);
    if (r.top() < m_session->screenRect(m_screen).top())
        r.moveTop(sel.top() + 8);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(255, 255, 255, 28), 1));
    p.setBrush(QColor(23, 27, 39, 238));
    p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
    p.setFont(f);
    p.setPen(Theme::textSecondary());
    p.drawText(r, Qt::AlignCenter, hint);
    p.restore();
}

void OverlayView::onSessionChanged() {
    if (!m_session)
        return;
    const QRect sel = m_session->selection();
    const bool result = m_session->hasResult();
    const bool processing = m_session->processing();
    const bool picker = m_session->pickerActive();
    const QString state = QString("%1|%2|%3|%4|%5|%6|%7|%8|%9")
        .arg(int(m_session->mode()))
        .arg(int(m_session->tool()))
        .arg(m_session->hasSelection())
        .arg(m_session->selecting())
        .arg(result)
        .arg(processing)
        .arg(m_session->editingText())
        .arg(m_session->selectedAnn() != nullptr)
        .arg(m_session->color().rgba() ^ int(m_session->width()));

    // 状态变化（工具/选区创建完成/结果等）才整屏重绘；
    // 拖拽过程中只刷旧选区+新选区的脏矩形。
    if (state != m_prevState || result || processing || picker) {
        m_prevState = state;
        m_prevSelection = sel;
        update();
        syncEditor();
        return;
    }

    // 残影多来自旧工具栏/旧控制手柄的外框：把旧、新工具栏和手柄
    // 都显式并进脏区，并留足边距抗高分屏取整。
    QRect dirty = m_prevSelection.united(sel).adjusted(-100, -100, 100, 100);
    if (!m_prevSelection.isEmpty())
        dirty |= toolbarRectFor(m_prevSelection, true) | toolbarRectFor(m_prevSelection, false);
    if (m_session->hasSelection() && !result) {
        dirty |= toolbarRect(true);
        dirty |= toolbarRect(false);
    }
    m_prevSelection = sel;

    const QRect local = dirty.translated(-m_session->screenRect(m_screen).topLeft())
                            .intersected(rect());
    if (!local.isEmpty())
        update(local);
    syncEditor();
    if (QGuiApplication::mouseButtons() == Qt::NoButton)
        updateCursorAt(QCursor::pos());
}

void OverlayView::paintEvent(QPaintEvent* ev) {
    QElapsedTimer timer;
    timer.start();
    QPainter p(this);
    m_session->paint(p, m_screen, ev->rect());
    // 选区手柄两块屏都画，避免跨屏时另一半手柄消失
    m_session->paintSelectionHandles(p, m_screen);
    if (!m_active)
        return;
    QPainter q(this);
    q.translate(-m_session->screenRect(m_screen).topLeft());
    if (!m_session->hasResult() && m_session->mode() == CaptureSession::Snip
        && m_session->hasSelection() && !m_session->processing()) {
        drawToolbar(q, true);
        drawToolbar(q, false);
    }
    m_session->paintHandles(p, m_screen);
    if (m_session->pickerActive())
        drawPicker(q);
    if (m_session->hasResult())
        drawResultHint(q);
    if (m_session->processing()) {
        const QRect sel = m_session->selection();
        if (!sel.isEmpty()) {
            const QString label = m_session->mode() == CaptureSession::Translate
                                      ? QStringLiteral("正在翻译…")
                                      : QStringLiteral("正在识别…");
            q.save();
            q.setRenderHint(QPainter::Antialiasing, true);
            const QFont f = Theme::uiFont(13, QFont::DemiBold);
            const int textW = QFontMetrics(f).horizontalAdvance(label);
            const int pillW = qMax(140, textW + 66);
            const QRectF pill(sel.center().x() - pillW / 2.0, sel.center().y() - 19.0, pillW, 38);
            q.setPen(Qt::NoPen);
            q.setBrush(QColor(0, 0, 0, 86));
            q.drawRoundedRect(pill.translated(0, 3).adjusted(-1, -1, 1, 1), 20, 20);
            q.setBrush(QColor(23, 27, 39, 246));
            q.setPen(QPen(QColor(107, 160, 255, 110), 1));
            q.drawRoundedRect(pill, 19, 19);
            const QPointF dot(pill.left() + 23, pill.center().y());
            q.setPen(QPen(QColor(76, 141, 255, 95), 3, Qt::SolidLine, Qt::RoundCap));
            q.drawArc(QRectF(dot.x() - 7, dot.y() - 7, 14, 14), 35 * 16, 270 * 16);
            q.setPen(QPen(QColor(160, 196, 255), 3, Qt::SolidLine, Qt::RoundCap));
            q.drawArc(QRectF(dot.x() - 7, dot.y() - 7, 14, 14), 35 * 16, 80 * 16);
            q.setFont(f);
            q.setPen(Theme::text());
            q.drawText(pill.adjusted(38, 0, -8, 0), Qt::AlignCenter, label);
            q.restore();
        }
    }
    const qint64 ms = timer.elapsed();
    static int count = 0;
    if (ms >= 8 || (++count % 120) == 0)
        qInfo() << "paint" << ms << "ms dirty" << ev->rect().size()
                << "sel" << m_session->selection().size();
}

void OverlayView::mousePressEvent(QMouseEvent* e) {
    qInfo() << "View mouse" << e->button() << toGlobal(e->position().toPoint());
    if (!m_active) {
        emit activated(this);
        setActive(true);
    }
    const QPoint g = toGlobal(e->position().toPoint());

    if (e->button() == Qt::RightButton) {
        if (m_session->pickerActive()) {
            m_session->setPicker(false);
            return;
        }
        QMenu menu(this);
        if (m_session->hasResult()) {
            menu.addAction(QStringLiteral("复制结果"), this, [this]() {
                QApplication::clipboard()->setText(m_session->resultText());
            });
            menu.addSeparator();
            menu.addAction(QStringLiteral("关闭"), this, [this]() { emit cancelRequested(); });
        } else if (m_session->hasSelection()) {
            menu.addAction(QStringLiteral("复制"), this, [this]() {
                QApplication::clipboard()->setImage(m_session->currentResult());
            });
            menu.addAction(QStringLiteral("保存"), this, [this]() { m_session->requestAction(0); });
            menu.addAction(QStringLiteral("贴图"), this, [this]() { m_session->requestAction(2); });
            menu.addAction(QStringLiteral("翻译"), this, [this]() { m_session->requestAction(3); });
            menu.addAction(QStringLiteral("文字提取"), this, [this]() { m_session->requestAction(4); });
            menu.addSeparator();
            menu.addAction(QStringLiteral("撤销"), this, [this]() { m_session->undo(); });
            menu.addAction(QStringLiteral("关闭"), this, [this]() { emit cancelRequested(); });
        } else {
            menu.addAction(QStringLiteral("关闭"), this, [this]() { emit cancelRequested(); });
        }
        menu.exec(e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;

    const bool bars = toolbarShown();
    const int tIdx = bars ? toolbarHit(e->position().toPoint(), true) : -1;
    if (tIdx >= 0) {
        m_pressedToolIdx = tIdx;
        update(toolbarRect(true).translated(-m_session->screenRect(m_screen).topLeft()));
        return;
    }
    const int aIdx = bars ? toolbarHit(e->position().toPoint(), false) : -1;
    if (aIdx >= 0) {
        m_pressedActionIdx = aIdx;
        update(toolbarRect(false).translated(-m_session->screenRect(m_screen).topLeft()));
        return;
    }
    if (m_session->pickerActive()) {
        m_session->copyColorAt(g);
        m_session->setPicker(false);
        return;
    }
    if (m_session->hasResult())
        return;

    // 正在输入文字时点到画布：先提交文字，然后这一次点击照常生效，
    // 不必再点第二下才能开始画下一笔/拖手柄。
    if (m_session->editingText())
        m_session->commitEditingText();

    const int h = m_session->handleAt(g);
    if (h == CaptureSession::Check) {
        m_session->commitSelected();
        return;
    }
    if (h == CaptureSession::Delete) {
        m_session->deleteSelected();
        return;
    }
    if (h == CaptureSession::Rotate) {
        m_session->beginRotate(g);
        m_rotating = true;
        return;
    }
    if (h != CaptureSession::NoHandle) {
        m_handle = h;
        m_session->beginAnnotationResize(h);
        m_resizing = true;
        return;
    }
    // 选区边框手柄：整体缩放选区
    if (m_session->hasSelection()) {
        const int sh = m_session->selectionHandleAt(g);
        if (sh != CaptureSession::NoHandle) {
            m_session->beginSelectionResize(sh, g);
            m_selResizing = true;
            m_selHandle = sh;
            return;
        }
    }
    if (!m_session->hasSelection()) {
        m_session->beginSelection(g);
        return;
    }

    // 移动工具：拖选区内整体平移，不画标注
    if (m_session->tool() == CaptureSession::Move) {
        if (m_session->selection().contains(g)) {
            m_session->beginSelectionMove(g);
            m_selMoving = true;
        } else {
            m_session->beginSelection(g);
        }
        return;
    }

    const int ann = m_session->annotationAt(g);
    if (ann >= 0) {
        m_session->selectAnn(ann);
        m_moving = true;
        m_lastGlobal = g;
        return;
    }
    if (m_session->selection().contains(g)) {
        if (m_session->tool() == CaptureSession::Text)
            m_session->beginText(g);
        else
            m_session->beginAnnotation(g);
        return;
    }
    m_session->beginSelection(g);
}

void OverlayView::mouseMoveEvent(QMouseEvent* e) {
    const QPoint g = toGlobal(e->position().toPoint());
    const bool dragging = m_session->selecting() || m_session->drawing() || m_moving ||
                          m_resizing || m_rotating || m_selMoving || m_selResizing;
    if (!dragging) {
        updateHover(e->position().toPoint());
        updateCursorAt(g);
    }
    if (m_session->pickerActive()) {
        m_session->setPickerPos(g);
        return;
    }
    if (m_session->selecting()) {
        m_session->updateSelection(g);
        return;
    }
    if (m_moving) {
        const QPoint delta = g - m_lastGlobal;
        m_session->moveSelected(g, delta);
        m_lastGlobal = g;
        return;
    }
    if (m_resizing) {
        m_session->resizeSelected(m_handle, g);
        return;
    }
    if (m_rotating) {
        m_session->updateRotate(g);
        return;
    }
    if (m_selMoving) {
        m_session->updateSelectionMove(g);
        return;
    }
    if (m_selResizing) {
        m_session->updateSelectionResize(g);
        return;
    }
    if (m_session->drawing())
        m_session->updateAnnotation(g);
}

void OverlayView::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton)
        return;
    const QPoint local = e->position().toPoint();
    const QRect scr = m_session->screenRect(m_screen);
    if (m_pressedToolIdx >= 0) {
        const int pressed = m_pressedToolIdx;
        m_pressedToolIdx = -1;
        if (m_session->hasSelection())
            update(toolbarRect(true).translated(-scr.topLeft()));
        if (toolbarHit(local, true) == pressed) {
            toolbarClick(pressed, true);
            return;
        }
    }
    if (m_pressedActionIdx >= 0) {
        const int pressed = m_pressedActionIdx;
        m_pressedActionIdx = -1;
        if (m_session->hasSelection())
            update(toolbarRect(false).translated(-scr.topLeft()));
        if (toolbarHit(local, false) == pressed) {
            toolbarClick(pressed, false);
            return;
        }
    }
    if (m_session->selecting()) {
        m_session->endSelection();
    } else if (m_session->drawing()) {
        m_session->finishAnnotation();
    }
    m_moving = false;
    m_resizing = false;
    m_rotating = false;
    m_selMoving = false;
    m_selResizing = false;
    updateCursorAt(toGlobal(local));
}

void OverlayView::keyPressEvent(QKeyEvent* e) {
    qInfo() << "View key" << e->key();
    if (e->key() == Qt::Key_Escape) {
        if (m_session->pickerActive()) {
            m_session->setPicker(false);
            return;
        }
        if (m_session->editingText()) {
            m_session->cancelEditingText();
            return;
        }
        emit cancelRequested();
        return;
    }
    if (!m_session->editingText() && !m_session->hasResult() && m_session->hasSelection()) {
        int step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        QPoint d;
        if (e->key() == Qt::Key_Left) d = QPoint(-step, 0);
        else if (e->key() == Qt::Key_Right) d = QPoint(step, 0);
        else if (e->key() == Qt::Key_Up) d = QPoint(0, -step);
        else if (e->key() == Qt::Key_Down) d = QPoint(0, step);
        if (!d.isNull()) {
            m_session->nudgeSelection(d);
            return;
        }
    }
    if (e->key() == Qt::Key_Z && (e->modifiers() & Qt::ControlModifier)) {
        m_session->undo();
        return;
    }
    if (e->key() == Qt::Key_C && (e->modifiers() & Qt::ControlModifier)) {
        if (m_session->hasResult()) {
            QApplication::clipboard()->setText(m_session->resultText());
        } else if (m_session->hasSelection()) {
            QApplication::clipboard()->setImage(m_session->currentResult());
        }
        return;
    }
    if (e->key() == Qt::Key_C && !(e->modifiers() & Qt::ControlModifier)) {
        if (m_session->mode() == CaptureSession::Snip)
            m_session->setPicker(!m_session->pickerActive());
        return;
    }
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        && !m_session->editingText()) {
        if (m_session->hasSelection())
            m_session->requestAction(0);
        return;
    }
    if (e->key() == Qt::Key_F2) {
        if (m_session->hasSelection())
            m_session->requestAction(2);
        return;
    }
    QWidget::keyPressEvent(e);
}

bool OverlayView::eventFilter(QObject* o, QEvent* e) {
    if (o == m_editor && e->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(e);
        if (ke->key() == Qt::Key_Escape) {
            m_session->cancelEditingText();
            return true;
        }
        if ((ke->key() == Qt::Key_B || ke->key() == Qt::Key_I) &&
            (ke->modifiers() & Qt::ControlModifier)) {
            if (ke->key() == Qt::Key_B)
                m_session->toggleTextBold();
            else
                m_session->toggleTextItalic();
            return true;
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && (ke->modifiers() & Qt::ControlModifier)) {
            m_session->commitEditingText();
            return true;
        }
    }
    if (o == m_editor && e->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(e);
        const int d = we->angleDelta().y();
        if (d != 0) {
            m_session->scaleSelected(d > 0 ? 1.05 : 0.95);
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void OverlayView::wheelEvent(QWheelEvent* e) {
    const int d = e->angleDelta().y();
    if (d == 0) {
        QWidget::wheelEvent(e);
        return;
    }
    if (m_session->editingText() || m_session->selectedAnn()) {
        m_session->scaleSelected(d > 0 ? 1.05 : 0.95);
        e->accept();
        return;
    }
    QWidget::wheelEvent(e);
}

void OverlayView::syncEditor() {
    if (!m_active || !m_session->editingText() || m_session->editingIndex() < 0) {
        destroyEditor();
        return;
    }
    const QRect g = m_session->editingRect();
    const QRect scr = m_session->screenRect(m_screen);
    if (!g.intersects(scr)) {
        destroyEditor();
        return;
    }
    if (!m_editor) {
        m_editor = new QTextEdit(this);
        m_editor->setLineWrapMode(QTextEdit::WidgetWidth);
        m_editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_editor->setFrameShape(QFrame::NoFrame);
        m_editor->installEventFilter(this);
        connect(m_editor, &QTextEdit::textChanged, this, [this]() {
            if (m_editor && m_session->editingText())
                m_session->setEditingText(m_editor->toPlainText());
        });
    }
    const CaptureSession::Ann* ann = m_session->selectedAnn();
    QFont f;
    f.setPixelSize(ann ? qMax(10, qRound(ann->width)) : 18);
    if (ann) {
        f.setBold(ann->bold);
        f.setItalic(ann->italic);
    }
    m_editor->setFont(f);
    const QColor c = ann ? ann->color : QColor(255, 93, 108);
    m_editor->setStyleSheet(QString("QTextEdit { background: rgba(0,0,0,0); border: 1px dashed rgba(0,190,255,180); color: %1; }")
                                .arg(c.name(QColor::HexRgb)));
    QRect local = g.translated(-scr.topLeft()).adjusted(6, 6, -6, -6);
    if (local.width() < 60) local.setWidth(60);
    if (local.height() < 32) local.setHeight(32);
    m_editor->setGeometry(local);
    const QString annText = ann ? ann->text : QString();
    if (m_editor->toPlainText() != annText) {
        const bool blocked = m_editor->blockSignals(true);
        m_editor->setPlainText(annText);
        m_editor->blockSignals(blocked);
        QTextCursor cur = m_editor->textCursor();
        cur.movePosition(QTextCursor::End);
        m_editor->setTextCursor(cur);
    }
    m_editor->show();
    m_editor->setFocus();
}

void OverlayView::commitEditor() {
    if (m_session->editingText())
        m_session->commitEditingText();
    destroyEditor();
}

void OverlayView::destroyEditor() {
    if (!m_editor)
        return;
    m_editor->removeEventFilter(this);
    m_editor->hide();
    m_editor->deleteLater();
    m_editor = nullptr;
}

void OverlayView::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    setFocus();
}
