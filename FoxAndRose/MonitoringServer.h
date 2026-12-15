#pragma once
#include <memory>
#include <string>

// Worker thread serves immutable JSON snapshots; game objects remain on the game thread.
class MonitoringServer
{
public:
    MonitoringServer();
    ~MonitoringServer();
    bool Start();
    void Publish(std::string json);
    void Stop();

private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
