#ifndef PROCESS_USAGE_H
#define PROCESS_USAGE_H

#include <QJsonObject>
#include <QString>
#include <memory>

// What this process and the programs it runs use, for the "stats" event of the servers
class ProcessUsage {
public:
    // Device: name of the GPU, empty without one
    explicit ProcessUsage(const QString& device);
    ~ProcessUsage();

    QJsonObject measure() const;  // Leaves out what this system doesn't tell

private:
    struct Gpu;
    std::unique_ptr<Gpu> m_gpu;
};

#endif // PROCESS_USAGE_H
