#include "clientwindow.h"

#include "chatclient.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTextDocument>
#include <QStatusBar>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {
const QString kColorNormal = QStringLiteral("#222222");
const QString kColorSelf = QStringLiteral("#1a5fb4");
const QString kColorPrivate = QStringLiteral("#c1121f");
const QString kColorSystem = QStringLiteral("#7a7a7a");
const QString kColorError = QStringLiteral("#c1121f");
} // namespace

ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_client(new ChatClient(this))
{
    buildUi();

    connect(m_client, &ChatClient::stateChanged, this, &ClientWindow::onStateChanged);
    connect(m_client, &ChatClient::systemMessage, this, &ClientWindow::onSystemMessage);
    connect(m_client, &ChatClient::chatMessage, this, &ClientWindow::onChatMessage);
    connect(m_client, &ChatClient::privateMessage, this, &ClientWindow::onPrivateMessage);
    connect(m_client, &ChatClient::userListChanged, this, &ClientWindow::onUserListChanged);
    connect(m_client, &ChatClient::errorMessage, this, &ClientWindow::onErrorMessage);
    connect(m_client, &ChatClient::loginRejected, this, &ClientWindow::onLoginRejected);
    connect(m_client, &ChatClient::reconnecting, this, &ClientWindow::onReconnecting);
    connect(m_client, &ChatClient::reconnectFailed, this, &ClientWindow::onReconnectFailed);

    setStatus(QStringLiteral("● 未连接"), kColorSystem);
    appendLine(QStringLiteral("[提示]"),
               QStringLiteral("填写服务器地址与昵称后点击「连接」"), kColorSystem);
}

ClientWindow::~ClientWindow() = default;

void ClientWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室客户端"));
    resize(820, 560);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 8);
    root->setSpacing(10);

    // ------- 连接控制 -------
    auto *connBox = new QGroupBox(QStringLiteral("连接设置"), central);
    auto *connLayout = new QHBoxLayout(connBox);
    connLayout->setSpacing(8);

    connLayout->addWidget(new QLabel(QStringLiteral("服务器"), connBox));
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), connBox);
    m_hostEdit->setFixedWidth(130);
    connLayout->addWidget(m_hostEdit);

    connLayout->addWidget(new QLabel(QStringLiteral("端口"), connBox));
    m_portSpin = new QSpinBox(connBox);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(protocol::kDefaultPort);
    m_portSpin->setFixedWidth(90);
    connLayout->addWidget(m_portSpin);

    connLayout->addWidget(new QLabel(QStringLiteral("昵称"), connBox));
    m_nameEdit = new QLineEdit(connBox);
    m_nameEdit->setMaxLength(protocol::kMaxNameLength);
    m_nameEdit->setPlaceholderText(QStringLiteral("例如 张三"));
    m_nameEdit->setFixedWidth(110);
    connLayout->addWidget(m_nameEdit);

    m_toggleButton = new QPushButton(QStringLiteral("连接"), connBox);
    m_toggleButton->setFixedWidth(90);
    m_toggleButton->setShortcut(QKeySequence(Qt::Key_F5));
    m_toggleButton->setToolTip(QStringLiteral("F5 连接/断开"));
    connLayout->addWidget(m_toggleButton);

    connLayout->addStretch(1);
    m_statusLabel = new QLabel(connBox);
    connLayout->addWidget(m_statusLabel);

    root->addWidget(connBox);

    // ------- 中部：用户列表 + 聊天记录 -------
    auto *splitter = new QSplitter(Qt::Horizontal, central);

    auto *userBox = new QGroupBox(QStringLiteral("在线用户"), splitter);
    auto *userLayout = new QVBoxLayout(userBox);
    m_userList = new QListWidget(userBox);
    m_userList->setFocusPolicy(Qt::NoFocus);
    userLayout->addWidget(m_userList);

    auto *chatBox = new QWidget(splitter);
    auto *chatLayout = new QVBoxLayout(chatBox);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    chatLayout->setSpacing(8);

    m_view = new QTextBrowser(chatBox);
    m_view->setOpenExternalLinks(false);
    m_view->setFocusPolicy(Qt::NoFocus);
    // 长时间挂着聊天室时只保留最近 800 段，避免记录无限增长拖慢界面
    m_view->document()->setMaximumBlockCount(800);
    chatLayout->addWidget(m_view, 1);

    auto *inputLayout = new QHBoxLayout();
    inputLayout->setSpacing(8);

    m_targetCombo = new QComboBox(chatBox);
    m_targetCombo->setFixedWidth(150);
    m_targetCombo->addItem(QStringLiteral("所有人（广播）"));
    inputLayout->addWidget(m_targetCombo);

    m_inputEdit = new QLineEdit(chatBox);
    m_inputEdit->setPlaceholderText(QStringLiteral("输入消息，回车发送"));
    inputLayout->addWidget(m_inputEdit, 1);

    m_sendButton = new QPushButton(QStringLiteral("发送"), chatBox);
    m_sendButton->setFixedWidth(90);
    m_sendButton->setDefault(true);
    inputLayout->addWidget(m_sendButton);

    chatLayout->addLayout(inputLayout);

    splitter->addWidget(userBox);
    splitter->addWidget(chatBox);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 4);
    root->addWidget(splitter, 1);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("24软件4班  林舒怡  2024414290419"));

    connect(m_toggleButton, &QPushButton::clicked, this, &ClientWindow::toggleConnection);
    connect(m_sendButton, &QPushButton::clicked, this, &ClientWindow::sendMessage);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &ClientWindow::sendMessage);

    m_nameEdit->setFocus();
}

