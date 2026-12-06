#ifndef CLIENTWINDOW_H_
#define CLIENTWINDOW_H_

#include <QMainWindow>

class ChatClient;

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTextBrowser;

/*
 * 客户端主界面：负责输入输出，网络相关的动作全部转发给 ChatClient。
 */
class ClientWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ClientWindow(QWidget *parent = nullptr);
    ~ClientWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void toggleConnection();
    void sendMessage();
    void onStateChanged(const QString &text, bool connected);
    void onSystemMessage(const QString &text);
    void onChatMessage(const QString &from, const QString &text, const QString &time);
    void onPrivateMessage(const QString &from, const QString &to, const QString &text,
                          const QString &time);
    void onUserListChanged(const QStringList &names);
    void onErrorMessage(const QString &text);
    void onLoginRejected(const QString &reason);
    void onReconnecting(int attempt, int total);
    void onReconnectFailed();

private:
    void buildUi();
    void appendHtml(const QString &html);
    void appendLine(const QString &prefix, const QString &text, const QString &color);
    void setStatus(const QString &text, const QString &color);

    ChatClient *m_client;

    QLineEdit *m_hostEdit;
    QSpinBox *m_portSpin;
    QLineEdit *m_nameEdit;
    QPushButton *m_toggleButton;
    QLabel *m_statusLabel;
    QListWidget *m_userList;
    QTextBrowser *m_view;
    QComboBox *m_targetCombo;
    QLineEdit *m_inputEdit;
    QPushButton *m_sendButton;

    bool m_connected = false;
    bool m_everConnected = false; // 区分「没连上」和「连上后又断开」
};

#endif // CLIENTWINDOW_H_
