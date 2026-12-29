#include "settingsdialog.h"
#include "hotkeys.h"
#include "theme.h"
#include "icons.h"

#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QMenu>
#include <QScrollArea>
#include <QTabWidget>
#include <QWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QToolTip>
#include <QStringList>
#include <QDir>
#include <QFileInfo>
#include <QListWidget>
#include <QStackedWidget>
#include <QFrame>
#include <QPainter>
#include <QAction>
#include <QStyleOptionButton>
#include <functional>

namespace {

// 自绘开关，保持 QCheckBox 的 isChecked/toggled 行为，只替换为深色主题外观。
class SwitchButton : public QCheckBox {
public:
    explicit SwitchButton(QWidget* parent = nullptr) : QCheckBox(parent) {
        setFixedSize(42, 24);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover, true);
    }
    QSize sizeHint() const override { return QSize(42, 24); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF track(1.0, 1.0, width() - 2.0, height() - 2.0);
        QColor bg = isChecked() ? Theme::accent() : QColor(47, 55, 73);
        if (!isEnabled())
            bg = bg.darker(140);
        else if (underMouse())
            bg = isChecked() ? Theme::accentHover() : QColor(60, 70, 92);
        p.setPen(QPen(isChecked() ? QColor(126, 175, 255, 190) : QColor(255, 255, 255, 26), 1));
        p.setBrush(bg);
        p.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
        const qreal knob = height() - 8.0;
        const qreal x = isChecked() ? width() - knob - 4.0 : 4.0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 45));
        p.drawEllipse(QRectF(x, 5.2, knob, knob));
        p.setBrush(QColor(248, 250, 255));
        p.drawEllipse(QRectF(x, 4.0, knob, knob));
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(143, 181, 255, 170), 1));
            p.drawRoundedRect(track.adjusted(-0.2, -0.2, 0.2, 0.2), track.height() / 2.0, track.height() / 2.0);
        }
    }
};

class StyledComboBox : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void paintEvent(QPaintEvent* e) override {
        QComboBox::paintEvent(e);
        QPainter p(this);
        Icons::draw(p, Icons::Id::ChevronDown,
                    QRectF(width() - 27.0, height() / 2.0 - 7.0, 14, 14),
                    Theme::textMuted(), 1.8);
    }
};

} // namespace

HotkeyEdit::HotkeyEdit(QWidget* parent) : QLineEdit(parent) {
    setReadOnly(true);
    setPlaceholderText(QStringLiteral("点击后按下快捷键"));
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("点击后直接按键盘组合（如 Ctrl+Alt+S）；Backspace 清除，Esc 取消"));
}

void HotkeyEdit::setBinding(const QString& text) {
    m_binding = text;
    setText(text.isEmpty() ? QStringLiteral("未设置") : text);
}

void HotkeyEdit::startCapture() {
    m_old = m_binding;
    m_capturing = true;
    setText(QStringLiteral("请按下快捷键…"));
    setFocus();
    selectAll();
}

void HotkeyEdit::focusInEvent(QFocusEvent* e) {
    QLineEdit::focusInEvent(e);
    if (!m_capturing)
        startCapture();
}

void HotkeyEdit::focusOutEvent(QFocusEvent* e) {
    QLineEdit::focusOutEvent(e);
    // 点到别的输入框时把“请按下快捷键…”恢复成原绑定，避免多个框同时停在录入提示。
    if (m_capturing)
        stopCapture(true);
}

void HotkeyEdit::mousePressEvent(QMouseEvent* e) {
    if (!m_capturing) {
        startCapture();
        e->accept();
        return;
    }
    QLineEdit::mousePressEvent(e);
}

QString HotkeyEdit::keyName(int key, const QString& text) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QString(QChar(key));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return QString(QChar(key));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return QStringLiteral("F") + QString::number(key - Qt::Key_F1 + 1);
    switch (key) {
    case Qt::Key_Print: return QStringLiteral("PrintScreen");
    case Qt::Key_Insert: return QStringLiteral("Insert");
    case Qt::Key_Delete: return QStringLiteral("Delete");
    case Qt::Key_Home: return QStringLiteral("Home");
    case Qt::Key_End: return QStringLiteral("End");
    case Qt::Key_PageUp: return QStringLiteral("PageUp");
    case Qt::Key_PageDown: return QStringLiteral("PageDown");
    case Qt::Key_Space: return QStringLiteral("Space");
    case Qt::Key_Tab: return QStringLiteral("Tab");
    case Qt::Key_Return:
    case Qt::Key_Enter: return QStringLiteral("Enter");
    case Qt::Key_Backspace: return QStringLiteral("Backspace");
    case Qt::Key_Left: return QStringLiteral("Left");
    case Qt::Key_Right: return QStringLiteral("Right");
    case Qt::Key_Up: return QStringLiteral("Up");
    case Qt::Key_Down: return QStringLiteral("Down");
    case Qt::Key_Minus: return QStringLiteral("-");
    case Qt::Key_Equal: return QStringLiteral("=");
    case Qt::Key_BracketLeft: return QStringLiteral("[");
    case Qt::Key_BracketRight: return QStringLiteral("]");
    case Qt::Key_Backslash: return QStringLiteral("\\");
    case Qt::Key_Semicolon: return QStringLiteral(";");
    case Qt::Key_Apostrophe: return QStringLiteral("'");
    case Qt::Key_Comma: return QStringLiteral(",");
    case Qt::Key_Period: return QStringLiteral(".");
    case Qt::Key_Slash: return QStringLiteral("/");
    case Qt::Key_QuoteLeft: return QStringLiteral("`");
    case Qt::Key_Plus: return QStringLiteral("Plus");
    default: break;
    }
    if (!text.isEmpty() && text.at(0).isPrint())
        return text.left(1).toUpper();
    return QString();
}

