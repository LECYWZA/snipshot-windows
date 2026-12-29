#include "ai.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QBuffer>
#include <QUrl>
#include <QRegularExpression>
#include <QDebug>
#include <QTimer>
#include "settings.h"

Ai::Ai(QObject* parent) : QObject(parent) {}

static QString chatEndpoint(const Settings& st) {
    QString base = st.apiBase.trimmed();
    while (base.endsWith('/'))
        base.chop(1);
    return base + QStringLiteral("/chat/completions");
}

static QString replyErrorText(QNetworkReply* reply, const QByteArray& raw) {
    QString msg = reply->errorString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status > 0)
        msg += QStringLiteral("（HTTP %1）").arg(status);
    const QJsonObject obj = QJsonDocument::fromJson(raw).object();
    QString detail = obj.value("error").toObject().value("message").toString();
    if (detail.isEmpty())
        detail = obj.value("message").toString();
    if (!detail.isEmpty())
        msg += QStringLiteral("：") + detail.left(300);
    return msg;
}

// 兼容 GLM / DeepSeek / Qwen 以及普通 OpenAI 兼容模型。
// “自动”完全不附加思考参数，避免给不支持该字段的模型添麻烦；
// 明确开启/关闭时再按模型族映射到网关实际接受的参数。
static void applyThinkingOptions(QJsonObject& body, const Settings& st) {
    if (st.thinkingMode == QStringLiteral("auto"))
        return;
    const bool on = st.thinkingMode == QStringLiteral("on");
    const QString model = st.model.trimmed().toLower();
    if (model.contains(QStringLiteral("glm"))) {
        if (on) {
            // GLM-5.3-Flash 默认强制思考，不传参数即可；其他 GLM 尝试标准开关。
            if (!model.contains(QStringLiteral("5.3")))
                body.insert(QStringLiteral("enable_thinking"), true);
        } else {
            // 实测 GDY 网关 GLM-5.3-Flash：reasoning_effort=low 时 reasoning_tokens 为 0。
            body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("low"));
            body.insert(QStringLiteral("enable_thinking"), false);
        }
    } else if (model.contains(QStringLiteral("deepseek"))) {
        // GDY：high 触发思考；none 明确关闭（V4.1 默认非思考，1214 默认思考）。
        body.insert(QStringLiteral("reasoning_effort"), on ? QStringLiteral("high") : QStringLiteral("none"));
    } else if (model.contains(QStringLiteral("qwen"))) {
        // Qwen3 系列使用顶层 enable_thinking；Qwen2.5 等纯 Instruct 模型保持原样。
        if (model.contains(QStringLiteral("qwen3")))
            body.insert(QStringLiteral("enable_thinking"), on);
    } else {
        body.insert(QStringLiteral("enable_thinking"), on);
        if (on)
            body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("high"));
    }
}

static void applyGenerationOptions(QJsonObject& body, const Settings& st) {
    body.insert(QStringLiteral("temperature"), qBound(0.0, st.temperature, 2.0));
    body.insert(QStringLiteral("max_tokens"), qBound(1024, st.maxTokens, 131072));
    applyThinkingOptions(body, st);
}

static QString cleanModelText(QString text) {
    text = text.trimmed();
    text.remove(QRegularExpression(QStringLiteral("<think>[\\s\\S]*?</think>"),
                                   QRegularExpression::CaseInsensitiveOption));
    text = text.trimmed();
    if (text.startsWith(QStringLiteral("```"))) {
        const int nl = text.indexOf('\n');
        if (nl > 0)
            text = text.mid(nl + 1);
        if (text.endsWith(QStringLiteral("```")))
            text.chop(3);
        text = text.trimmed();
    }
    return text;
}

