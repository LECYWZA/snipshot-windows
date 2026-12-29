#pragma once

#include <QColor>
#include <QFont>
#include <QString>

// SnipShot 统一视觉规范：深色专业工具风，所有界面共用同一套色板与字体。
namespace Theme {
inline QColor bgDeep()       { return QColor(14, 16, 23); }
inline QColor bg()           { return QColor(18, 20, 28); }
inline QColor surface()      { return QColor(25, 28, 38); }
inline QColor surfaceRaised(){ return QColor(31, 35, 48); }
inline QColor surfaceHover() { return QColor(39, 45, 61); }
inline QColor border()       { return QColor(45, 52, 69); }
inline QColor borderSoft()   { return QColor(35, 40, 54); }
inline QColor text()         { return QColor(238, 241, 248); }
inline QColor textSecondary(){ return QColor(174, 183, 203); }
inline QColor textMuted()    { return QColor(128, 138, 160); }
inline QColor accent()       { return QColor(76, 141, 255); }
inline QColor accentHover()  { return QColor(107, 160, 255); }
inline QColor accentText()   { return QColor(143, 181, 255); }
inline QColor success()      { return QColor(61, 214, 140); }
inline QColor danger()       { return QColor(255, 107, 107); }
inline QColor warning()      { return QColor(246, 184, 90); }

QFont uiFont(int pixelSize, int weight = QFont::Normal);
QString appStyleSheet();
QString settingsStyleSheet();
QString clipboardStyleSheet();
}
