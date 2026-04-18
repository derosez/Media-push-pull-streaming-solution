#include "SigConnection.h"
#include "defin.h"
#include <QDebug>
#include <windows.h>
#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

int streamIndex = 1;

namespace {
constexpr int kFileBeginAckTimeoutMs = 2000;
constexpr int kFileChunkAckTimeoutMs = 1500;
constexpr int kFileEndAckTimeoutMs = 2000;
constexpr int kMaxChunkRetry = 5;
constexpr int kMaxEndRetry = 3;

uint32_t Fnv1a(const uint8_t* data, size_t size, uint32_t seed = 2166136261u)
{
    uint32_t hash = seed;
    for(size_t i = 0; i < size; ++i)
    {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

template<typename T>
uint32_t CalcHeaderChecksum(const T& body)
{
    return Fnv1a(reinterpret_cast<const uint8_t*>(&body), sizeof(T) - sizeof(uint32_t));
}

uint32_t CalcFileChecksum(const QString& filePath)
{
    std::ifstream fs(filePath.toStdString(), std::ios::binary);
    if(!fs.is_open())
    {
        return 0;
    }
    std::vector<uint8_t> buf(32 * 1024);
    uint32_t hash = 2166136261u;
    while(fs.good())
    {
        fs.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        std::streamsize n = fs.gcount();
        if(n > 0)
        {
            hash = Fnv1a(buf.data(), static_cast<size_t>(n), hash);
        }
    }
    return hash;
}

QString SafeFileName(const QString& name)
{
    QString s = QFileInfo(name).fileName();
    if(s.isEmpty())
    {
        s = "received.bin";
    }
    s.replace('\\', '_');
    s.replace('/', '_');
    return s;
}
}

SigConnection::SigConnection(TaskScheduler *scheduler, int sockfd, const QString& code,const UserType &type)
    :TcpConnection(scheduler,sockfd)
    ,state_(NONE)
    ,type_(type)
    ,code_(code)
{
    //设置回调函数
    SetReadCallback([this](std::shared_ptr<TcpConnection> conn,BufferReader& buffer){
        return this->OnRead(buffer);
    });
    //关闭回调
    SetCloseCallback([this](std::shared_ptr<TcpConnection> conn){
        return this->OnClose();
    });

    screen_ = QGuiApplication::primaryScreen();
    //连接之后需要去创建房间
    Join();
}

SigConnection::~SigConnection()
{
    quit_ = true;
    fileCv_.notify_all();
    if(fileSendThread_ && fileSendThread_->joinable())
    {
        fileSendThread_->join();
        fileSendThread_.reset();
    }
}

bool SigConnection::OnRead(BufferReader &buffer)
{
    while(buffer.ReadableBytes() > 0)
    {
        HandleMessage(buffer);
    }
    return true;
}

void SigConnection::OnClose()
{
    quit_ = true;
    fileCv_.notify_all();
}

void SigConnection::SetFileSaveDir(const QString &saveDir)
{
    std::lock_guard<std::mutex> lock(fileMutex_);
    fileSaveDir_ = saveDir;
}

bool SigConnection::SendFile(const QString &localPath, const QString &remoteName)
{
    QFileInfo info(localPath);
    if(!info.exists() || !info.isFile())
    {
        if(fileStateCb_)
        {
            fileStateCb_(info.fileName(), 0, 0, true, "本地文件不存在");
        }
        return false;
    }

    std::lock_guard<std::mutex> lock(fileMutex_);
    if(fileSendThread_ && fileSendThread_->joinable())
    {
        if(!sendCtx_.finished)
        {
            if(fileStateCb_)
            {
                fileStateCb_(info.fileName(), 0, info.size(), true, "已有文件任务在发送");
            }
            return false;
        }
        fileSendThread_->join();
        fileSendThread_.reset();
    }

    sendCtx_ = SendFileContext();
    sendCtx_.sessionId = fileSessionSeed_++;
    sendCtx_.localPath = info.absoluteFilePath();
    sendCtx_.remoteName = remoteName.isEmpty() ? info.fileName() : SafeFileName(remoteName);
    sendCtx_.totalSize = static_cast<uint64_t>(info.size());
    sendCtx_.chunkSize = FILE_CHUNK_BYTES;
    sendCtx_.fileChecksum = CalcFileChecksum(sendCtx_.localPath);
    if(sendCtx_.fileChecksum == 0 && sendCtx_.totalSize > 0)
    {
        if(fileStateCb_)
        {
            fileStateCb_(sendCtx_.remoteName, 0, static_cast<qint64>(sendCtx_.totalSize), true, "计算文件校验失败");
        }
        return false;
    }

    FileBegin_Body begin;
    begin.sessionId = sendCtx_.sessionId;
    begin.totalSize = sendCtx_.totalSize;
    begin.chunkSize = sendCtx_.chunkSize;
    begin.fileChecksum = sendCtx_.fileChecksum;
    std::string name = sendCtx_.remoteName.toStdString();
    std::memcpy(begin.fileName.data(), name.c_str(), std::min<size_t>(name.size(), begin.fileName.size() - 1));
    begin.checksum = CalcHeaderChecksum(begin);
    this->Send(reinterpret_cast<const char*>(&begin), begin.len);

    fileSendThread_.reset(new std::thread([this](){
        this->SendFileWorker();
    }));
    return true;
}

void SigConnection::HandleMessage(BufferReader &buffer)
{
    //处理message
    if(buffer.ReadableBytes() < sizeof(packet_head))
    {
        return;
    }
    packet_head* head = (packet_head*)buffer.Peek();
    if(head->len < sizeof(packet_head))
    {
        return;
    }
    if(buffer.ReadableBytes() < head->len)
    {
        return ; //要去返回true,不能返回false
    }
    //数据完整
    switch (head->cmd) {
    case JOIN:
        doJoin(head); //处理创建房间
        break;
    case PLAYSTREAM:
        doPlayStream(head);
        break;
    case CREATESTREAM:
        doCtreatStream(head);
        break;
    case DELETESTREAM:
        doDeleteStream(head);
        break;
    case MOUSE:
        doMouseEvent(head);
        break;
    case MOUSEMOVE:
        doMouseMoveEvent(head);
        break;
    case KEY:
        doKeyEvent(head);
        break;
    case WHEEL:
        doWheelEvent(head);
        break;
    case CMD_FILE_BEGIN:
        doFileBegin(head);
        break;
    case CMD_FILE_BEGIN_ACK:
        doFileBeginAck(head);
        break;
    case CMD_FILE_CHUNK:
        doFileChunk(head);
        break;
    case CMD_FILE_CHUNK_ACK:
        doFileChunkAck(head);
        break;
    case CMD_FILE_END:
        doFileEnd(head);
        break;
    case CMD_FILE_END_ACK:
        doFileEndAck(head);
        break;
    default:
        break;
    }
    //更新bufferr缓冲区
    buffer.Retrieve(head->len);
}

qint32 SigConnection::Join()
{
    //创建房间
    if(state_ != NONE)//当前已经创建房间
    {
        return -1;
    }
    //申请创建房间
    Join_body body;
    if(type_ == CONTROLLED)
    {
        body.SetId(code_.toStdString());//设置识别码，由外部传入
    }
    else//控制端，就需要重新创建一个匿名code
    {
        body.SetId("154564");//设置识别码，由外部传入
    }
    this->Send((const char*)&body,body.len);
    return 0;
}

qint32 SigConnection::obtainStream()
{
    //获取流，由控制端主动发送
    if(state_ == IDLE && type_ == CONTROLLING)
    {
        //获取流
        ObtainStream_body body;
        body.SetId(code_.toStdString());//id就是标识符，每个客户端有一个标识符
        this->Send((const char*)&body,body.len);
        return 0;
    }
    return -1;
}

void SigConnection::doJoin(const packet_head* data)
{
    //处理创建房间
    JoinReply_body* reply = (JoinReply_body*)data;
    if(reply->result == S_OK)
    {
        //更新状态
        state_ = IDLE;
        if(type_ == CONTROLLING)
        {
            //控制端开始申请流
            if(obtainStream() != 0)
            {
                qDebug() << "获取流请求发送失败";
            }
            else
            {
                state_ = PULLER;
                qDebug() << "获取流请求发送成功";
            }
        }
    }
    //如果是控制端 ，创建成功之后，我们需要申请获取流
    //如果是被控端，就不需要处理

}

void SigConnection::doPlayStream(const packet_head* data)
{
    //播放流，控制端来去播放
    if(state_ == PULLER && type_ == CONTROLLING)
    {
        //开始播放流
        PlayStream_body* playStream = (PlayStream_body*)data;
        if(playStream->result == S_OK)
        {
            //需要获取这个流地址
            //通过这个回调函数返回
            qDebug() << "开始播放流";
            if(startStreamCb_)
            {
                startStreamCb_(QString::fromStdString(playStream->GetstreamAddres()));
            }
        }
        else
        {
            qDebug() << "播放流失败";
        }
    }

}

void SigConnection::doCtreatStream(const packet_head* data)
{
    //创建流，由被控端来处理
    if(state_ == IDLE && type_ == CONTROLLED)
    {
        CreateStreamReply_body reply;
        //准备一个流地址
        QString streamAddr = "rtmp://192.168.31.30:1935/live/" + QString::number(++streamIndex);
        //开始推流
        if(startStreamCb_)
        {
            //传到外部，由这个推流器开始推流 ,是否推流成功
            if(startStreamCb_(streamAddr))
            {
                //推流成功
                reply.SetstreamAddres(streamAddr.toStdString());
                reply.SetCode((ResultCode)0);
                //发送
                qDebug() << "streamaddr: " << reply.GetstreamAddres().c_str() << "len: " << reply.len;
                this->Send((const char*)&reply,reply.len);
                state_ = PUSHER;
            }
            else
            {
                //推流失败
                qDebug() << "streamaddr failed: ";
                reply.SetCode(SERVER_ERROR);
                this->Send((const char*)&reply,reply.len);
            }
        }
    }
}

void SigConnection::doDeleteStream(const packet_head* data)
{
    //删除流 如果推流端发现这个拉流数量为0,我们就需要停止推流，如果有一个或者多个拉流端就需要继续推流‘
    DeleteStream_body* body = (DeleteStream_body*)data;
    if(body->streamCount == 0)
    {
        //停止推流
        if(stopStreamCb_)
        {
            stopStreamCb_();
        }
    }
}

void SigConnection::doMouseEvent(const packet_head *data)
{
    //处理鼠标按下松开事件
    Mouse_Body* body = (Mouse_Body*)data;
    DWORD dwFlags = 0;
    if(body->type == PRESS)
    {
        dwFlags |= (body->mouseButtons & MouseType::LeftButton) ? MOUSEEVENTF_LEFTDOWN : 0;
        dwFlags |= (body->mouseButtons & MouseType::RightButton) ? MOUSEEVENTF_RIGHTDOWN : 0;
        dwFlags |= (body->mouseButtons & MouseType::MiddleButton) ? MOUSEEVENTF_MIDDLEDOWN : 0;
    }
    else if(body->type == RELEASE)
    {
        dwFlags |= (body->mouseButtons & MouseType::LeftButton) ? MOUSEEVENTF_LEFTUP : 0;
        dwFlags |= (body->mouseButtons & MouseType::RightButton) ? MOUSEEVENTF_RIGHTUP : 0;
        dwFlags |= (body->mouseButtons & MouseType::MiddleButton) ? MOUSEEVENTF_MIDDLEUP : 0;
    }
    //模拟事件
    if(dwFlags != 0)
    {
        INPUT input = {0};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = dwFlags;
        SendInput(1,&input,sizeof(input));
    }
}

void SigConnection::doMouseMoveEvent(const packet_head *data)
{
    //鼠标移动
    //传来的时候他是一个double 左边和右边，我们需要去组成浮点数，这个值他是一个比值(x/w,y/h),组成一个浮点数，乘上当前这个电脑高/宽，来获取当前的坐标
    MouseMove_Body* body = (MouseMove_Body*)data;
    //获取当前电脑宽高
    double combined_x = (static_cast<double>(body->xl_ratio) + (static_cast<double>(body->xr_ratio) / 100.0f)) / 100.0f;
    double combined_y = (static_cast<double>(body->yl_ratio) + (static_cast<double>(body->yr_ratio) / 100.0f)) / 100.0f;
    int x = static_cast<int>(combined_x * screen_->size().width() / screen_->devicePixelRatio());
    int y = static_cast<int>(combined_y * screen_->size().height() / screen_->devicePixelRatio());
    QCursor::setPos(x,y);
}

void SigConnection::doKeyEvent(const packet_head *data)
{
    //获取键值去模拟
    Key_Body* body = (Key_Body*)data;
    DWORD vk = body->key;
    qDebug() << "key: " << vk;
    INPUT input[1];
    ZeroMemory(input,sizeof(input));
    //操作类型是按下，松开
    int op = body->type ? KEYEVENTF_KEYUP : 0;
    input[0].type = INPUT_KEYBOARD;
    input[0].ki.wVk = vk;
    input[0].ki.dwFlags = op;
    input[0].ki.wScan = MapVirtualKey(vk,0);
    input[0].ki.time = 0;
    input[0].ki.dwExtraInfo = 0;
    SendInput(1,input,sizeof(input));
}

void SigConnection::doWheelEvent(const packet_head *data)
{
    Wheel_Body* body = (Wheel_Body*)data;
    //获取滚轮是向上还是向下滚动
    INPUT input = {0};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = MOUSEEVENTF_WHEEL;
    input.mi.mouseData = body->wheel * 240;
    SendInput(1,&input,sizeof(input));
}

void SigConnection::doFileBegin(const packet_head *data)
{
    if(data->len < sizeof(FileBegin_Body))
    {
        return;
    }
    const FileBegin_Body* body = reinterpret_cast<const FileBegin_Body*>(data);
    if(body->magic != FILE_MAGIC || body->checksum != CalcHeaderChecksum(*body))
    {
        return;
    }

    QDir dir(fileSaveDir_);
    if(!dir.exists())
    {
        dir.mkpath(".");
    }

    const QString fileName = SafeFileName(QString::fromStdString(std::string(body->fileName.data())));
    const QString finalPath = dir.filePath(fileName);
    const QString tempPath = finalPath + ".part";
    uint64_t resumeOffset = 0;

    QFileInfo tempInfo(tempPath);
    if(tempInfo.exists())
    {
        resumeOffset = static_cast<uint64_t>(tempInfo.size());
        if(resumeOffset > body->totalSize)
        {
            resumeOffset = 0;
            std::remove(tempPath.toStdString().c_str());
        }
    }

    RecvFileContext ctx;
    ctx.sessionId = body->sessionId;
    ctx.fileName = fileName;
    ctx.tempPath = tempPath;
    ctx.finalPath = finalPath;
    ctx.totalSize = body->totalSize;
    ctx.recvOffset = resumeOffset;
    ctx.expectedChunkIndex = static_cast<uint32_t>(resumeOffset / body->chunkSize);
    ctx.fileChecksum = body->fileChecksum;

    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        recvFileCtx_[ctx.sessionId] = ctx;
    }

    FileBeginAck_Body ack;
    ack.sessionId = body->sessionId;
    ack.accept = 1;
    ack.resumeOffset = resumeOffset;
    ack.checksum = CalcHeaderChecksum(ack);
    this->Send(reinterpret_cast<const char*>(&ack), ack.len);

    if(fileStateCb_)
    {
        fileStateCb_(fileName, static_cast<qint64>(resumeOffset), static_cast<qint64>(ctx.totalSize), false, "开始接收文件");
    }
}

void SigConnection::doFileBeginAck(const packet_head *data)
{
    if(data->len < sizeof(FileBeginAck_Body))
    {
        return;
    }
    const FileBeginAck_Body* body = reinterpret_cast<const FileBeginAck_Body*>(data);
    if(body->magic != FILE_MAGIC || body->checksum != CalcHeaderChecksum(*body))
    {
        return;
    }

    std::lock_guard<std::mutex> lock(fileMutex_);
    if(sendCtx_.sessionId != body->sessionId)
    {
        return;
    }
    if(body->accept == 0)
    {
        sendCtx_.finished = true;
        sendCtx_.success = false;
    }
    else
    {
        sendCtx_.sentOffset = body->resumeOffset;
        sendCtx_.beginAcked = true;
    }
    fileCv_.notify_all();
}

void SigConnection::doFileChunk(const packet_head *data)
{
    if(data->len < sizeof(FileChunk_Body))
    {
        return;
    }
    const FileChunk_Body* body = reinterpret_cast<const FileChunk_Body*>(data);
    if(body->magic != FILE_MAGIC || body->payloadSize + sizeof(FileChunk_Body) != data->len)
    {
        return;
    }

    const uint8_t* payload = reinterpret_cast<const uint8_t*>(data) + sizeof(FileChunk_Body);
    uint32_t payloadHash = Fnv1a(payload, body->payloadSize);
    if(payloadHash != body->payloadChecksum)
    {
        return;
    }

    FileChunk_Body check = *body;
    check.checksum = 0;
    uint32_t packetHash = Fnv1a(reinterpret_cast<const uint8_t*>(&check), sizeof(check));
    packetHash = Fnv1a(payload, body->payloadSize, packetHash);
    if(packetHash != body->checksum)
    {
        return;
    }

    RecvFileContext ctx;
    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        auto it = recvFileCtx_.find(body->sessionId);
        if(it == recvFileCtx_.end())
        {
            return;
        }
        ctx = it->second;
    }
    if(body->offset != ctx.recvOffset || body->chunkIndex != ctx.expectedChunkIndex)
    {
        FileChunkAck_Body ack;
        ack.sessionId = body->sessionId;
        ack.nextOffset = ctx.recvOffset;
        ack.checksum = CalcHeaderChecksum(ack);
        this->Send(reinterpret_cast<const char*>(&ack), ack.len);
        return;
    }

