#include "theme.h"

QFont Theme::uiFont(int pixelSize, int weight)
{
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(pixelSize);
    f.setWeight(QFont::Weight(weight));
    return f;
}

QString Theme::appStyleSheet()
{
    return QStringLiteral(R"QSS(
QMenu {
    background-color: #1B1F2B;
    color: #EEF1F8;
    border: 1px solid #2D3445;
    padding: 6px;
}
QMenu::item {
    padding: 7px 28px 7px 12px;
    margin: 1px 4px;
    border-radius: 6px;
    background: transparent;
}
QMenu::item:selected {
    background-color: #263550;
    color: #FFFFFF;
}
QMenu::item:disabled { color: #758096; }
QMenu::separator {
    height: 1px;
    background: #2D3445;
    margin: 5px 8px;
}
QMenu::icon { padding-left: 8px; }
QToolTip {
    background-color: #232837;
    color: #F1F4FA;
    border: 1px solid #3D475F;
    padding: 5px 9px;
    font-size: 12px;
}
QScrollBar:vertical {
    background: transparent;
    width: 11px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: #3C455A;
    min-height: 30px;
    border-radius: 4px;
    margin: 0 2px;
}
QScrollBar::handle:vertical:hover { background: #51607E; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal {
    background: transparent;
    height: 11px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: #3C455A;
    min-width: 30px;
    border-radius: 4px;
    margin: 2px 0;
}
QScrollBar::handle:horizontal:hover { background: #51607E; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
)QSS");
}

QString Theme::settingsStyleSheet()
{
    return QStringLiteral(R"QSS(
QDialog#settingsDialog { background: #0F1118; }
QWidget#settingsSidebar {
    background: #0B0D13;
    border-right: 1px solid #202534;
}
QLabel#brandTitle { color: #F5F7FB; font-size: 17px; font-weight: 700; }
QLabel#brandSub { color: #768198; font-size: 11px; }
QLabel#sidebarFoot { color: #566075; font-size: 11px; line-height: 150%; }
QListWidget#settingsNav {
    background: transparent;
    border: none;
    outline: none;
    color: #AAB3C7;
    font-size: 13px;
}
QListWidget#settingsNav::item {
    height: 42px;
    padding-left: 12px;
    margin: 2px 0;
    border-radius: 9px;
    border: 1px solid transparent;
}
QListWidget#settingsNav::item:hover { background: #171B27; color: #E8EDF7; }
QListWidget#settingsNav::item:selected {
    background: #1B2C4A;
    color: #A9C8FF;
    border: 1px solid #29446F;
    font-weight: 600;
}
QWidget#settingsMain { background: #0F1118; }
QScrollArea#settingsScroll { background: transparent; border: none; }
QScrollArea#settingsScroll > QWidget > QWidget { background: transparent; }
QLabel#settingsPageTitle { color: #F4F6FB; font-size: 21px; font-weight: 700; }
QLabel#settingsPageSub { color: #7F899F; font-size: 12px; }
QLabel#settingsFooterHint { color: #7F899F; font-size: 12px; }
QFrame#settingsCard {
    background: #171A24;
    border: 1px solid #242A39;
    border-radius: 12px;
}
QLabel[role="cardTitle"] { color: #E9EDF6; font-size: 14px; font-weight: 600; }
QLabel[role="fieldLabel"] { color: #D3DAE9; font-size: 13px; }
QLabel[role="hint"] { color: #7F899F; font-size: 12px; }
QDialog#settingsDialog QLineEdit,
QDialog#settingsDialog QComboBox {
    background: #10131B;
    color: #EEF1F8;
    border: 1px solid #2C3446;
    border-radius: 8px;
    padding: 0 11px;
    min-height: 36px;
    selection-background-color: #315DAA;
    selection-color: #FFFFFF;
    font-size: 13px;
}
QDialog#settingsDialog QLineEdit:hover,
QDialog#settingsDialog QComboBox:hover { border-color: #3B4760; }
QDialog#settingsDialog QLineEdit:focus,
QDialog#settingsDialog QComboBox:focus {
    border: 1px solid #4C8DFF;
    background: #111621;
}
QDialog#settingsDialog QComboBox { padding-right: 30px; }
QDialog#settingsDialog QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 30px;
    border: none;
    background: transparent;
}
QDialog#settingsDialog QComboBox::down-arrow { image: none; width: 0; height: 0; }
QDialog#settingsDialog QComboBox QAbstractItemView {
    background: #1B1F2C;
    color: #EEF1F8;
    border: 1px solid #30384B;
    border-radius: 8px;
    padding: 4px;
    outline: none;
    selection-background-color: #263B60;
    selection-color: #FFFFFF;
}
QDialog#settingsDialog QSpinBox,
QDialog#settingsDialog QDoubleSpinBox {
    background: #10131B;
    color: #EEF1F8;
    border: 1px solid #2C3446;
    border-radius: 8px;
    padding: 0 11px;
    min-height: 36px;
    font-size: 13px;
    selection-background-color: #315DAA;
}
QDialog#settingsDialog QSpinBox:hover,
QDialog#settingsDialog QDoubleSpinBox:hover { border-color: #3B4760; }
QDialog#settingsDialog QSpinBox:focus,
QDialog#settingsDialog QDoubleSpinBox:focus { border-color: #4C8DFF; }
QDialog#settingsDialog QPushButton {
    background: #202536;
    color: #E7ECF6;
    border: 1px solid #333C52;
    border-radius: 8px;
    min-height: 36px;
    padding: 0 16px;
    font-size: 13px;
}
QDialog#settingsDialog QPushButton:hover { background: #2A3146; border-color: #465572; }
QDialog#settingsDialog QPushButton:pressed { background: #1B2030; }
QDialog#settingsDialog QPushButton[variant="primary"] {
    background: #4C8DFF;
    color: #FFFFFF;
    border: 1px solid #6BA0FF;
    font-weight: 600;
    min-width: 96px;
}
QDialog#settingsDialog QPushButton[variant="primary"]:hover { background: #639BFF; }
QDialog#settingsDialog QPushButton[variant="primary"]:pressed { background: #3D79E6; }
QDialog#settingsDialog QPushButton[variant="ghost"] {
    background: transparent;
    color: #9DBEFF;
    border: 1px solid transparent;
    padding: 0 10px;
}
QDialog#settingsDialog QPushButton[variant="ghost"]:hover { background: #18243A; border-color: #29446F; }
QDialog#settingsDialog QPushButton[variant="icon"] {
    min-width: 36px;
    max-width: 36px;
    min-height: 36px;
    max-height: 36px;
    padding: 0;
    background: #1A1F2C;
}
QDialog#settingsDialog QPushButton[variant="icon"]:hover { background: #273047; }
QLabel#keyBadge {
    background: #121622;
    color: #9DBEFF;
    border: 1px solid #2B3C5A;
    border-radius: 8px;
    padding: 0 11px;
    min-height: 36px;
}
)QSS");
}

