#include "../Net/EventLoop.h"
#include "SigServer.h"

int main()
{
    int count = std::thread::hardware_concurrency();
    EventLoop loop(1);
    auto sig_server = SigServer::Create(&loop);
    if(!sig_server->Start("192.168.1.107",6539))
    {
        printf("sig server failed\n");
    }
    else{
        printf("sig server success\n");
    }
    getchar();
    return 0;
}