static QString extractMessageText(const QJsonObject& message, bool fallbackReasoning = true) {
    const QJsonValue content = message.value(QStringLiteral("content"));
    QString text;
    if (content.isString()) {
        text = content.toString();
    } else if (content.isArray()) {
        for (const QJsonValue& part : content.toArray()) {
            if (part.isString()) {
                text += part.toString();
            } else if (part.isObject()) {
                const QJsonObject obj = part.toObject();
                const QString type = obj.value(QStringLiteral("type")).toString();
                if (type.isEmpty() || type == QStringLiteral("text") || type == QStringLiteral("output_text"))
                    text += obj.value(QStringLiteral("text")).toString();
            }
        }
    }
    if (text.trimmed().isEmpty() && fallbackReasoning)
        text = message.value(QStringLiteral("reasoning_content")).toString();
    return text;
}

QJsonObject Ai::baseRequest(const QImage& img, const QString& prompt) const {
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    const QString dataUri = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());

    QJsonObject textPart{{"type", "text"}, {"text", prompt}};
    QJsonObject imagePart{{"type", "image_url"}, {"image_url", QJsonObject{{"url", dataUri}}}};
    QJsonArray content{textPart, imagePart};
    QJsonObject msg{{"role", "user"}, {"content", content}};
    QJsonArray messages{msg};
    const Settings st = Settings::load();
    QJsonObject body{
        {"model", st.model},
        {"messages", messages}
    };
    applyGenerationOptions(body, st);
    return body;
}

void Ai::translateLines(const QStringList& lines, const QString& target) {
    if (lines.isEmpty()) {
        emit linesDone({});
        return;
    }
    const Settings st = Settings::load();
    if (st.apiBase.trimmed().isEmpty() || st.model.trimmed().isEmpty()) {
        emit error(QStringLiteral("请先在设置里填写 API 地址和模型"));
        return;
    }
    QJsonArray input;
    for (const QString& line : lines)
        input.append(line);
    const QString wanted = target.trimmed();
    const bool autoTarget = wanted.isEmpty() || wanted.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0;
    const QString head = autoTarget
        ? QStringLiteral("你是截图翻译引擎。输入是一个 JSON 字符串数组，每个元素是画面中一行文字（按从上到下顺序）。\n"
                         "请逐条翻译：中文翻译成英文，其他语言翻译成简体中文；数字、百分比、代码、专有名词保持原样。\n")
        : QStringLiteral("你是截图翻译引擎。输入是一个 JSON 字符串数组，每个元素是画面中一行文字（按从上到下顺序）。\n"
                         "请逐行翻译成%1，自动识别源语言；如果某行本来就是%1就原样返回；"
                         "数字、百分比、代码、专有名词保持原样。\n").arg(wanted);
    const QString prompt = head +
        QStringLiteral("只输出一个 JSON 字符串数组，长度和顺序必须与输入完全一致，不要 markdown 代码块，不要任何解释。\n\n输入：")
        + QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Compact));

    QJsonArray messages{QJsonObject{{"role", "user"}, {"content", prompt}}};
    QJsonObject body{
        {"model", st.model},
        {"messages", messages}
    };
    applyGenerationOptions(body, st);
    qInfo() << "AI 翻译请求: 模型" << st.model << "目标" << (autoTarget ? QStringLiteral("auto") : wanted)
            << "温度" << st.temperature << "思考" << st.thinkingMode
            << "max_tokens" << st.maxTokens << "行数" << lines.size();

    auto* nam = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl(chatEndpoint(st)));
    req.setTransferTimeout(180000);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization", "Bearer " + st.apiKey.toUtf8());
    QNetworkReply* reply = nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, lines, model = st.model]() {
        const QByteArray raw = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            const QString err = QStringLiteral("翻译接口失败: ") + replyErrorText(reply, raw);
            qWarning() << "AI 翻译失败:" << model << err;
            emit error(err);
        } else {
            const QJsonObject obj = QJsonDocument::fromJson(raw).object();
            const QJsonArray choices = obj.value("choices").toArray();
            if (choices.isEmpty()) {
                QString detail = obj.value("error").toObject().value("message").toString();
                if (detail.isEmpty())
                    detail = obj.value("message").toString();
                const QString err = detail.isEmpty()
                                        ? QStringLiteral("翻译接口返回为空: ") + QString::fromUtf8(raw.left(240))
                                        : QStringLiteral("翻译接口错误: ") + detail.left(300);
                qWarning() << "AI 翻译失败:" << model << err;
                emit error(err);
            } else {
                const QJsonObject choice = choices.first().toObject();
                const qint64 finish = choice.value("finish_reason").toVariant().toLongLong();
                QString finishReason = choice.value("finish_reason").toVariant().toString();
                if (finishReason.isEmpty())
                    finishReason = QString::number(finish);
                const QJsonObject msg = choice.value("message").toObject();
                const QString text = cleanModelText(extractMessageText(msg));
                QJsonParseError perr;
                QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &perr);
                // 少数模型仍会在 JSON 前后加一句说明：只截取最外层数组再解析一次。
                if ((perr.error != QJsonParseError::NoError || !doc.isArray())) {
                    const int first = text.indexOf('[');
                    const int last = text.lastIndexOf(']');
                    if (first >= 0 && last > first)
                        doc = QJsonDocument::fromJson(text.mid(first, last - first + 1).toUtf8(), &perr);
                }
                if (perr.error != QJsonParseError::NoError || !doc.isArray()) {
                    QString err = QStringLiteral("翻译结果解析失败（finish_reason=%1）: %2")
                                      .arg(finishReason, text.isEmpty() ? QStringLiteral("模型未返回最终内容")
                                                                        : text.left(180));
                    if (finishReason == QStringLiteral("length"))
                        err += QStringLiteral("。输出达到上限，请在设置里调大“最大输出 Token”或关闭思考");
                    qWarning() << "AI 翻译失败:" << model << err;
                    emit error(err);
                } else {
                    QStringList out;
                    for (const QJsonValue& v : doc.array())
                        out << v.toVariant().toString();
                    const int got = out.size();
                    if (finishReason == QStringLiteral("length") && got < lines.size()) {
                        const QString err = QStringLiteral("模型输出被截断（finish_reason=length，仅返回 %1/%2 行）。"
                                                           "请在设置里调大“最大输出 Token”或关闭思考")
                                                .arg(got).arg(lines.size());
                        qWarning() << "AI 翻译失败:" << model << err;
                        emit error(err);
                        reply->deleteLater();
                        nam->deleteLater();
                        return;
                    }
                    while (out.size() < lines.size())
                        out << lines.at(out.size());
                    out = out.mid(0, lines.size());
                    qInfo() << "translateLines 完成:" << out.size() << "条" << "finish=" << finishReason;
                    emit linesDone(out);
                }
            }
        }
        reply->deleteLater();
        nam->deleteLater();
    });
}