void HotkeyEdit::keyPressEvent(QKeyEvent* e) {
    if (!m_capturing) {
        QLineEdit::keyPressEvent(e);
        return;
    }
    const int key = e->key();
    const Qt::KeyboardModifiers m = e->modifiers();
    if (key == Qt::Key_Escape && m == Qt::NoModifier) {
        stopCapture(true);
        return;
    }
    if ((key == Qt::Key_Backspace || key == Qt::Key_Delete) &&
        (m & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier)) == 0) {
        m_binding.clear();
        m_capturing = false;
        setText(QStringLiteral("未设置"));
        clearFocus();
        emit captured(QString());
        return;
    }
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt ||
        key == Qt::Key_Meta)
        return;   // 等真正的键

    const QString base = keyName(key, e->text());
    if (base.isEmpty())
        return;

    QStringList mods;
    if (m & Qt::ControlModifier)
        mods << QStringLiteral("Ctrl");
    if (m & Qt::AltModifier)
        mods << QStringLiteral("Alt");
    if (m & Qt::ShiftModifier)
        mods << QStringLiteral("Shift");
    if (m & Qt::MetaModifier)
        mods << QStringLiteral("Win");

    const bool printable = base.length() == 1 && base.at(0).isLetterOrNumber();
    if (mods.isEmpty() && printable) {
        QToolTip::showText(mapToGlobal(QPoint(0, height())),
                           QStringLiteral("字母/数字需要搭配 Ctrl/Alt/Shift/Win"), this);
        return;   // 继续等待
    }

    const QString binding = mods.isEmpty() ? base : (mods.join('+') + '+' + base);
    m_binding = binding;
    m_capturing = false;
    setText(binding);
    clearFocus();
    emit captured(binding);
}

