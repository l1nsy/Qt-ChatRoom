#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QTime>

namespace protocol {

QByteArray encode(const QJsonObject &message)
{
    QByteArray frame = QJsonDocument(message).toJson(QJsonDocument::Compact);
    frame.append('\n');
    return frame;
}

bool decode(const QByteArray &frame, QJsonObject *message, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(frame, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = parseError.errorString();
        return false;
    }
    if (message)
        *message = doc.object();
    return true;
}

int takeFrame(QByteArray *buffer, QByteArray *frame)
{
    const int index = buffer->indexOf('\n');
    if (index < 0) {
        // 一直没有换行说明对端发来的不是本协议的数据，超过上限就清空
        if (buffer->size() > kMaxFrameSize) {
            buffer->clear();
            return -1;
        }
        return 0;
    }

    const QByteArray line = buffer->left(index);
    buffer->remove(0, index + 1);

    if (line.size() > kMaxFrameSize)
        return -1;

    if (line.trimmed().isEmpty())
        return 0; // 空行直接跳过，继续等下一帧

    if (frame)
        *frame = line;
    return 1;
}

QString timeStamp()
{
    return QTime::currentTime().toString(QStringLiteral("hh:mm:ss"));
}

QJsonObject makeSystem(const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::System);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), timeStamp());
    return obj;
}

QJsonObject makeUserList(const QStringList &names)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::UserList);
    obj.insert(QStringLiteral("users"), QJsonArray::fromStringList(names));
    return obj;
}

QJsonObject makeChat(const QString &from, const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::Chat);
    obj.insert(QStringLiteral("from"), from);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), timeStamp());
    return obj;
}

QJsonObject makePrivate(const QString &from, const QString &to, const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::Private);
    obj.insert(QStringLiteral("from"), from);
    obj.insert(QStringLiteral("to"), to);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), timeStamp());
    return obj;
}

QJsonObject makeError(const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::Error);
    obj.insert(QStringLiteral("text"), text);
    return obj;
}

QJsonObject makeLoginAck(bool ok, const QString &reason, const QStringList &names)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msg::LoginAck);
    obj.insert(QStringLiteral("ok"), ok);
    if (!ok)
        obj.insert(QStringLiteral("reason"), reason);
    obj.insert(QStringLiteral("users"), QJsonArray::fromStringList(names));
    return obj;
}

bool isValidName(const QString &name, QString *reason)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (reason)
            *reason = QStringLiteral("昵称不能为空");
        return false;
    }
    if (trimmed.size() > kMaxNameLength) {
        if (reason)
            *reason = QStringLiteral("昵称不能超过 %1 个字符").arg(kMaxNameLength);
        return false;
    }
    for (const QChar &ch : trimmed) {
        if (ch.isSpace() || !ch.isPrint()) {
            if (reason)
                *reason = QStringLiteral("昵称不能包含空格或控制字符");
            return false;
        }
    }
    return true;
}

} // namespace protocol
