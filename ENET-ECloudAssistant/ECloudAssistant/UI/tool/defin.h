#ifndef DEFIN_H
#define DEFIN_H
#include <cstdint>
#include <string>
#include <array>

#pragma pack(push,1)
enum Cmd : uint16_t
{
    Minotor,
    ERROR_,
    Login,
    Register,
    Destory,
    JOIN,
    OBTAINSTREAM,
    CREATESTREAM,
    PLAYSTREAM,
    DELETESTREAM,
    MOUSE,
    MOUSEMOVE,
    KEY,
    WHEEL,
    CMD_FILE_BEGIN,
    CMD_FILE_BEGIN_ACK,
    CMD_FILE_CHUNK,
    CMD_FILE_CHUNK_ACK,
    CMD_FILE_END,
    CMD_FILE_END_ACK,
};

enum ResultCode
{
    S_OK_ = 0,
    SERVER_ERROR ,
    REQUEST_TIMEOUT ,
    ALREADY_REDISTERED ,
    USER_DISAPPEAR,
    ALREADY_LOGIN,
    VERFICATE_FAILED,
};

struct packet_head {
    packet_head()
        :len(-1)
        , cmd(-1) {}
    uint16_t len;
    uint16_t cmd;
};

struct Login_Info : public packet_head
{
    Login_Info():packet_head()
    {
        cmd = Login;
        len = sizeof(Login_Info);
        timestamp = -1;
    }
    uint64_t timestamp;
};

//登录应答
struct LoginReply : public packet_head
{
    LoginReply():packet_head()
    {
        cmd = Login;  //如果请求超时，将这个cmd置为ERROR
        len = sizeof(LoginReply);
        port = -1;
        ip.fill('\0');
    }
    uint16_t port;
    std::array<char,16> ip;
};

struct UserRegister : public packet_head
{
    UserRegister():packet_head()
    {
        cmd = Register;
        len = sizeof(UserRegister);
    }
    void SetCode(const std::string& str)
    {
        str.copy(code.data(),code.size(),0);
    }
    std::string GetCode()
    {
        return std::string(code.data());
    }
    void SetName(const std::string& str)
    {
        str.copy(name.data(),name.size(),0);
    }
    std::string GetName()
    {
        return std::string(name.data());
    }
    void SetCount(const std::string& str)
    {
        str.copy(count.data(),count.size(),0);
    }
    std::string GetCount()
    {
        return std::string(count.data());
    }
    void SetPasswd(const std::string& str)
    {
        str.copy(passwd.data(),passwd.size(),0);
    }
    std::string GetPasswd()
    {
        return std::string(passwd.data());
    }
    std::array<char,20> code;
    std::array<char,20> name;
    std::array<char,12> count;
    std::array<char,20> passwd;
    uint64_t timestamp;
};

struct UserLogin : public packet_head
{
    UserLogin():packet_head()
    {
        cmd = Login;
        len = sizeof(UserLogin);
    }
    void SetCode(const std::string& str)
    {
        str.copy(code.data(),code.size(),0);
    }
    std::string GetCode()
    {
        return std::string(code.data());
    }
    void SetCount(const std::string& str)
    {
        str.copy(count.data(),count.size(),0);
    }
    std::string GetCount()
    {
        return std::string(count.data());
    }
    void SetPasswd(const std::string& str)
    {
        str.copy(passwd.data(),passwd.size(),0);
    }
    std::string GetPasswd()
    {
        return std::string(passwd.data());
    }
    std::array<char,20> code;
    std::array<char,12> count;
    std::array<char,33> passwd; //Md5
    uint64_t timestamp;
};

struct RegisterResult : public packet_head
{
    RegisterResult():packet_head()
    {
        cmd = Register;
        len = sizeof(RegisterResult);
    }
    ResultCode resultCode;
};

struct LoginResult : public packet_head
{
    LoginResult() : packet_head()
    {
        cmd = Login;
        len = sizeof(LoginResult);
    }
    void SetIp(const std::string& str)
    {
        str.copy(ctrSvrIp.data(),ctrSvrIp.size(),0);
    }
    std::string GetIp()
    {
        return std::string(ctrSvrIp.data());
    }
    ResultCode resultCode;
    uint16_t port;
    std::array<char, 16> ctrSvrIp;
};