QString Theme::clipboardStyleSheet()
{
    return QStringLiteral(R"QSS(
QDialog#clipboardWindow { background: #11141D; }
QLabel#clipTitle { color: #F4F6FB; font-size: 19px; font-weight: 700; }
QLabel#clipSub { color: #7F899F; font-size: 12px; }
QTabBar#clipTabs { background: #181C27; border-radius: 10px; padding: 3px; }
QTabBar#clipTabs::tab {
    background: transparent;
    color: #929DB4;
    padding: 6px 18px;
    margin: 0;
    border: none;
    border-radius: 7px;
    font-size: 12px;
}
QTabBar#clipTabs::tab:hover { color: #DCE5F7; }
QTabBar#clipTabs::tab:selected { background: #263A5D; color: #C7DCFF; font-weight: 600; }
QLineEdit#clipSearch {
    background: #191D29;
    color: #EDF1F8;
    border: 1px solid #293044;
    border-radius: 10px;
    padding: 0 12px 0 6px;
    min-height: 38px;
    font-size: 13px;
    selection-background-color: #315DAA;
}
QLineEdit#clipSearch:hover { border-color: #36425C; }
QLineEdit#clipSearch:focus { border-color: #4C8DFF; background: #171D2B; }
QLabel#clipStatus {
    color: #9FB0CC;
    background: #181E2C;
    border: 1px solid #273249;
    border-radius: 11px;
    padding: 4px 10px;
    font-size: 11px;
}
QListWidget#clipList {
    background: #151924;
    border: 1px solid #22293A;
    border-radius: 12px;
    outline: none;
    padding: 4px;
}
QListWidget#clipList::item { border: none; background: transparent; }
QDialog#clipboardWindow QPushButton {
    background: #1D2230;
    color: #DCE3F1;
    border: 1px solid #2E374C;
    border-radius: 8px;
    min-height: 34px;
    padding: 0 13px;
    font-size: 12px;
}
QDialog#clipboardWindow QPushButton:hover { background: #283149; border-color: #435370; color: #FFFFFF; }
QDialog#clipboardWindow QPushButton:pressed { background: #1A2030; }
QDialog#clipboardWindow QPushButton:disabled {
    background: #181C27;
    color: #596377;
    border-color: #232A3A;
}
QDialog#clipboardWindow QPushButton[variant="primary"] {
    background: #3E7BE8;
    color: #FFFFFF;
    border-color: #6299FF;
    font-weight: 600;
}
QDialog#clipboardWindow QPushButton[variant="primary"]:hover { background: #5591FF; }
QDialog#clipboardWindow QPushButton[variant="danger"] { color: #FF9A9A; }
QDialog#clipboardWindow QPushButton[variant="ghost"] {
    background: transparent;
    border-color: transparent;
    color: #9CA9C1;
}
QDialog#clipboardWindow QPushButton[variant="ghost"]:hover { background: #1D2537; color: #FFFFFF; }
QLabel#clipHint { color: #68758E; font-size: 11px; }
)QSS");
}
