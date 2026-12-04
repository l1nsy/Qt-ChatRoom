#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

/*
 * 服务器与客户端共用的应用层协议。
 *
 * 传输格式：一行一个 JSON 对象，以换行符 '\n' 作为帧边界。
 * 选择换行的原因是一次 TCP 读取可能包含半个包或多个包，
 * 按行切分后每个帧的解析互不影响。
 */
namespace protocol {

const quint16 kDefaultPort = 46000;

// 单帧上限与单条正文上限，超限直接丢弃，避免恶意超长报文占满内存
const int kMaxFrameSize = 64 * 1024;
const int kMaxTextLength = 2000;
const int kMaxNameLength = 16;

// 各消息的 type 字段取值
namespace msg {
inline const QString Login = QStringLiteral("login");
inline const QString LoginAck = QStringLiteral("login_ack");
inline const QString Chat = QStringLiteral("chat");
inline const QString Private = QStringLiteral("private");
inline const QString UserList = QStringLiteral("userlist");
inline const QString System = QStringLiteral("system");
inline const QString Ping = QStringLiteral("ping");
inline const QString Pong = QStringLiteral("pong");
inline const QString Error = QStringLiteral("error");
} // namespace msg

// 对象序列化为一行 JSON，末尾补换行
QByteArray encode(const QJsonObject &message);

// 解析一个帧，失败时通过 error 返回原因
bool decode(const QByteArray &frame, QJsonObject *message, QString *error = nullptr);

/*
 * 从接收缓冲区中取出一个完整帧。
 * 返回 1 表示取到一帧，0 表示数据还不完整，-1 表示帧超限（缓冲区已被清空）。
 */
int takeFrame(QByteArray *buffer, QByteArray *frame);

// 当前时间，聊天记录里的时间戳统一用这个格式
QString timeStamp();

// 下面几个函数只负责拼装，避免各处手写字段名写错
QJsonObject makeSystem(const QString &text);
QJsonObject makeUserList(const QStringList &names);
QJsonObject makeChat(const QString &from, const QString &text);
QJsonObject makePrivate(const QString &from, const QString &to, const QString &text);
QJsonObject makeError(const QString &text);
QJsonObject makeLoginAck(bool ok, const QString &reason, const QStringList &names);

// 校验昵称：非空、长度受限、不含控制字符
bool isValidName(const QString &name, QString *reason = nullptr);

} // namespace protocol

#endif // PROTOCOL_H
