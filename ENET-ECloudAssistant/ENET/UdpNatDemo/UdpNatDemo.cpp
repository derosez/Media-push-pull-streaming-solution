#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <Ws2tcpip.h>
#include <WinSock2.h>
typedef int socklen_t;
#define CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#define CLOSE_SOCKET close
#endif

namespace {

struct WaitingPeer
{
    std::string name;
    sockaddr_in endpoint;
};

struct PeerState
{
    bool running = true;
    bool matched = false;
    bool established = false;
    std::string remoteName;
    sockaddr_in remoteEndpoint;
};

bool InitSocketEnv()
{
#ifdef _WIN32
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
    return true;
#endif
}

void CleanupSocketEnv()
{
#ifdef _WIN32
    WSACleanup();
#endif
}

int MakeUdpSocket(uint16_t bindPort)
{
    int fd = static_cast<int>(::socket(AF_INET, SOCK_DGRAM, 0));
    if(fd < 0)
    {
        return -1;
    }

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(bindPort);
    if(::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
    {
        CLOSE_SOCKET(fd);
        return -1;
    }
    return fd;
}

bool ParseIpPort(const std::string& ip, uint16_t port, sockaddr_in& out)
{
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    return inet_pton(AF_INET, ip.c_str(), &out.sin_addr) == 1;
}

std::string EndpointToString(const sockaddr_in& addr)
{
    char ip[64] = {0};
    inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip));
    std::ostringstream oss;
    oss << ip << ":" << ntohs(addr.sin_port);
    return oss.str();
}

std::vector<std::string> Split(const std::string& text)
{
    std::istringstream iss(text);
    std::vector<std::string> tokens;
    std::string token;
    while(iss >> token)
    {
        tokens.push_back(token);
    }
    return tokens;
}

bool SendText(int fd, const sockaddr_in& to, const std::string& text)
{
    int ret = static_cast<int>(
        sendto(fd, text.c_str(), static_cast<int>(text.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to)));
    return ret == static_cast<int>(text.size());
}

