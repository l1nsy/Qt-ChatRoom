#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QMainWindow>

class ChatServer;
class ClientRegistry;

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

/*
 * 服务器主界面：只负责显示状态和把用户操作转给 ChatServer。
 * 界面线程不参与任何套接字读写。
 */
class ServerWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void toggleServer();
    void appendLog(const QString &text);
    void updateUserList(const QStringList &names);
    void updateConnectionCount(int count);
    void showAbout();

private:
    void buildUi();
    void setRunningState(bool running);

    ChatServer *m_server;
    ClientRegistry *m_registry;

    QComboBox *m_addressCombo;
    QSpinBox *m_portSpin;
    QPushButton *m_toggleButton;
    QLabel *m_stateLabel;
    QLabel *m_countLabel;
    QListWidget *m_userList;
    QPlainTextEdit *m_logView;
    int m_connections = 0;
};

#endif // SERVERWINDOW_H