void Ai::recognize(const QImage& img, const QString& mode) {
    const Settings st = Settings::load();
    if (st.apiBase.trimmed().isEmpty() || st.model.trimmed().isEmpty()) {
        emit error(QStringLiteral("请先在设置里填写 API 地址和模型"));
        return;
    }
    QString prompt;
    if (mode == "ocr") {
        prompt = QStringLiteral(
            "请提取图片中的全部文字，保持原来的段落与顺序。直接输出文字内容，不要任何解释、不要 markdown 代码块。");
    } else {
        const QString wanted = st.translateTarget.trimmed();
        if (wanted.isEmpty() || wanted.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0) {
            prompt = QStringLiteral(
                "请直接读取图片并翻译其中的文字：原文是中文则翻译成英文，原文是其他语言则翻译成简体中文。"
                "保持原有段落与先后顺序；只输出译文，不要输出原文，不要任何解释、不要 markdown 代码块。");
        } else {
            prompt = QStringLiteral(
                "请直接读取图片并识别其中的文字，逐行翻译成%1；如果某行本来就是%1则保持原样；"
                "保持原有段落与先后顺序。只输出译文，不要输出原文，不要任何解释、不要 markdown 代码块。").arg(wanted);
        }
    }

    auto* nam = new QNetworkAccessManager(this);
    QUrl url(chatEndpoint(st));
    QNetworkRequest req(url);
    req.setTransferTimeout(180000);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization", "Bearer " + st.apiKey.toUtf8());
    const QJsonObject body = baseRequest(img, prompt);
    qInfo() << "AI 图像请求: 模型" << st.model << "温度" << st.temperature
            << "思考" << st.thinkingMode << "max_tokens" << st.maxTokens << "模式" << mode;
    postVision(nam, req, QJsonDocument(body).toJson(QJsonDocument::Compact), mode, st.model, 1);
}