    std::fstream fs(ctx.tempPath.toStdString(), std::ios::binary | std::ios::in | std::ios::out);
    if(!fs.is_open())
    {
        std::ofstream create(ctx.tempPath.toStdString(), std::ios::binary);
        create.close();
        fs.open(ctx.tempPath.toStdString(), std::ios::binary | std::ios::in | std::ios::out);
    }
    if(!fs.is_open())
    {
        return;
    }

    fs.seekp(static_cast<std::streamoff>(body->offset), std::ios::beg);
    fs.write(reinterpret_cast<const char*>(payload), body->payloadSize);
    fs.flush();
    fs.close();

    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        auto it = recvFileCtx_.find(body->sessionId);
        if(it != recvFileCtx_.end())
        {
            it->second.recvOffset += body->payloadSize;
            it->second.expectedChunkIndex += 1;
            ctx = it->second;
        }
    }

    FileChunkAck_Body ack;
    ack.sessionId = body->sessionId;
    ack.nextOffset = ctx.recvOffset;
    ack.checksum = CalcHeaderChecksum(ack);
    this->Send(reinterpret_cast<const char*>(&ack), ack.len);

    if(fileStateCb_)
    {
        fileStateCb_(ctx.fileName, static_cast<qint64>(ctx.recvOffset), static_cast<qint64>(ctx.totalSize), false, "接收中");
    }
}

