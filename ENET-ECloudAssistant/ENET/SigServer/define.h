#include <cstdint>
#include <array>
#include <string>

//需要1字节对齐
#pragma pack(push,1)


//cmd命令
enum Cmd : uint16_t
{
    JOIN = 5,
    OBTAINSTREAM,
    CREATESTREAM,
    PLAYSTREAM,
    DELETESTREAM,
    MOUSE,
    MOUSEMOVE,
    KEY,
    WHEEL,
    FILE_BEGIN,
    FILE_BEGIN_ACK,
    FILE_CHUNK,
    FILE_CHUNK_ACK,
    FILE_END,
    FILE_END_ACK,
};

//应答
enum ResultCode
{
    SUCCESSFUL,
    ERROR,
    REQUEST_TIMEOUT ,
    ALREADY_REDISTERED ,
    USER_DISAPPEAR,
    ALREADY_LOGIN,
    VERFICATE_FAILED,
};

//客户端状态
enum RoleState
{
    IDLE, //说明客户端已经创建房间，而且没有去拉流也没有推流
    NONE, //S=说明当前客户端没有创建房间
    CLOSE,//客户端断开连接
    PULLER,//客户端进入拉流模式
    PUSHER,//客户端开始推流
};

struct packet_head
{
    packet_head():len(-1),cmd(-1){}
    uint16_t len;
    uint16_t cmd;
};

//包体
//创建房间
struct Join_body : public packet_head
{
    Join_body() : packet_head()
    {
        cmd = JOIN;
        len = sizeof(Join_body);
        id.fill('\0');
    }
    void SetId(const std::string& str)
    {
        str.copy(id.data(),id.size(),0);
    }
    std::string GetId()
    {
        return std::string(id.data());
    }
    std::array<char,10> id;
};
//创建房间应答
struct JoinReply_body : public packet_head
{
    JoinReply_body() : packet_head()
    {
        cmd = JOIN;
        len = sizeof(JoinReply_body);
        result = ERROR;
    }
    //设置结果
    void SetCode(const ResultCode code)
    {
        result = code;
    }
    ResultCode result;
};
//获取流
struct ObtainStream_body : public packet_head
{
    ObtainStream_body() : packet_head()
    {
        cmd = OBTAINSTREAM;
        len = sizeof(ObtainStream_body);
        id.fill('\0');
    }
    void SetId(const std::string& str)
    {
        str.copy(id.data(),id.size(),0);
    }
    std::string GetId()
    {
        return std::string(id.data());
    }
    std::array<char,10> id;
};
//获取流应答
struct ObtainStreamReply_body : public packet_head
{
    ObtainStreamReply_body() : packet_head()
    {
        cmd = OBTAINSTREAM;
        len = sizeof(ObtainStreamReply_body);
        result = ERROR;
    }
    void SetCode(const ResultCode code)
    {
        result = code;
    }
    ResultCode result;
};
//创建流
struct CreateStream_body : public packet_head
{
    CreateStream_body() : packet_head()
    {
        cmd = CREATESTREAM;
        len = sizeof(CreateStream_body);
    }
};
//创建流应答 流地址和结果
struct CreateStreamReply_body : public packet_head
{
    CreateStreamReply_body() : packet_head()
    {
        cmd = CREATESTREAM;
        len = sizeof(CreateStreamReply_body);
        result = ERROR;
        streamAddres.fill('\0');
    }
    void SetstreamAddres(const std::string& str)
    {
        str.copy(streamAddres.data(),streamAddres.size(),0);
    }
    std::string GetstreamAddres()
    {
        return std::string(streamAddres.data());
    }
    void SetCode(const ResultCode code)
    {
        result = code;
    }
    ResultCode result;
    std::array<char,70> streamAddres;  
};

//播放流 提供播放流地址
struct PlayStream_body : public packet_head
{
    PlayStream_body() : packet_head()
    {
        cmd = PLAYSTREAM;
        len = sizeof(PlayStream_body);
        result = ERROR;
        streamAddres.fill('\0');
    }
    void SetstreamAddres(const std::string& str)
    {
        str.copy(streamAddres.data(),streamAddres.size(),0);
    }
    std::string GetstreamAddres()
    {
        return std::string(streamAddres.data());
    }
    void SetCode(const ResultCode code)
    {
        result = code;
    }
    ResultCode result;
    std::array<char,70> streamAddres;  
};