struct UserDestory : public packet_head
{
    UserDestory(): packet_head()
    {
        cmd = Destory;
        len = sizeof(UserDestory);
    }
    void SeCode(const std::string& str)
    {
        str.copy(code.data(),code.size(),0);
    }
    std::string GetCode()
    {
        return std::string(code.data());
    }
    std::array<char,20> code;
};

struct Monitor_body : public packet_head {
    Monitor_body()
        :packet_head()
    {
        cmd = Minotor;
        len = sizeof(Monitor_body);
        ip.fill('\0');
    }
    void SetIp(const std::string& str)
    {
        str.copy(ip.data(), ip.size(), 0);
    }
    std::string GetIp()
    {
        return std::string(ip.data());
    }
    uint8_t mem;
    std::array<char, 16> ip;
    uint16_t port;
};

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
        result = SERVER_ERROR;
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
        result = SERVER_ERROR;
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
        result = SERVER_ERROR;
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
        result = SERVER_ERROR;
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
        result = SERVER_ERROR;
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

enum MouseType : uint8_t
{
    NoButton         = 0,
    LeftButton       = 1,
    RightButton      = 2,
    MiddleButton     = 4,
    XButton1         = 8,
    XButton2         = 16,
};

enum MouseKeyType : uint8_t
{
    PRESS,
    RELEASE
};

struct Key_Body : public packet_head
{
    Key_Body()
        :packet_head()
    {
        cmd = KEY;
        len = sizeof(Key_Body);
    }
    MouseKeyType type;
    uint16_t  key;
};

struct Wheel_Body : public packet_head
{
    Wheel_Body()
        :packet_head()
    {
        cmd = WHEEL;
        len = sizeof(Wheel_Body);
    }
    int8_t wheel;
};

struct MouseMove_Body : public packet_head
{
    MouseMove_Body()
        :packet_head()
    {
        cmd = MOUSEMOVE;
        len = sizeof(MouseMove_Body);
    }
    uint8_t xl_ratio;
    uint8_t xr_ratio;
    uint8_t yl_ratio;
    uint8_t yr_ratio;
};

struct Mouse_Body : public packet_head
{
    Mouse_Body()
        :packet_head()
    {
        cmd = MOUSE;
        len = sizeof(Mouse_Body);
    }
    MouseKeyType type;
    MouseType mouseButtons;
};

static const uint16_t FILE_MAGIC = 0xFEFF;
static const uint32_t FILE_CHUNK_BYTES = 32 * 1024;

struct FileBegin_Body : public packet_head
{
    FileBegin_Body() : packet_head()
    {
        cmd = CMD_FILE_BEGIN;
        len = sizeof(FileBegin_Body);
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

struct FileBeginAck_Body : public packet_head
{
    FileBeginAck_Body() : packet_head()
    {
        cmd = CMD_FILE_BEGIN_ACK;
        len = sizeof(FileBeginAck_Body);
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

struct FileChunk_Body : public packet_head
{
    FileChunk_Body() : packet_head()
    {
        cmd = CMD_FILE_CHUNK;
        len = sizeof(FileChunk_Body);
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

struct FileChunkAck_Body : public packet_head
{
    FileChunkAck_Body() : packet_head()
    {
        cmd = CMD_FILE_CHUNK_ACK;
        len = sizeof(FileChunkAck_Body);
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

struct FileEnd_Body : public packet_head
{
    FileEnd_Body() : packet_head()
    {
        cmd = CMD_FILE_END;
        len = sizeof(FileEnd_Body);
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

struct FileEndAck_Body : public packet_head
{
    FileEndAck_Body() : packet_head()
    {
        cmd = CMD_FILE_END_ACK;
        len = sizeof(FileEndAck_Body);
        magic = FILE_MAGIC;
        sessionId = 0;
        result = SERVER_ERROR;
        checksum = 0;
    }
    uint16_t magic;
    uint32_t sessionId;
    ResultCode result;
    uint32_t checksum;
};

#pragma pack(pop)
#endif // DEFIN_H