void SigConnection::doFileChunkAck(const packet_head *data)
{
    if(data->len < sizeof(FileChunkAck_Body))
    {
        return;
    }
    const FileChunkAck_Body* body = reinterpret_cast<const FileChunkAck_Body*>(data);
    if(body->magic != FILE_MAGIC || body->checksum != CalcHeaderChecksum(*body))
    {
        return;
    }

    std::lock_guard<std::mutex> lock(fileMutex_);
    if(sendCtx_.sessionId != body->sessionId)
    {
        return;
    }
    sendCtx_.sentOffset = body->nextOffset;
    fileCv_.notify_all();
}

void SigConnection::doFileEnd(const packet_head *data)
{
    if(data->len < sizeof(FileEnd_Body))
    {
        return;
    }
    const FileEnd_Body* body = reinterpret_cast<const FileEnd_Body*>(data);
    if(body->magic != FILE_MAGIC || body->checksum != CalcHeaderChecksum(*body))
    {
        return;
    }

    RecvFileContext ctx;
    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        auto it = recvFileCtx_.find(body->sessionId);
        if(it == recvFileCtx_.end())
        {
            return;
        }
        ctx = it->second;
    }

    FileEndAck_Body ack;
    ack.sessionId = body->sessionId;
    if(ctx.recvOffset == ctx.totalSize && CalcFileChecksum(ctx.tempPath) == ctx.fileChecksum)
    {
        std::remove(ctx.finalPath.toStdString().c_str());
        std::rename(ctx.tempPath.toStdString().c_str(), ctx.finalPath.toStdString().c_str());
        ack.result = S_OK_;
        if(fileStateCb_)
        {
            fileStateCb_(ctx.fileName, static_cast<qint64>(ctx.totalSize), static_cast<qint64>(ctx.totalSize), true, "接收完成");
        }
    }
    else
    {
        ack.result = SERVER_ERROR;
        if(fileStateCb_)
        {
            fileStateCb_(ctx.fileName, static_cast<qint64>(ctx.recvOffset), static_cast<qint64>(ctx.totalSize), true, "校验失败");
        }
    }
    ack.checksum = CalcHeaderChecksum(ack);
    this->Send(reinterpret_cast<const char*>(&ack), ack.len);

    std::lock_guard<std::mutex> lock(fileMutex_);
    recvFileCtx_.erase(body->sessionId);
}