struct PlayStreamReplay_body : public packet_head
{
    PlayStreamReplay_body() : packet_head()
    {
        cmd = PLAYSTREAM;
        len = sizeof(PlayStreamReplay_body);
        result = ERROR;
    }
    void SetCode(const ResultCode code)
    {
        result = code;
    }
    ResultCode result;
};

struct DeleteStream_body : public packet_head
{
    DeleteStream_body():packet_head()
    {
        cmd = DELETESTREAM;
        streamCount = -1;
        len = sizeof(DeleteStream_body);
    }
    void SetStreamCount(const int count)
    {
        streamCount = count;
    }
    int streamCount;//推流的时候，如果发现拉流数量为0,我们就需要停止推流，如果流数量不为0，就说明还有客户端连接，不能停止推流
};

//鼠标键盘信息
enum MouseType : uint8_t
{
    NoButton = 0,
    LeftButton = 1,
    RightButton = 2,
    MiddleButton = 4,
    XButton1 = 8,
    XButton2 = 16,
};

//鼠标键盘按下还是松开
enum MouseKeyType : uint8_t
{
    PRESS,
    RELESE,
};

//键盘消息
struct Key_body : public packet_head
{
    Key_body():packet_head(){
        cmd = KEY;
        len = sizeof(Key_body);
    }
    //键值和类型
    uint16_t key;
    MouseKeyType type;
};

//滚轮消息
struct Wheel_body : public packet_head
{
    Wheel_body():packet_head(){
        cmd = WHEEL;
        len = sizeof(Wheel_body);
    }
    //值
    uint8_t wheel;
};

//鼠标移动
struct MouseMove_body : public packet_head
{
    MouseMove_body():packet_head(){
        cmd = MOUSEMOVE;
        len = sizeof(MouseMove_body);
    }
    //需要x,y比值
    uint8_t xl_ratio;
    uint8_t xr_ratio;
    uint8_t yl_ratio;
    uint8_t yr_ratio;
};

struct Mouse_body : public packet_head
{
    Mouse_body():packet_head()
    {
        cmd = MOUSE;
        len = sizeof(Mouse_body);
    }
    MouseKeyType type;
    MouseType mouseType;
};

static const uint16_t FILE_MAGIC = 0xFEFF;
static const uint32_t FILE_CHUNK_BYTES = 32 * 1024;

struct FileBegin_body : public packet_head
{
    FileBegin_body() : packet_head()
    {
        cmd = FILE_BEGIN;
        len = sizeof(FileBegin_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        totalSize = 0;
        chunkSize = FILE_CHUNK_BYTES;
        fileChecksum = 0;
        checksum = 0;
        fileName.fill('\0');
    }
    uint16_t magic;
    uint32_t sessionId;
    uint64_t totalSize;
    uint32_t chunkSize;
    std::array<char, 260> fileName;
    uint32_t fileChecksum;
    uint32_t checksum;
};

struct FileBeginAck_body : public packet_head
{
    FileBeginAck_body() : packet_head()
    {
        cmd = FILE_BEGIN_ACK;
        len = sizeof(FileBeginAck_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        accept = 0;
        resumeOffset = 0;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    uint8_t accept;
    uint64_t resumeOffset;
    uint32_t checksum;
};

struct FileChunk_body : public packet_head
{
    FileChunk_body() : packet_head()
    {
        cmd = FILE_CHUNK;
        len = sizeof(FileChunk_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        chunkIndex = 0;
        offset = 0;
        payloadSize = 0;
        payloadChecksum = 0;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    uint32_t chunkIndex;
    uint64_t offset;
    uint32_t payloadSize;
    uint32_t payloadChecksum;
    uint32_t checksum;
};

struct FileChunkAck_body : public packet_head
{
    FileChunkAck_body() : packet_head()
    {
        cmd = FILE_CHUNK_ACK;
        len = sizeof(FileChunkAck_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        nextOffset = 0;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    uint64_t nextOffset;
    uint32_t checksum;
};

struct FileEnd_body : public packet_head
{
    FileEnd_body() : packet_head()
    {
        cmd = FILE_END;
        len = sizeof(FileEnd_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        fileChecksum = 0;
        totalSize = 0;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    uint32_t fileChecksum;
    uint64_t totalSize;
    uint32_t checksum;
};

struct FileEndAck_body : public packet_head
{
    FileEndAck_body() : packet_head()
    {
        cmd = FILE_END_ACK;
        len = sizeof(FileEndAck_body);
        magic = FILE_MAGIC;
        sessionId = 0;
        result = ERROR;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    ResultCode result;
    uint32_t checksum;
};

#pragma pack(pop)