void ClientWindow::toggleConnection()
{
    if (m_connected) {
        m_client->disconnectFromServer();
        return;
    }

    const QString host = m_hostEdit->text().trimmed();
    if (host.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("无法连接"),
                             QStringLiteral("请填写服务器地址"));
        return;
    }

    QString reason;
    const QString name = m_nameEdit->text().trimmed();
    if (!protocol::isValidName(name, &reason)) {
        QMessageBox::warning(this, QStringLiteral("昵称不合法"), reason);
        m_nameEdit->setFocus();
        return;
    }

    m_everConnected = false;
    m_client->connectToServer(host, static_cast<quint16>(m_portSpin->value()), name);
    setWindowTitle(QStringLiteral("聊天室客户端 - %1").arg(name));
}

void ClientWindow::sendMessage()
{
    const QString text = m_inputEdit->text().trimmed();
    if (text.isEmpty())
        return;
    if (text.size() > protocol::kMaxTextLength) {
        QMessageBox::warning(this, QStringLiteral("消息过长"),
                             QStringLiteral("单条消息不能超过 %1 个字符")
                                 .arg(protocol::kMaxTextLength));
        return;
    }

    if (m_targetCombo->currentIndex() <= 0) {
        // 「@昵称 内容」直接发私聊，省去在下拉框里选人
        if (text.startsWith(QLatin1Char('@'))) {
            const int space = text.indexOf(QLatin1Char(' '));
            if (space > 1) {
                const QString to = text.mid(1, space - 1);
                const QString body = text.mid(space + 1).trimmed();
                if (to == m_client->userName()) {
                    QMessageBox::information(this, QStringLiteral("提示"),
                                             QStringLiteral("不能给自己发私聊"));
                    return;
                }
                if (!body.isEmpty()) {
                    m_client->sendPrivate(to, body);
                    m_inputEdit->clear();
                    return;
                }
            }
        }
        m_client->sendChat(text);
    } else {
        m_client->sendPrivate(m_targetCombo->currentText(), text);
    }

    m_inputEdit->clear();
}

void ClientWindow::onStateChanged(const QString &text, bool connected)
{
    m_connected = connected;
    if (connected)
        m_everConnected = true;
    m_toggleButton->setText(connected ? QStringLiteral("断开") : QStringLiteral("连接"));
    m_hostEdit->setEnabled(!connected);
    m_portSpin->setEnabled(!connected);
    m_nameEdit->setEnabled(!connected);

    if (m_client->isLoggedIn()) {
        setStatus(QStringLiteral("● ") + text, QStringLiteral("#1a7f37"));
        m_inputEdit->setFocus(); // 登录成功后光标直接落在输入框
    } else if (connected) {
        setStatus(QStringLiteral("● ") + text, QStringLiteral("#b36b00"));
    } else {
        setStatus(QStringLiteral("● ") + text, kColorSystem);
    }

    if (!connected) {
        // 断开后清空在线列表，避免界面显示已经离线的用户
        m_userList->clear();
        m_targetCombo->clear();
        m_targetCombo->addItem(QStringLiteral("所有人（广播）"));
    }
}