void HotkeyEdit::stopCapture(bool restore) {
    m_capturing = false;
    if (restore)
        m_binding = m_old;
    setText(m_binding.isEmpty() ? QStringLiteral("未设置") : m_binding);
    clearFocus();
}

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(QStringLiteral("SnipShot 设置"));
    const Settings st = Settings::load();

    auto makeLabel = [](const QString& text, const char* role) {
        auto* label = new QLabel(text);
        label->setProperty("role", role);
        label->setWordWrap(true);
        return label;
    };
    auto makeCard = [&](const QString& title, const QString& desc, QVBoxLayout** bodyOut) {
        auto* card = new QFrame;
        card->setObjectName(QStringLiteral("settingsCard"));
        auto* body = new QVBoxLayout(card);
        body->setContentsMargins(22, 19, 22, 21);
        body->setSpacing(8);
        if (!title.isEmpty())
            body->addWidget(makeLabel(title, "cardTitle"));
        if (!desc.isEmpty()) {
            body->addWidget(makeLabel(desc, "hint"));
            body->addSpacing(3);
        }
        *bodyOut = body;
        return card;
    };
    auto addField = [&](QVBoxLayout* body, const QString& label, QWidget* field,
                        const QString& hint = QString()) {
        auto* group = new QVBoxLayout;
        group->setContentsMargins(0, 0, 0, 0);
        group->setSpacing(6);
        group->addWidget(makeLabel(label, "fieldLabel"));
        group->addWidget(field);
        if (!hint.isEmpty())
            group->addWidget(makeLabel(hint, "hint"));
        body->addLayout(group);
    };
    auto addToggle = [&](QVBoxLayout* body, const QString& title, const QString& desc,
                         QCheckBox** target, bool checked) {
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 2, 0, 2);
        h->setSpacing(14);
        auto* texts = new QVBoxLayout;
        texts->setContentsMargins(0, 0, 0, 0);
        texts->setSpacing(2);
        texts->addWidget(makeLabel(title, "fieldLabel"));
        if (!desc.isEmpty())
            texts->addWidget(makeLabel(desc, "hint"));
        h->addLayout(texts, 1);
        auto* sw = new SwitchButton;
        sw->setChecked(checked);
        sw->setToolTip(title);
        h->addWidget(sw, 0, Qt::AlignVCenter);
        *target = sw;
        body->addWidget(row);
    };
    auto iconButton = [&](Icons::Id iconId, const QString& tip, const std::function<void()>& fn) {
        auto* btn = new QPushButton;
        btn->setProperty("variant", "icon");
        btn->setIcon(Icons::icon(iconId, Theme::accentText(), 18));
        btn->setIconSize(QSize(18, 18));
        btn->setToolTip(tip);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, fn);
        return btn;
    };

    struct NavDef { QString name; Icons::Id icon; QString subtitle; };
    const QList<NavDef> navDefs{
        {QStringLiteral("常规与保存"), Icons::Id::Settings, QStringLiteral("设置截图保存位置、贴图与启动行为")},
        {QStringLiteral("AI 服务"), Icons::Id::Translate, QStringLiteral("连接 OpenAI 兼容视觉模型，用于截屏翻译")},
        {QStringLiteral("快捷键"), Icons::Id::Keyboard, QStringLiteral("为常用操作设置全局快捷键")},
        {QStringLiteral("剪贴板"), Icons::Id::Clipboard, QStringLiteral("管理后台剪贴板历史的记录范围")},
        {QStringLiteral("录屏"), Icons::Id::Video, QStringLiteral("配置全桌面录制与输出参数")}
    };

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* sidebar = new QWidget;
    sidebar->setObjectName(QStringLiteral("settingsSidebar"));
    sidebar->setFixedWidth(214);
    auto* sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(18, 24, 18, 20);
    sideLay->setSpacing(0);
    auto* brandRow = new QHBoxLayout;
    brandRow->setSpacing(10);
    auto* brandLogo = new QLabel;
    brandLogo->setFixedSize(36, 36);
    brandLogo->setPixmap(Icons::appLogo(36));
    brandRow->addWidget(brandLogo);
    auto* brandTexts = new QVBoxLayout;
    brandTexts->setSpacing(1);
    auto* brandTitle = new QLabel(QStringLiteral("SnipShot"));
    brandTitle->setObjectName(QStringLiteral("brandTitle"));
    auto* brandSub = new QLabel(QStringLiteral("Windows 截图与标注"));
    brandSub->setObjectName(QStringLiteral("brandSub"));
    brandTexts->addWidget(brandTitle);
    brandTexts->addWidget(brandSub);
    brandRow->addLayout(brandTexts, 1);
    sideLay->addLayout(brandRow);
    sideLay->addSpacing(26);
    auto* nav = new QListWidget;
    nav->setObjectName(QStringLiteral("settingsNav"));
    nav->setFrameShape(QFrame::NoFrame);
    nav->setIconSize(QSize(18, 18));
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setSpacing(0);
    for (const NavDef& d : navDefs) {
        auto* item = new QListWidgetItem(nav);
        item->setText(d.name);
        item->setSizeHint(QSize(172, 44));
        item->setIcon(Icons::icon(d.icon, Theme::textSecondary(), 18));
    }
    sideLay->addWidget(nav);
    sideLay->addStretch();
    auto* sideFoot = new QLabel(QStringLiteral("本地优先 · 数据保存在本机\nWindows 桌面工具"));
    sideFoot->setObjectName(QStringLiteral("sidebarFoot"));
    sideLay->addWidget(sideFoot);
    root->addWidget(sidebar);

    auto* mainPane = new QWidget;
    mainPane->setObjectName(QStringLiteral("settingsMain"));
    auto* mainLay = new QVBoxLayout(mainPane);
    mainLay->setContentsMargins(34, 28, 34, 24);
    mainLay->setSpacing(0);
    auto* pageTitle = new QLabel(navDefs.first().name);
    pageTitle->setObjectName(QStringLiteral("settingsPageTitle"));
    auto* pageSub = new QLabel(navDefs.first().subtitle);
    pageSub->setObjectName(QStringLiteral("settingsPageSub"));
    mainLay->addWidget(pageTitle);
    mainLay->addSpacing(6);
    mainLay->addWidget(pageSub);
    mainLay->addSpacing(20);
    auto* stack = new QStackedWidget;
    stack->setObjectName(QStringLiteral("settingsStack"));
    mainLay->addWidget(stack, 1);

    // ---------- 常规与保存 ----------
    auto* generalPage = new QWidget;
    auto* generalLay = new QVBoxLayout(generalPage);
    generalLay->setContentsMargins(0, 0, 0, 0);
    generalLay->setSpacing(16);
    {
        QVBoxLayout* body = nullptr;
        QFrame* card = makeCard(QStringLiteral("截图与保存"),
                                QStringLiteral("设置截图文件的默认位置，以及贴图与开机启动的默认行为。"), &body);
        m_dir = new QLineEdit(st.saveDir);
        m_dir->setPlaceholderText(Settings::defaultSaveDir());
        auto* dirRow = new QWidget;
        auto* dirLay = new QHBoxLayout(dirRow);
        dirLay->setContentsMargins(0, 0, 0, 0);
        dirLay->setSpacing(8);
        dirLay->addWidget(m_dir, 1);
        dirLay->addWidget(iconButton(Icons::Id::Folder, QStringLiteral("选择截图保存目录"),
                                     [this]() { browseDir(); }));
        addField(body, QStringLiteral("截图保存目录"), dirRow,
                 QStringLiteral("自动保存的 PNG 会写入这里，文件名精确到毫秒。"));
        body->addSpacing(4);
        addToggle(body, QStringLiteral("新贴图默认显示边框"),
                  QStringLiteral("也可以在单个贴图的右键菜单中随时开关。"),
                  &m_pinBorder, st.pinBorder);
#ifdef Q_OS_WIN
        addToggle(body, QStringLiteral("开机自动启动（当前用户）"),
                  QStringLiteral("在 Windows 启动目录创建指向当前程序的快捷方式。"),
                  &m_autoStart, st.autoStart && Settings::autoStartPresent());
#endif
        generalLay->addWidget(card);
    }
    generalLay->addStretch();
    stack->addWidget(generalPage);

    // ---------- AI 服务 ----------
    auto* aiPage = new QWidget;
    auto* aiLay = new QVBoxLayout(aiPage);
    aiLay->setContentsMargins(0, 0, 0, 0);
    aiLay->setSpacing(16);
    {
        QVBoxLayout* body = nullptr;
        QFrame* card = makeCard(QStringLiteral("模型服务"),
                                QStringLiteral("支持任意 OpenAI 兼容的 chat/completions 接口。截屏翻译会把选区图片发送给该模型。"), &body);
        m_base = new QLineEdit(st.apiBase);
        m_base->setPlaceholderText(QStringLiteral("https://api.openai.com/v1"));
        addField(body, QStringLiteral("API 地址"), m_base,
                 QStringLiteral("填写到 /v1 即可，程序会自动拼接 /chat/completions。"));
        m_key = new QLineEdit(st.apiKey);
        m_key->setEchoMode(QLineEdit::Password);
        m_key->setPlaceholderText(QStringLiteral("sk-…（仅保存在本机）"));
        QAction* eye = m_key->addAction(Icons::icon(Icons::Id::Eye, Theme::textMuted(), 18),
                                        QLineEdit::TrailingPosition);
        eye->setToolTip(QStringLiteral("显示 / 隐藏 API Key"));
        connect(eye, &QAction::triggered, this, [this, eye]() {
            const bool hidden = m_key->echoMode() == QLineEdit::Password;
            m_key->setEchoMode(hidden ? QLineEdit::Normal : QLineEdit::Password);
            eye->setIcon(Icons::icon(hidden ? Icons::Id::EyeOff : Icons::Id::Eye,
                                     hidden ? Theme::accentText() : Theme::textMuted(), 18));
        });
        addField(body, QStringLiteral("API Key"), m_key,
                 QStringLiteral("密钥仅保存于本机注册表；使用 HTTP 地址时请注意内网链路安全。"));
        m_model = new QLineEdit(st.model);
        m_model->setPlaceholderText(QStringLiteral("例如 gpt-4o-mini 或支持图片输入的模型"));
        auto* modelRow = new QWidget;
        auto* modelLay = new QHBoxLayout(modelRow);
        modelLay->setContentsMargins(0, 0, 0, 0);
        modelLay->setSpacing(8);
        modelLay->addWidget(m_model, 1);
        auto* presetsBtn = new QPushButton;
        presetsBtn->setProperty("variant", "icon");
        presetsBtn->setIcon(Icons::icon(Icons::Id::ChevronDown, Theme::accentText(), 18));
        presetsBtn->setIconSize(QSize(18, 18));
        presetsBtn->setToolTip(QStringLiteral("选择常用视觉模型"));
        presetsBtn->setCursor(Qt::PointingHandCursor);
        connect(presetsBtn, &QPushButton::clicked, this, [this, presetsBtn]() {
            QMenu menu;
            const QStringList presets{
                QStringLiteral("GLM-5.3-Flash"),
                QStringLiteral("DeepSeek-V4.1-Flash"),
                QStringLiteral("deepseek-v4.1-flash-1214"),
                QStringLiteral("deepseek-v4.1-flash-1017"),
                QStringLiteral("Qwen3-VL-235B-A22B-Instruct"),
                QStringLiteral("Qwen3-VL-32B-Instruct"),
                QStringLiteral("tokenplan/qwen3.8-max"),
                QStringLiteral("tokenplan/qwen3.7-plus"),
                QStringLiteral("Qwen38-Flash-Next-FP8"),
                QStringLiteral("gpt-4o-mini")
            };
            for (const QString& name : presets) {
                QAction* a = menu.addAction(Icons::icon(Icons::Id::Translate, Theme::textSecondary(), 15), name);
                connect(a, &QAction::triggered, this, [this, name]() { m_model->setText(name); });
            }
            menu.exec(presetsBtn->mapToGlobal(QPoint(0, presetsBtn->height() + 4)));
        });
        modelLay->addWidget(presetsBtn);
        addField(body, QStringLiteral("模型"), modelRow,
                 QStringLiteral("可直接输入，也可点右侧下拉选择 GLM / DeepSeek / Qwen 等支持图片输入的模型。"));
        aiLay->addWidget(card);

        QVBoxLayout* engineBody = nullptr;
        QFrame* engineCard = makeCard(QStringLiteral("截图识别方式"),
                                     QStringLiteral("本地 OCR 离线且速度快；模型视觉识别直接读图，对小字、复杂排版和混合语言更灵活，但会消耗模型额度且耗时更长。"), &engineBody);
        m_ocrEngine = new StyledComboBox;
        m_ocrEngine->addItem(QStringLiteral("本地 Windows OCR（离线）"), QStringLiteral("local"));
        m_ocrEngine->addItem(QStringLiteral("模型 API 视觉识别（多模态模型）"), QStringLiteral("api"));
        m_ocrEngine->setCurrentIndex(qMax(0, m_ocrEngine->findData(st.ocrEngine)));
        addField(engineBody, QStringLiteral("文字提取（Alt+Shift+W）"), m_ocrEngine,
                 QStringLiteral("选择模型 API 后，框选的图片会直接交给视觉模型提取文字，结果显示在可编辑文本栏并支持复制。"));
        m_translateEngine = new StyledComboBox;
        m_translateEngine->addItem(QStringLiteral("本地 OCR + 模型逐行翻译（原位覆盖）"), QStringLiteral("local"));
        m_translateEngine->addItem(QStringLiteral("模型 API 直接识图翻译（文本结果）"), QStringLiteral("api"));
        m_translateEngine->setCurrentIndex(qMax(0, m_translateEngine->findData(st.translateEngine)));
        addField(engineBody, QStringLiteral("截屏翻译（Alt+Shift+Q）"), m_translateEngine,
                 QStringLiteral("本地模式先用系统 OCR 定位每一行，再把文字交给模型翻译并原位覆盖；模型 API 模式由视觉模型直接理解整张选区图，译文显示在右侧文本栏。"));
        aiLay->addWidget(engineCard);

        QVBoxLayout* genBody = nullptr;
        QFrame* genCard = makeCard(QStringLiteral("生成参数"),
                                   QStringLiteral("不同模型族的思考参数会按模型名称自动适配，普通 Instruct 模型也能直接使用。"), &genBody);
        m_temperature = new QDoubleSpinBox;
        m_temperature->setRange(0.0, 2.0);
        m_temperature->setDecimals(2);
        m_temperature->setSingleStep(0.05);
        m_temperature->setValue(st.temperature);
        m_temperature->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_temperature->setFixedWidth(176);
        addField(genBody, QStringLiteral("温度（0.00 – 2.00）"), m_temperature,
                 QStringLiteral("越低输出越稳定。截屏翻译建议 0.10–0.40；需要更发散的表达时可调高。"));
        m_thinking = new StyledComboBox;
        m_thinking->addItem(QStringLiteral("自动 · 跟随模型默认"), QStringLiteral("auto"));
        m_thinking->addItem(QStringLiteral("开启思考 · 更深入但较慢"), QStringLiteral("on"));
        m_thinking->addItem(QStringLiteral("关闭思考 · 更快更省"), QStringLiteral("off"));
        const int thinkIdx = m_thinking->findData(st.thinkingMode);
        m_thinking->setCurrentIndex(thinkIdx >= 0 ? thinkIdx : 0);
        addField(genBody, QStringLiteral("思考模式"), m_thinking,
                 QStringLiteral("自动不附加思考参数。DeepSeek 映射 reasoning_effort，Qwen 映射 enable_thinking；GLM-5.3-Flash 默认强制思考，关闭时发送低思考负载参数。"));
        m_maxTokens = new QSpinBox;
        m_maxTokens->setRange(1024, 131072);
        m_maxTokens->setSingleStep(1024);
        m_maxTokens->setValue(st.maxTokens);
        m_maxTokens->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_maxTokens->setSuffix(QStringLiteral(" tokens"));
        m_maxTokens->setFixedWidth(200);
        addField(genBody, QStringLiteral("最大输出 Token"), m_maxTokens,
                 QStringLiteral("思考过程也占用输出额度。模型回复被截断或译文 JSON 不完整时，可调到 16384 或更高。"));
        aiLay->addWidget(genCard);

        QVBoxLayout* prefBody = nullptr;
        QFrame* prefCard = makeCard(QStringLiteral("翻译偏好"), QString(), &prefBody);
        m_translateTarget = new StyledComboBox;
        const QList<QPair<QString, QString>> targetLangs{
            {QStringLiteral("自动（中文→English，其他→简体中文）"), QStringLiteral("auto")},
            {QStringLiteral("简体中文"), QStringLiteral("简体中文")},
            {QStringLiteral("繁體中文"), QStringLiteral("繁体中文")},
            {QStringLiteral("English"), QStringLiteral("英文")},
            {QStringLiteral("日本語"), QStringLiteral("日文")},
            {QStringLiteral("한국어"), QStringLiteral("韩文")},
            {QStringLiteral("Deutsch"), QStringLiteral("德文")},
            {QStringLiteral("Français"), QStringLiteral("法文")},
            {QStringLiteral("Español"), QStringLiteral("西班牙文")},
            {QStringLiteral("Русский"), QStringLiteral("俄文")}
        };
        for (const auto& lang : targetLangs)
            m_translateTarget->addItem(lang.first, lang.second);
        int targetIdx = m_translateTarget->findData(st.translateTarget);
        if (targetIdx < 0)
            targetIdx = m_translateTarget->findData(QStringLiteral("简体中文"));
        m_translateTarget->setCurrentIndex(qMax(0, targetIdx));
        addField(prefBody, QStringLiteral("默认目标语言"), m_translateTarget,
                 QStringLiteral("“自动”会把中文译成英文、其他语言译成简体中文；也可固定目标语言，贴图顶部随时能切换。"));
        aiLay->addWidget(prefCard);
    }
    aiLay->addStretch();
    auto* aiScroll = new QScrollArea;
    aiScroll->setObjectName(QStringLiteral("settingsScroll"));
    aiScroll->setFrameShape(QFrame::NoFrame);
    aiScroll->setWidgetResizable(true);
    aiScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    aiScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    aiScroll->setWidget(aiPage);
    stack->addWidget(aiScroll);

    // ---------- 快捷键 ----------
    auto* keysPage = new QWidget;
    auto* keysLay = new QVBoxLayout(keysPage);
    keysLay->setContentsMargins(0, 0, 0, 0);
    {
        QVBoxLayout* body = nullptr;
        QFrame* card = makeCard(QStringLiteral("全局快捷键"),
                                QStringLiteral("SnipShot 常驻托盘时这些组合键全局生效。点击输入框后直接按下组合键录入。"), &body);
        auto addHotkeyRow = [&](const QString& label, const QString& value, bool enabled,
                                HotkeyEdit** edit, QCheckBox** check) {
            auto* row = new QWidget;
            auto* h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(10);
            auto* name = new QLabel(label);
            name->setProperty("role", "fieldLabel");
            name->setFixedWidth(116);
            h->addWidget(name);
            *edit = new HotkeyEdit;
            (*edit)->setBinding(value);
            (*edit)->setMinimumHeight(36);
            h->addWidget(*edit, 1);
            *check = new SwitchButton;
            (*check)->setChecked(enabled);
            (*check)->setToolTip(QStringLiteral("启用该快捷键"));
            h->addWidget(*check, 0, Qt::AlignVCenter);
            body->addWidget(row);
            connect(*edit, &HotkeyEdit::captured, this,
                    [this, edit](const QString& text) { checkHotkey(*edit, text); });
        };
        addHotkeyRow(QStringLiteral("截图"), st.hkSnip, st.hkSnipEnabled, &m_hkSnip, &m_hkSnipEnabled);
        addHotkeyRow(QStringLiteral("固定贴图"), st.hkPin, st.hkPinEnabled, &m_hkPin, &m_hkPinEnabled);
        addHotkeyRow(QStringLiteral("隐藏 / 显示贴图"), st.hkTogglePins, st.hkTogglePinsEnabled, &m_hkToggle, &m_hkToggleEnabled);
        addHotkeyRow(QStringLiteral("截屏翻译"), st.hkTranslate, st.hkTranslateEnabled, &m_hkTranslate, &m_hkTranslateEnabled);
        addHotkeyRow(QStringLiteral("文字提取"), st.hkOcr, st.hkOcrEnabled, &m_hkOcr, &m_hkOcrEnabled);
        addHotkeyRow(QStringLiteral("剪贴板历史"), st.hkClipboard, st.hkClipboardEnabled, &m_hkClipboard, &m_hkClipboardEnabled);
        addHotkeyRow(QStringLiteral("开始 / 停止录屏"), st.hkRecord, st.hkRecordEnabled, &m_hkRecord, &m_hkRecordEnabled);
        body->addSpacing(4);
#ifdef Q_OS_WIN
        body->addWidget(makeLabel(QStringLiteral(
            "右侧开关控制是否启用；字母和数字需要搭配 Ctrl / Alt / Shift / Win。提示被占用时可以重新录入，或仍然保存。"), "hint"));
        const QString regText = QStringLiteral("重新注册快捷键");
#else
        body->addWidget(makeLabel(QStringLiteral(
            "Wayland 下第三方程序不能直接注册全局热键。点击下方按钮写入 GNOME 自定义快捷键，之后可在系统设置中修改。"), "hint"));
        const QString regText = QStringLiteral("注册 GNOME 快捷键");
#endif
        body->addSpacing(4);
        auto* reg = new QPushButton(Icons::icon(Icons::Id::Refresh, Theme::accentText(), 16), regText);
        reg->setProperty("variant", "ghost");
        reg->setIconSize(QSize(16, 16));
        reg->setCursor(Qt::PointingHandCursor);
        connect(reg, &QPushButton::clicked, this, &SettingsDialog::registerHotkeys);
        body->addWidget(reg, 0, Qt::AlignLeft);
        keysLay->addWidget(card);
    }
    keysLay->addStretch();
    stack->addWidget(keysPage);

    // ---------- 剪贴板 ----------
    auto* clipPage = new QWidget;
    auto* clipLay = new QVBoxLayout(clipPage);
    clipLay->setContentsMargins(0, 0, 0, 0);
    {
        QVBoxLayout* body = nullptr;
        QFrame* card = makeCard(QStringLiteral("剪贴板历史"),
                                QStringLiteral("后台记录复制的文本与图片，可在“剪贴板历史”中搜索、固定、编辑或删除。"), &body);
        addToggle(body, QStringLiteral("启用后台捕获"),
                  QStringLiteral("关闭后不再记录新的剪贴板内容，已有历史仍会保留。"),
                  &m_clipEnabled, st.clipboardEnabled);
        body->addSpacing(4);
        m_clipMax = new QSpinBox;
        m_clipMax->setRange(10, 2000);
        m_clipMax->setValue(st.clipboardMax);
        m_clipMax->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_clipMax->setSuffix(QStringLiteral(" 条"));
        m_clipMax->setFixedWidth(176);
        addField(body, QStringLiteral("最多保留条数"), m_clipMax,
                 QStringLiteral("仅统计未固定记录。超出后自动清理最旧条目及对应图片缓存，固定项不计入上限。"));
        clipLay->addWidget(card);
    }
    clipLay->addStretch();
    stack->addWidget(clipPage);

    // ---------- 录屏 ----------
    auto* recPage = new QWidget;
    auto* recLay = new QVBoxLayout(recPage);
    recLay->setContentsMargins(0, 0, 0, 0);
    {
        QVBoxLayout* body = nullptr;
        QFrame* card = makeCard(QStringLiteral("屏幕录制"), QString(), &body);
        addToggle(body, QStringLiteral("启用录屏功能"),
                  QStringLiteral("关闭后不再开始新录制，但正在进行的录制仍可正常停止。"),
                  &m_recEnabled, st.recordingEnabled);
        m_recFps = new QSpinBox;
        m_recFps->setRange(5, 60);
        m_recFps->setValue(qBound(5, st.recordFps, 60));
        m_recFps->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_recFps->setSuffix(QStringLiteral(" FPS"));
        m_recFps->setFixedWidth(176);
        addField(body, QStringLiteral("录制帧率"), m_recFps);
        addToggle(body, QStringLiteral("录制鼠标指针"),
                  QStringLiteral("在录屏中绘制当前鼠标位置。"), &m_recCursor, st.recordCursor);
        m_recordDir = new QLineEdit(st.recordDir.isEmpty() ? Settings::defaultRecordDir() : st.recordDir);
        auto* recDirRow = new QWidget;
        auto* recDirLay = new QHBoxLayout(recDirRow);
        recDirLay->setContentsMargins(0, 0, 0, 0);
        recDirLay->setSpacing(8);
        recDirLay->addWidget(m_recordDir, 1);
        recDirLay->addWidget(iconButton(Icons::Id::Folder, QStringLiteral("选择录屏保存目录"),
                                        [this]() { browseRecordDir(); }));
        addField(body, QStringLiteral("录屏保存目录"), recDirRow);
#ifdef Q_OS_WIN
        m_ffmpeg = new QLineEdit(st.ffmpegPath);
        m_ffmpeg->setPlaceholderText(QStringLiteral("留空自动查找（程序目录 / PATH / E:\\Tools\\ffmpeg）"));
        auto* ffRow = new QWidget;
        auto* ffLay = new QHBoxLayout(ffRow);
        ffLay->setContentsMargins(0, 0, 0, 0);
        ffLay->setSpacing(8);
        ffLay->addWidget(m_ffmpeg, 1);
        ffLay->addWidget(iconButton(Icons::Id::Folder, QStringLiteral("选择 ffmpeg.exe"), [this]() {
            const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("选择 ffmpeg.exe"),
                                                           m_ffmpeg->text(), QStringLiteral("ffmpeg (ffmpeg.exe)"));
            if (!f.isEmpty())
                m_ffmpeg->setText(f);
        }));
        addField(body, QStringLiteral("FFmpeg 路径"), ffRow,
                 QStringLiteral("使用 FFmpeg gdigrab 抓取全部显示器并输出 H.264 MP4；录制期间保持系统唤醒。"));
