#ifndef SIGCONNECTION_H
#define SIGCONNECTION_H
#include<functional>
#include "BufferReader.h"
#include "TcpConnection.h"
#include <QtGlobal>
#include <QScreen>
#include <QCursor>
#include "AV_Queue.h"
#include <condition_variable>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

struct packet_head;
class SigConnection : public TcpConnection
{
public:
    enum UserType
    {
        CONTROLLED,//被控端
        CONTROLLING //控制端
    };
    enum State
    {
        NONE,
        IDLE,
        PULLER,
        PUSHER
    };
    SigConnection(TaskScheduler* scheduler, int sockfd,const QString& code,const UserType& type = CONTROLLED);
    virtual ~SigConnection();
    inline bool isIdle(){return state_ == IDLE;}
    inline bool isPusher(){return state_ == PUSHER;}
    inline bool isPuller(){return state_ == PULLER;}
    inline bool isNone(){return state_ == NONE;}
    using StopStreamCallBack = std::function<void()>;
    using StartStreamCallBack = std::function<bool(const QString& streamAddr)>;
    using FileStateCallBack = std::function<void(const QString& fileName, qint64 done, qint64 total, bool finished, const QString& message)>;
    inline void SetStartStreamCallBack(const StartStreamCallBack& cb){startStreamCb_ = cb;}
    inline void SetStopStreamCallBack(const StopStreamCallBack& cb){stopStreamCb_ = cb;}
    inline void SetFileStateCallBack(const FileStateCallBack& cb){fileStateCb_ = cb;}
    bool SendFile(const QString& localPath, const QString& remoteName = QString());
    void SetFileSaveDir(const QString& saveDir);
protected:
    bool OnRead(BufferReader& buffer);
    void OnClose();
    void HandleMessage(BufferReader& buffer);
private:
    qint32 Join();
    qint32 obtainStream();
    void doJoin(const packet_head* data);
    void doPlayStream(const packet_head* data);
    void doCtreatStream(const packet_head* data);
    void doDeleteStream(const packet_head* data);
private:
    void doMouseEvent(const packet_head* data);
    void doMouseMoveEvent(const packet_head* data);
    void doKeyEvent(const packet_head* data);
    void doWheelEvent(const packet_head* data);
    void doFileBegin(const packet_head* data);
    void doFileBeginAck(const packet_head* data);
    void doFileChunk(const packet_head* data);
    void doFileChunkAck(const packet_head* data);
    void doFileEnd(const packet_head* data);
    void doFileEndAck(const packet_head* data);
    void SendFileWorker();
private:
    struct SendFileContext
    {
        uint32_t sessionId = 0;
        QString localPath;
        QString remoteName;
        uint64_t totalSize = 0;
        uint64_t sentOffset = 0;
        uint32_t fileChecksum = 0;
        uint32_t chunkSize = 0;
        uint32_t chunkIndex = 0;
        bool beginAcked = false;
        bool finished = false;
        bool success = false;
    };

    struct RecvFileContext
    {
        uint32_t sessionId = 0;
        QString fileName;
        QString tempPath;
        QString finalPath;
        uint64_t totalSize = 0;
        uint64_t recvOffset = 0;
        uint32_t expectedChunkIndex = 0;
        uint32_t fileChecksum = 0;
    };

    bool quit_ = false;
    State state_;
    QString code_ = "";
    const UserType type_;
    QScreen* screen_ = nullptr;
    StopStreamCallBack stopStreamCb_ = [](){};
    StartStreamCallBack startStreamCb_ = [](const QString&)->bool{return true;};
    FileStateCallBack fileStateCb_ = [](const QString&, qint64, qint64, bool, const QString&){};
    std::unique_ptr<std::thread> eventthread_ = nullptr;
    std::unique_ptr<std::thread> fileSendThread_ = nullptr;
    SendFileContext sendCtx_;
    std::map<uint32_t,RecvFileContext> recvFileCtx_;
    QString fileSaveDir_ = "./downloads";
    std::mutex fileMutex_;
    std::condition_variable fileCv_;
    uint32_t fileSessionSeed_ = 1;
};
#endif // SIGCONNECTION_H
