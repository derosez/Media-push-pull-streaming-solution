
#include <stdio.h>
#include "LoadBanceServer.h"
#include "../Net/EventLoop.h"
#include "../LoginServer/LoginServer.h"

 // 8523
 //启动负载 登陆服务器
int main()
{
    EventLoop loop(1);
    std::shared_ptr<LoginServer> loginServer = nullptr;
    auto loadServer = LoadBanceServer::Create(&loop);
    if(loadServer->Start("192.168.1.107",8523))
    {
        printf("server start succefful\n");
    }
    else{
        printf("server start failed\n");
    }
    // if(loadServer->Start("192.168.1.107",8523))
    // {
    //     loginServer = LoadBanceServer::Create(&loop);
    //     if(loginServer->Start("192.168.1.107",9867))
    //     {
    //         printf("server start succefful\n");
    //     }
    // }
    getchar();
    return 0;
}