#else
        addField(body, QString(), new QWidget,
                 QStringLiteral("使用 GNOME Shell 原生 Screencast（VP8，全桌面）；启用后可通过托盘或快捷键随时开始、停止。"));
#endif
        recLay->addWidget(card);
    }
    recLay->addStretch();
    stack->addWidget(recPage);

    auto* footer = new QHBoxLayout;
    footer->setSpacing(10);
    auto* footHint = new QLabel(QStringLiteral("更改将在保存后生效"));
    footHint->setObjectName(QStringLiteral("settingsFooterHint"));
    footer->addWidget(footHint);
    footer->addStretch();
    auto* cancel = new QPushButton(QStringLiteral("取消"));
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setMinimumWidth(78);
    auto* ok = new QPushButton(QStringLiteral("保存设置"));
    ok->setProperty("variant", "primary");
    ok->setCursor(Qt::PointingHandCursor);
    connect(ok, &QPushButton::clicked, this, &SettingsDialog::applyAndClose);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancel);
    footer->addWidget(ok);
    mainLay->addSpacing(16);
    mainLay->addLayout(footer);
    root->addWidget(mainPane, 1);

    auto refreshNavIcons = [nav, navDefs]() {
        const int current = nav->currentRow();
        for (int i = 0; i < nav->count() && i < navDefs.size(); ++i) {
            auto* item = nav->item(i);
            item->setIcon(Icons::icon(navDefs.at(i).icon,
                                      i == current ? Theme::accentText() : Theme::textSecondary(), 18));
        }
    };
    connect(nav, &QListWidget::currentRowChanged, this, [this, nav, stack, pageTitle, pageSub, navDefs, refreshNavIcons](int row) {
        if (row < 0 || row >= navDefs.size() || row >= stack->count())
            return;
        stack->setCurrentIndex(row);
        pageTitle->setText(navDefs.at(row).name);
        pageSub->setText(navDefs.at(row).subtitle);
        refreshNavIcons();
    });
    nav->setCurrentRow(0);
    refreshNavIcons();
    resize(920, 700);
    setMinimumSize(880, 660);
    setStyleSheet(Theme::settingsStyleSheet());
}