void SigConnection::doFileEndAck(const packet_head *data)
{
    if(data->len < sizeof(FileEndAck_Body))
    {
        return;
    }
    const FileEndAck_Body* body = reinterpret_cast<const FileEndAck_Body*>(data);
    if(body->magic != FILE_MAGIC || body->checksum != CalcHeaderChecksum(*body))
    {
        return;
    }

    std::lock_guard<std::mutex> lock(fileMutex_);
    if(sendCtx_.sessionId != body->sessionId)
    {
        return;
    }
    sendCtx_.finished = true;
    sendCtx_.success = (body->result == S_OK_);
    fileCv_.notify_all();
}

void SigConnection::SendFileWorker()
{
    SendFileContext ctx;
    {
        std::unique_lock<std::mutex> lock(fileMutex_);
        fileCv_.wait_for(lock, std::chrono::milliseconds(kFileBeginAckTimeoutMs), [this]{
            return quit_ || sendCtx_.beginAcked || sendCtx_.finished;
        });
        ctx = sendCtx_;
    }

    if(quit_ || ctx.finished || !ctx.beginAcked)
    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        sendCtx_.finished = true;
        sendCtx_.success = false;
        if(fileStateCb_)
        {
            fileStateCb_(ctx.remoteName, static_cast<qint64>(ctx.sentOffset), static_cast<qint64>(ctx.totalSize), true, "等待接收端确认超时");
        }
        return;
    }

    std::ifstream fs(ctx.localPath.toStdString(), std::ios::binary);
    if(!fs.is_open())
    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        sendCtx_.finished = true;
        sendCtx_.success = false;
        if(fileStateCb_)
        {
            fileStateCb_(ctx.remoteName, 0, static_cast<qint64>(ctx.totalSize), true, "打开本地文件失败");
        }
        return;
    }
    fs.seekg(static_cast<std::streamoff>(ctx.sentOffset), std::ios::beg);
    uint64_t currentOffset = ctx.sentOffset;
    uint32_t chunkIndex = static_cast<uint32_t>(ctx.sentOffset / ctx.chunkSize);

    while(!quit_ && currentOffset < ctx.totalSize)
    {
        uint32_t canRead = static_cast<uint32_t>(std::min<uint64_t>(ctx.chunkSize, ctx.totalSize - currentOffset));
        std::vector<uint8_t> payload(canRead);
        fs.read(reinterpret_cast<char*>(payload.data()), static_cast<std::streamsize>(canRead));
        std::streamsize n = fs.gcount();
        if(n <= 0)
        {
            break;
        }
        payload.resize(static_cast<size_t>(n));

        std::vector<char> frame(sizeof(FileChunk_Body) + payload.size());
        FileChunk_Body* body = reinterpret_cast<FileChunk_Body*>(frame.data());
        *body = FileChunk_Body();
        body->len = static_cast<uint16_t>(frame.size());
        body->sessionId = ctx.sessionId;
        body->chunkIndex = chunkIndex;
        body->offset = currentOffset;
        body->payloadSize = static_cast<uint32_t>(payload.size());
        body->payloadChecksum = Fnv1a(payload.data(), payload.size());
        std::memcpy(frame.data() + sizeof(FileChunk_Body), payload.data(), payload.size());
        body->checksum = 0;
        body->checksum = Fnv1a(reinterpret_cast<const uint8_t*>(body), sizeof(FileChunk_Body));
        body->checksum = Fnv1a(payload.data(), payload.size(), body->checksum);
        bool acked = false;
        int retry = 0;
        while(!quit_ && retry < kMaxChunkRetry)
        {
            this->Send(frame.data(), static_cast<uint32_t>(frame.size()));
            uint64_t expectOffset = currentOffset + payload.size();
            {
                std::unique_lock<std::mutex> lock(fileMutex_);
                bool ok = fileCv_.wait_for(lock, std::chrono::milliseconds(kFileChunkAckTimeoutMs), [this, expectOffset]{
                    return quit_ || sendCtx_.finished || sendCtx_.sentOffset >= expectOffset;
                });
                if(ok && sendCtx_.sentOffset >= expectOffset)
                {
                    acked = true;
                    ctx = sendCtx_;
                    break;
                }
                if(sendCtx_.finished)
                {
                    ctx = sendCtx_;
                    break;
                }
            }
            retry++;
        }
        if(!acked)
        {
            std::lock_guard<std::mutex> lock(fileMutex_);
            sendCtx_.finished = true;
            sendCtx_.success = false;
            if(fileStateCb_)
            {
                fileStateCb_(ctx.remoteName, static_cast<qint64>(currentOffset), static_cast<qint64>(ctx.totalSize), true, "分片确认超时，传输中断");
            }
            return;
        }
        currentOffset += payload.size();
        chunkIndex += 1;
        {
            std::lock_guard<std::mutex> lock(fileMutex_);
            sendCtx_.sentOffset = currentOffset;
        }
        if(fileStateCb_)
        {
            fileStateCb_(ctx.remoteName, static_cast<qint64>(currentOffset), static_cast<qint64>(ctx.totalSize), false, "发送中");
        }
    }

    FileEnd_Body end;
    end.sessionId = ctx.sessionId;
    end.fileChecksum = ctx.fileChecksum;
    end.totalSize = ctx.totalSize;
    end.checksum = CalcHeaderChecksum(end);
    bool endAcked = false;
    for(int i = 0; !quit_ && i < kMaxEndRetry; ++i)
    {
        this->Send(reinterpret_cast<const char*>(&end), end.len);
        {
            std::unique_lock<std::mutex> lock(fileMutex_);
            bool ok = fileCv_.wait_for(lock, std::chrono::milliseconds(kFileEndAckTimeoutMs), [this]{
                return quit_ || sendCtx_.finished;
            });
            ctx = sendCtx_;
            if(ok && sendCtx_.finished)
            {
                endAcked = true;
                break;
            }
        }
    }
    if(!endAcked)
    {
        std::lock_guard<std::mutex> lock(fileMutex_);
        sendCtx_.finished = true;
        sendCtx_.success = false;
        ctx = sendCtx_;
    }
    if(fileStateCb_)
    {
        fileStateCb_(ctx.remoteName, static_cast<qint64>(ctx.sentOffset), static_cast<qint64>(ctx.totalSize), true, ctx.success ? "发送完成" : "发送结束但接收端校验失败");
    }
    std::lock_guard<std::mutex> lock(fileMutex_);
    sendCtx_.finished = true;
}