void ClientWindow::onSystemMessage(const QString &text)
{
    appendLine(QStringLiteral("[系统]"), text, kColorSystem);
}

void ClientWindow::onChatMessage(const QString &from, const QString &text, const QString &time)
{
    const bool isSelf = (from == m_client->userName());
    const QString who = QStringLiteral("<b style=\"color:%1;\">%2</b>")
                            .arg(isSelf ? kColorSelf : kColorNormal, from.toHtmlEscaped());
    appendHtml(QStringLiteral("<span style=\"color:#8a8a8a;\">%1</span> %2：%3")
                   .arg(time, who, text.toHtmlEscaped()));
}

void ClientWindow::onPrivateMessage(const QString &from, const QString &to,
                                    const QString &text, const QString &time)
{
    appendHtml(QStringLiteral("<span style=\"color:%1;\">[私聊 %2 → %3]</span> "
                              "<span style=\"color:#8a8a8a;\">%4</span> %5")
                   .arg(kColorPrivate, from.toHtmlEscaped(), to.toHtmlEscaped(), time,
                        text.toHtmlEscaped()));
}

void ClientWindow::onUserListChanged(const QStringList &names)
{
    m_userList->clear();
    m_userList->addItems(names);

    // 私聊下拉框跟随用户列表刷新，保留原来选中的对象
    const QString current = m_targetCombo->currentIndex() > 0 ? m_targetCombo->currentText()
                                                             : QString();
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("所有人（广播）"));
    for (const QString &name : names) {
        if (name != m_client->userName())
            m_targetCombo->addItem(name);
    }
    if (!current.isEmpty()) {
        const int index = m_targetCombo->findText(current);
        if (index > 0)
            m_targetCombo->setCurrentIndex(index);
    }

    setStatus(QStringLiteral("● 在线（%1）· 共 %2 人")
                  .arg(m_client->userName())
                  .arg(names.size()),
              QStringLiteral("#1a7f37"));
}

void ClientWindow::onErrorMessage(const QString &text)
{
    appendLine(QStringLiteral("[错误]"), text, kColorError);

    // 只在「一开始就没连上」时弹窗；连上之后断开的情况写在记录里，配合自动重连，
    // 避免连续重连失败时弹窗一个接一个堆积
    if (!m_everConnected)
        QMessageBox::warning(this, QStringLiteral("连接失败"), text);
}

void ClientWindow::onLoginRejected(const QString &reason)
{
    appendLine(QStringLiteral("[错误]"), QStringLiteral("登录被拒绝：%1").arg(reason),
               kColorError);
    QMessageBox::warning(this, QStringLiteral("登录被拒绝"), reason);
    setStatus(QStringLiteral("● 未连接"), kColorSystem);
}

void ClientWindow::onReconnecting(int attempt, int total)
{
    appendLine(QStringLiteral("[系统]"),
               QStringLiteral("连接中断，正在进行第 %1/%2 次自动重连…").arg(attempt).arg(total),
               kColorSystem);
}

void ClientWindow::onReconnectFailed()
{
    setStatus(QStringLiteral("● 未连接"), kColorSystem);
    QMessageBox::warning(this, QStringLiteral("连接中断"),
                         QStringLiteral("与服务器的连接已断开，自动重连未能恢复。\n"
                                        "请确认服务器已启动后点击「连接」重试。"));
}

void ClientWindow::appendHtml(const QString &html)
{
    m_view->append(html);
}

void ClientWindow::appendLine(const QString &prefix, const QString &text, const QString &color)
{
    appendHtml(QStringLiteral("<span style=\"color:%1;\">%2 %3</span>")
                   .arg(color, prefix.toHtmlEscaped(), text.toHtmlEscaped()));
}

void ClientWindow::setStatus(const QString &text, const QString &color)
{
    m_statusLabel->setText(text);
    m_statusLabel->setStyleSheet(QStringLiteral("color:%1;font-weight:bold;").arg(color));
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    m_client->disconnectFromServer();
    QMainWindow::closeEvent(event);
}