void SettingsDialog::browseDir() {
    QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("选择保存目录"), m_dir->text());
    if (!d.isEmpty())
        m_dir->setText(d);
}

void SettingsDialog::browseRecordDir() {
    QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("选择录屏目录"), m_recordDir->text());
    if (!d.isEmpty())
        m_recordDir->setText(d);
}

void SettingsDialog::applyAndClose() {
    const QString saveDir = m_dir->text().trimmed();
    if (saveDir.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("SnipShot"), QStringLiteral("截图保存目录不能为空。"));
        m_dir->setFocus();
        return;
    }
    if (!QDir().mkpath(saveDir) || !QFileInfo(saveDir).isDir()) {
        QMessageBox::warning(this, QStringLiteral("SnipShot"),
                             QStringLiteral("截图保存目录无法创建或不可用：") + saveDir);
        m_dir->setFocus();
        return;
    }
    persist();
#ifdef Q_OS_WIN
    if (m_autoStart) {
        const bool want = m_autoStart->isChecked();
        QString err;
        if (!Settings::applyAutoStart(want, &err)) {
            // 以磁盘上的实际结果为准，避免“已勾选但不会自启 / 已取消却仍自启”。
            const bool actual = Settings::autoStartPresent();
            Settings st = Settings::load();
            st.autoStart = actual;
            st.save();
            m_autoStart->setChecked(actual);
            QMessageBox::warning(this, QStringLiteral("SnipShot"),
                                 (want ? QStringLiteral("创建开机启动快捷方式失败：")
                                       : QStringLiteral("取消开机启动失败：")) + err);
        }
    }
