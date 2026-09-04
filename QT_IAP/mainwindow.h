#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPortInfo>
#include <QSerialPort>
#include <QByteArray>
#include <QTimer>
#include <QTcpSocket>
#include "bootprotocol.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void refreshSerialPorts();

    void toggleSerialPort();
    void selectBinFile();

    /* 建立和断开APP网络升级连接。 */
    void connectTcp();
    void disconnectTcp();

    /* 根据QTcpSocket状态更新连接界面。 */
    void onTcpConnected();
    void onTcpDisconnected();

    /* 显示TCP连接或通信错误。 */
    void onTcpErrorOccurred(QAbstractSocket::SocketError socketError);

    /*tcp收到数据时保存到接收缓存*/
    void onTcpReadyRead();

    /*点击“开始升级”。*/
    void startUpgrade();

    /*根据已经确定的A/B目标，构造并发送START升级帧。*/
    void sendStartFrame();

    /* 协议串口收到数据时调用。*/
    void onSerialReadyRead();

    /*根据currentPacketSequence，从firmwareData截取并发送当前DATA包。*/
    bool sendCurrentDataPacket();

    /*构造并发送END帧。*/
    bool sendEndFrame();

    /*等待STM32应答超时时调用。*/
    void onAckTimeout();

    /* 定时尝试重新连接升级设备。 */
    void attemptTcpReconnect();

    /* TCP持续稳定连接后结束重连流程。 */
    void onStableConnectionTimeout();

private:
    Ui::MainWindow *ui;

    QSerialPort *serialPort;

    /* APP网络升级使用的TCP连接。 */
    QTcpSocket *tcpSocket = nullptr;

    /*保存从BIN文件读取出来的全部固件数据。*/
    QByteArray firmwareData;

    /*串口应答接收缓存。*/
    QByteArray responseBuffer;

    /* TCP可能拆分或合并ACK，需要独立接收缓存。 */
    QByteArray tcpResponseBuffer;

    /*当前正在发送或者等待ACK的DATA包序号。*/
    quint32 currentPacketSequence = 0U;

    /*整个BIN需要发送的DATA总包数。*/
    quint32 totalPacketCount = 0U;

    /*ACK等待定时器，每次发送START、DATA或者END后启动，收到正确ACK/NACK后停止。*/
    QTimer *ackTimer;

    /*网络连接状态*/
    enum class DeviceReconnectState
    {
        Idle,
        WaitingForDisconnect,
        Reconnecting,
        Stabilizing
    };

    DeviceReconnectState deviceReconnectState = DeviceReconnectState::Idle;

    /*重连定时器*/
    QTimer *reconnectTimer = nullptr;

    /*稳定观察定时器*/
    QTimer *stableConnectionTimer = nullptr;

    int reconnectAttemptCount = 0;

    QString reconnectAddress;
    quint16 reconnectPort = 0U;

    static constexpr int ReconnectIntervalMs = 1000;
    static constexpr int StableConnectionMs = 5000;
    static constexpr int MaxReconnectAttempts = 30;

    /*保存当前正在等待应答的完整协议帧，超时以后直接重新发送这一张帧，保证重发内容与第一次完全相同*/
    QByteArray pendingFrame;

    /*当前等待应答的原始请求命令。*/
    quint16 pendingCommand = 0U;

    /*当前协议帧已经重发的次数。*/
    int retryCount = 0;

    /*等待ACK的最长时间，单位毫秒。*/
    static constexpr int StartAckTimeoutMs = 8000;
    static constexpr int DataAckTimeoutMs  = 3000;
    static constexpr int EndAckTimeoutMs   = 5000;

    /*一张协议帧最多重发3次。*/
    static constexpr int MaxRetryCount = 3;

    /* 统一处理UART或TCP收到的升级应答*/
    void processResponse(const BootProtocol::ResponseInfo &response);

    /* 通过当前连接的UART或TCP发送协议帧。 */
    bool writeUpgradeFrame(const QByteArray &frame);

    /* 根据当前协议命令选择ACK等待时间。 */
    int ackTimeoutForCommand(quint16 command) const;
};



#endif // MAINWINDOW_H

