project(UdpNatDemo)

add_executable(UdpNatDemo UdpNatDemo.cpp)

if(WIN32)
    target_link_libraries(UdpNatDemo ws2_32)
endif()
