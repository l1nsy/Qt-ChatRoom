#include "serverwindow.h"

#include "chatserver.h"
#include "clientregistry.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QVariant>
#include <QDateTime>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHostAddress>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_server(new ChatServer(this))
    , m_registry(m_server->registry())
{
    buildUi();

    connect(m_registry, &ClientRegistry::logMessage, this, &ServerWindow::appendLog);
    connect(m_registry, &ClientRegistry::userListChanged, this, &ServerWindow::updateUserList);
    connect(m_registry, &ClientRegistry::connectionCountChanged,
            this, &ServerWindow::updateConnectionCount);

    setRunningState(false);
    appendLog(QStringLiteral("程序已就绪，设置端口后点击「启动服务」"));
}

ServerWindow::~ServerWindow() = default;

void ServerWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室服务器"));
    resize(880, 560);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 8);
    root->setSpacing(10);

    // ------- 顶部控制条 -------
    auto *controlBox = new QGroupBox(QStringLiteral("服务控制"), central);
    auto *controlLayout = new QHBoxLayout(controlBox);
    controlLayout->setSpacing(12);

    controlLayout->addWidget(new QLabel(QStringLiteral("监听地址"), controlBox));

    // 默认只监听本机，同机演示不会触发系统防火墙提示；局域网联调时切到全部网卡
    m_addressCombo = new QComboBox(controlBox);
    m_addressCombo->addItem(QStringLiteral("本机 127.0.0.1"),
                            QVariant::fromValue(QHostAddress(QHostAddress::LocalHost)));
    m_addressCombo->addItem(QStringLiteral("全部网卡 0.0.0.0"),
                            QVariant::fromValue(QHostAddress(QHostAddress::Any)));
    m_addressCombo->setFixedWidth(140);
    controlLayout->addWidget(m_addressCombo);

    controlLayout->addWidget(new QLabel(QStringLiteral("监听端口"), controlBox));

    m_portSpin = new QSpinBox(controlBox);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(protocol::kDefaultPort);
    m_portSpin->setFixedWidth(96);
    controlLayout->addWidget(m_portSpin);

    m_toggleButton = new QPushButton(QStringLiteral("启动服务"), controlBox);
    m_toggleButton->setFixedWidth(110);
    m_toggleButton->setDefault(true);
    m_toggleButton->setShortcut(QKeySequence(Qt::Key_F5));
    m_toggleButton->setToolTip(QStringLiteral("F5 启动/停止监听"));
    controlLayout->addWidget(m_toggleButton);

    controlLayout->addSpacing(16);
    m_stateLabel = new QLabel(controlBox);
    m_stateLabel->setMinimumWidth(180);
    controlLayout->addWidget(m_stateLabel);

    controlLayout->addStretch(1);
    m_countLabel = new QLabel(QStringLiteral("在线 0 人 · 连接 0"), controlBox);
    controlLayout->addWidget(m_countLabel);

    root->addWidget(controlBox);

    // ------- 中部：用户列表 + 日志 -------
    auto *splitter = new QSplitter(Qt::Horizontal, central);

    auto *userBox = new QGroupBox(QStringLiteral("在线用户"), splitter);
    auto *userLayout = new QVBoxLayout(userBox);
    m_userList = new QListWidget(userBox);
    m_userList->setSelectionMode(QAbstractItemView::NoSelection);
    m_userList->setFocusPolicy(Qt::NoFocus);
    userLayout->addWidget(m_userList);

    auto *logBox = new QGroupBox(QStringLiteral("服务器日志"), splitter);
    auto *logLayout = new QVBoxLayout(logBox);
    m_logView = new QPlainTextEdit(logBox);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(2000); // 只保留最近 2000 行，长时间运行也不会卡
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(9);
    m_logView->setFont(mono);
    logLayout->addWidget(m_logView);

    splitter->addWidget(userBox);
    splitter->addWidget(logBox);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    root->addWidget(splitter, 1);

    setCentralWidget(central);

    statusBar()->showMessage(QStringLiteral("24软件4班  林舒怡  2024414290419"));

    connect(m_toggleButton, &QPushButton::clicked, this, &ServerWindow::toggleServer);
}

void ServerWindow::toggleServer()
{
    if (m_server->isListening()) {
        m_toggleButton->setEnabled(false);
        m_server->stopServer();
        setRunningState(false);
        m_toggleButton->setEnabled(true);
        return;
    }

    QString error;
    const quint16 port = static_cast<quint16>(m_portSpin->value());
    const auto address = m_addressCombo->currentData().value<QHostAddress>();
    if (!m_server->startServer(port, address, &error)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"), error);
        appendLog(error);
        return;
    }

    setRunningState(true);
}

void ServerWindow::setRunningState(bool running)
{
    m_toggleButton->setText(running ? QStringLiteral("停止服务")
                                    : QStringLiteral("启动服务"));
    m_portSpin->setEnabled(!running);
    m_addressCombo->setEnabled(!running);

    if (running) {
        m_stateLabel->setText(QStringLiteral("● 监听中 %1:%2")
                                  .arg(m_addressCombo->currentData().value<QHostAddress>().toString())
                                  .arg(m_portSpin->value()));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#1a7f37;font-weight:bold;"));
    } else {
        m_stateLabel->setText(QStringLiteral("● 未启动"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#8a8a8a;font-weight:bold;"));
        m_connections = 0;
        m_countLabel->setText(QStringLiteral("在线 0 人 · 连接 0"));
        m_userList->clear();
    }
}

void ServerWindow::appendLog(const QString &text)
{
    m_logView->appendPlainText(QStringLiteral("[%1] %2").arg(protocol::timeStamp(), text));
}

void ServerWindow::updateUserList(const QStringList &names)
{
    m_userList->clear();
    m_userList->addItems(names);
    updateConnectionCount(m_connections);
}

void ServerWindow::updateConnectionCount(int count)
{
    // 同时显示已登录人数和套接字连接数：登录前的连接只占后者，
    // 出现「在线 2 人 · 连接 3」说明还有一个连接没完成登录
    m_connections = count;
    m_countLabel->setText(QStringLiteral("在线 %1 人 · 连接 %2")
                              .arg(m_userList->count())
                              .arg(count));
}

void ServerWindow::showAbout()
{
    QMessageBox::information(this, QStringLiteral("关于"),
                             QStringLiteral("多线程聊天室服务器\nQt 6.11.2 / QTcpServer + QThreadPool"));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    if (m_server->isListening())
        m_server->stopServer();
    QMainWindow::closeEvent(event);
}