void Ai::postVision(QNetworkAccessManager* nam, const QNetworkRequest& req, const QByteArray& payload,
                    const QString& mode, const QString& model, int retriesLeft) {
    QNetworkReply* reply = nam->post(req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, req, payload, mode, model, retriesLeft]() {
        const QByteArray raw = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto ne = reply->error();
            const bool retryableStatus = status == 404 || status == 408 || status == 429 || status >= 500;
            const bool retryableNetwork = ne == QNetworkReply::TimeoutError
                                          || ne == QNetworkReply::ConnectionRefusedError
                                          || ne == QNetworkReply::RemoteHostClosedError
                                          || ne == QNetworkReply::HostNotFoundError
                                          || ne == QNetworkReply::TemporaryNetworkFailureError
                                          || ne == QNetworkReply::NetworkSessionFailedError
                                          || ne == QNetworkReply::UnknownNetworkError;
            if (retriesLeft > 0 && (retryableStatus || retryableNetwork)) {
                qWarning() << "AI 请求临时失败，1.5 秒后重试:" << model << mode << "HTTP" << status << ne;
                reply->deleteLater();
                QTimer::singleShot(1500, this, [this, nam, req, payload, mode, model, retriesLeft]() {
                    postVision(nam, req, payload, mode, model, retriesLeft - 1);
                });
                return;
            }
            const QString err = QStringLiteral("API 请求失败: ") + replyErrorText(reply, raw);
            qWarning() << "AI 请求失败:" << model << mode << err;
            emit error(err);
        } else {
            const QJsonDocument doc = QJsonDocument::fromJson(raw);
            const QJsonObject obj = doc.object();
            const QJsonArray choices = obj.value("choices").toArray();
            if (choices.isEmpty()) {
                QString detail = obj.value("error").toObject().value("message").toString();
                if (detail.isEmpty())
                    detail = QStringLiteral("API 返回为空: ") + QString::fromUtf8(raw.left(300));
                qWarning() << "AI 请求失败:" << model << mode << detail;
                emit error(detail);
            } else {
                const QJsonObject choice = choices.first().toObject();
                const QString finishReason = choice.value("finish_reason").toVariant().toString();
                const QJsonObject m = choice.value("message").toObject();
                // 视觉接口只把最终 content 当作提取/翻译结果；reasoning_content 只是思考过程，
                // 输出额度不足时它可能很长且并非译文，不能拿来冒充最终结果。
                QString text = cleanModelText(extractMessageText(m, false));
                if (finishReason == QStringLiteral("length"))
                    qWarning() << "AI 输出达到 max_tokens 上限，可能被截断:" << model << mode << text.size();
                if (finishReason == QStringLiteral("length")) {
                    const QString err = QStringLiteral("模型输出达到上限（finish_reason=length），最终结果可能不完整。"
                                                       "请在 设置→AI 服务→生成参数 调大“最大输出 Token”，或关闭思考后再试");
                    qWarning() << "AI 视觉请求未完整结束:" << model << mode << err;
                    emit error(err);
                } else if (text.trimmed().isEmpty()) {
                    qWarning() << "AI 返回空内容:" << model << mode << "finish" << finishReason;
                    emit done(QString());
                } else {
                    emit done(text.trimmed());
                }
            }
        }
        reply->deleteLater();
        nam->deleteLater();
    });
}