#endif
    accept();
}

Settings SettingsDialog::collect() const {
    Settings st = Settings::load();
    st.apiBase = m_base->text().trimmed();
    st.apiKey = m_key->text().trimmed();
    st.model = m_model->text().trimmed();
    st.temperature = qBound(0.0, m_temperature->value(), 2.0);
    st.thinkingMode = m_thinking->currentData().toString();
    st.maxTokens = qBound(1024, m_maxTokens->value(), 131072);
    st.ocrEngine = m_ocrEngine->currentData().toString();
    st.translateEngine = m_translateEngine->currentData().toString();
    st.translateTarget = m_translateTarget->currentData().toString();
    st.saveDir = m_dir->text().trimmed();
    st.hkSnip = m_hkSnip->binding();
    st.hkPin = m_hkPin->binding();
    st.hkTogglePins = m_hkToggle->binding();
    st.hkTranslate = m_hkTranslate->binding();
    st.hkOcr = m_hkOcr->binding();
    st.hkClipboard = m_hkClipboard->binding();
    st.hkRecord = m_hkRecord->binding();
    st.hkSnipEnabled = m_hkSnipEnabled->isChecked();
    st.hkPinEnabled = m_hkPinEnabled->isChecked();
    st.hkTogglePinsEnabled = m_hkToggleEnabled->isChecked();
    st.hkTranslateEnabled = m_hkTranslateEnabled->isChecked();
    st.hkOcrEnabled = m_hkOcrEnabled->isChecked();
    st.hkClipboardEnabled = m_hkClipboardEnabled->isChecked();
    st.hkRecordEnabled = m_hkRecordEnabled->isChecked();
    st.pinBorder = m_pinBorder->isChecked();
    st.clipboardEnabled = m_clipEnabled->isChecked();
    st.clipboardMax = m_clipMax->value();
    st.recordingEnabled = m_recEnabled->isChecked();
    st.recordFps = m_recFps->value();
    st.recordCursor = m_recCursor->isChecked();
    st.recordDir = m_recordDir->text().trimmed();
#ifdef Q_OS_WIN
    st.ffmpegPath = m_ffmpeg->text().trimmed();
    if (m_autoStart)
        st.autoStart = m_autoStart->isChecked();
#endif
    return st;
}