int RunCoordinator(uint16_t listenPort)
{
    int fd = MakeUdpSocket(listenPort);
    if(fd < 0)
    {
        std::cerr << "Create coordinator UDP socket failed, port=" << listenPort << "\n";
        return 1;
    }

    std::cout << "[Coordinator] listen 0.0.0.0:" << listenPort << "\n";
    std::cout << "Protocol: REG <room> <name>\n";

    std::map<std::string, WaitingPeer> waitingRooms;
    char buf[1500] = {0};
    while(true)
    {
        sockaddr_in from;
        socklen_t fromLen = sizeof(from);
        int n = recvfrom(fd, buf, sizeof(buf) - 1, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if(n <= 0)
        {
            continue;
        }
        buf[n] = '\0';
        std::vector<std::string> tokens = Split(std::string(buf, n));
        if(tokens.size() < 3 || tokens[0] != "REG")
        {
            SendText(fd, from, "ERR bad register format");
            continue;
        }

        const std::string room = tokens[1];
        const std::string name = tokens[2];
        std::cout << "[Coordinator] REG room=" << room << " name=" << name
                  << " endpoint=" << EndpointToString(from) << "\n";

        auto it = waitingRooms.find(room);
        if(it == waitingRooms.end())
        {
            WaitingPeer peer;
            peer.name = name;
            peer.endpoint = from;
            waitingRooms[room] = peer;
            SendText(fd, from, "WAIT " + room);
            continue;
        }

        WaitingPeer other = it->second;
        waitingRooms.erase(it);

        char ipA[64] = {0};
        char ipB[64] = {0};
        inet_ntop(AF_INET, &other.endpoint.sin_addr, ipA, sizeof(ipA));
        inet_ntop(AF_INET, &from.sin_addr, ipB, sizeof(ipB));

        std::string toA = "PEER " + room + " " + name + " " + ipB + " " + std::to_string(ntohs(from.sin_port));
        std::string toB = "PEER " + room + " " + other.name + " " + ipA + " " + std::to_string(ntohs(other.endpoint.sin_port));
        SendText(fd, other.endpoint, toA);
        SendText(fd, from, toB);

        std::cout << "[Coordinator] Match success room=" << room
                  << " A=" << other.name << "(" << EndpointToString(other.endpoint) << ")"
                  << " B=" << name << "(" << EndpointToString(from) << ")\n";
    }
}

int RunPeer(const std::string& serverIp, uint16_t serverPort, const std::string& room, const std::string& name, uint16_t localPort)
{
    int fd = MakeUdpSocket(localPort);
    if(fd < 0)
    {
        std::cerr << "Create peer UDP socket failed\n";
        return 1;
    }

    sockaddr_in serverAddr;
    if(!ParseIpPort(serverIp, serverPort, serverAddr))
    {
        std::cerr << "Invalid server endpoint\n";
        CLOSE_SOCKET(fd);
        return 1;
    }

    PeerState state;
    std::memset(&state.remoteEndpoint, 0, sizeof(state.remoteEndpoint));

    SendText(fd, serverAddr, "REG " + room + " " + name);
    std::cout << "[Peer] register sent -> " << serverIp << ":" << serverPort
              << " room=" << room << " name=" << name << "\n";

    std::thread punchThread([&]() {
        uint32_t seq = 1;
        while(state.running)
        {
            if(state.matched)
            {
                SendText(fd, state.remoteEndpoint, "PUNCH " + name + " " + std::to_string(seq++));
                if(state.established)
                {
                    SendText(fd, state.remoteEndpoint, "KEEP " + name);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    });

    char buf[1500] = {0};
    while(state.running)
    {
        sockaddr_in from;
        socklen_t fromLen = sizeof(from);
        int n = recvfrom(fd, buf, sizeof(buf) - 1, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if(n <= 0)
        {
            continue;
        }
        buf[n] = '\0';
        std::vector<std::string> tokens = Split(std::string(buf, n));
        if(tokens.empty())
        {
            continue;
        }

        if(tokens[0] == "WAIT")
        {
            continue;
        }
        if(tokens[0] == "ERR")
        {
            std::cout << "[Peer] coordinator error: " << std::string(buf, n) << "\n";
            continue;
        }
        if(tokens[0] == "PEER" && tokens.size() >= 5)
        {
            const std::string peerName = tokens[2];
            const std::string peerIp = tokens[3];
            const uint16_t peerPort = static_cast<uint16_t>(std::atoi(tokens[4].c_str()));
            if(!ParseIpPort(peerIp, peerPort, state.remoteEndpoint))
            {
                std::cout << "[Peer] bad peer endpoint: " << peerIp << ":" << peerPort << "\n";
                continue;
            }
            state.remoteName = peerName;
            state.matched = true;
            std::cout << "[Peer] matched with " << peerName << " at " << peerIp << ":" << peerPort << "\n";
            SendText(fd, state.remoteEndpoint, "HELLO " + name);
            continue;
        }

        if(tokens[0] == "PUNCH" || tokens[0] == "HELLO" || tokens[0] == "KEEP")
        {
            if(!state.established)
            {
                state.established = true;
                std::cout << "[Peer] hole punching established with " << EndpointToString(from) << "\n";
            }
            SendText(fd, from, "PONG " + name);
            continue;
        }

        if(tokens[0] == "PONG")
        {
            if(!state.established)
            {
                state.established = true;
                std::cout << "[Peer] hole punching established by PONG from " << EndpointToString(from) << "\n";
            }
            continue;
        }

        std::cout << "[Peer] recv from " << EndpointToString(from) << " msg=" << std::string(buf, n) << "\n";
    }

    state.running = false;
    if(punchThread.joinable())
    {
        punchThread.join();
    }
    CLOSE_SOCKET(fd);
    return 0;
}

void PrintUsage()
{
    std::cout << "Usage:\n";
    std::cout << "  UdpNatDemo coordinator [listen_port]\n";
    std::cout << "  UdpNatDemo peer <server_ip> <server_port> <room> <name> [local_port]\n";
}

} // namespace

int main(int argc, char** argv)
{
    if(argc < 2)
    {
        PrintUsage();
        return 1;
    }

    if(!InitSocketEnv())
    {
        std::cerr << "Init socket env failed\n";
        return 1;
    }

    int ret = 0;
    std::string mode = argv[1];
    if(mode == "coordinator")
    {
        uint16_t port = (argc >= 3) ? static_cast<uint16_t>(std::atoi(argv[2])) : 34780;
        ret = RunCoordinator(port);
    }
    else if(mode == "peer")
    {
        if(argc < 6)
        {
            PrintUsage();
            CleanupSocketEnv();
            return 1;
        }
        const std::string serverIp = argv[2];
        const uint16_t serverPort = static_cast<uint16_t>(std::atoi(argv[3]));
        const std::string room = argv[4];
        const std::string name = argv[5];
        const uint16_t localPort = (argc >= 7) ? static_cast<uint16_t>(std::atoi(argv[6])) : 0;
        ret = RunPeer(serverIp, serverPort, room, name, localPort);
    }
    else
    {
        PrintUsage();
        ret = 1;
    }

    CleanupSocketEnv();
    return ret;
}
