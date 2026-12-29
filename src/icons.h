#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>

class QPainter;
class QRectF;

// 纯 QPainter 绘制的矢量图标库：无外部图片依赖，在高 DPI 下保持清晰。
namespace Icons {
enum class Id {
    Move, Rect, Ellipse, Arrow, Pen, Mosaic, Text, Picker,
    Minus, Plus, Expand, Collapse,
    Save, Copy, Pin, Translate, Ocr, Undo,
    Check, Rotate, Trash, Close, Search, Star, StarFilled, ChevronDown,
    Eye, EyeOff, Refresh, Settings, Keyboard, Clipboard, Video, Info, Folder
};

void draw(QPainter& p, Id id, const QRectF& rect, const QColor& color, qreal stroke = 1.7);
QPixmap pixmap(Id id, int size, const QColor& color, qreal dpr = 1.0);
QIcon icon(Id id, const QColor& color, int size = 20);

// 蓝色渐变圆角底座 + 取景框/快门，用于窗口、托盘和 exe 图标。
QPixmap appLogo(int size);
QIcon appIcon();
}