void SettingsDialog::persist() {
    Settings st = collect();
    st.save();
}

void SettingsDialog::checkHotkey(HotkeyEdit* edit, const QString& text) {
#ifdef Q_OS_WIN
    if (text.trimmed().isEmpty())
        return;
    QString err;
    if (Hotkeys::testBinding(text, &err))
        return;
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("快捷键冲突"));
    box.setText(QStringLiteral("%1 已被其他程序占用（%2）。").arg(text, err));
    box.setInformativeText(QStringLiteral("换一个快捷键，还是仍然保存？"));
    auto* retry = box.addButton(QStringLiteral("重新录入"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("仍然保存"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == retry)
        edit->startCapture();
#else
    Q_UNUSED(edit);
    Q_UNUSED(text);
#endif
}

void SettingsDialog::registerHotkeys() {
    // 只按当前界面上的热键立即试注册，不提前把其它设置落盘；
    // 点“确定”才保存，点“取消”由主窗口恢复原热键。
    Settings st = collect();
#ifdef Q_OS_WIN
    QStringList problems;
    const bool ok = Hotkeys::reinstallWindows(st, &problems);
    if (ok)
        QMessageBox::information(this, QStringLiteral("SnipShot"),
                                 QStringLiteral("全局快捷键已按当前设置生效。"));
    else
        QMessageBox::warning(this, QStringLiteral("SnipShot"),
                             QStringLiteral("部分快捷键未能注册：\n") + problems.join('\n'));
#else
    if (Hotkeys::installGnome(st))
        QMessageBox::information(this, QStringLiteral("SnipShot"),
                                 QStringLiteral("已注册到 GNOME 自定义快捷键。\n可在 设置→键盘→自定义快捷键 里继续修改。"));
    else
        QMessageBox::warning(this, QStringLiteral("SnipShot"),
                             QStringLiteral("注册失败，请手动在 GNOME 设置→键盘→自定义快捷键 里添加。"));
#endif
}
