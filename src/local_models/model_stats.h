#ifndef MODEL_STATS_H
#define MODEL_STATS_H

#include <QJsonObject>
#include <QList>
#include <optional>

// What a server did in the last minutes
class ModelStats {
public:
    static constexpr qint64 KEPT = 5 * 60 * 1000;

    struct Sample {
        qint64 time = 0;  // In milliseconds, see now()
        double value = 0;
    };
    // Measurements of the last minutes
    class Series {
    public:
        void add(double value, qint64 time = now());
        QList<Sample> samples(qint64 time = now()) const;
        // The value that this share of the samples doesn't exceed, for example 0.5 for the median
        std::optional<double> percentile(double share, qint64 time = now()) const;

    private:
        QList<Sample> m_samples;
    };

    static qint64 now();  // A clock that never jumps

    // The server's "ready" and "stats" events, see frames.h
    void start(const QJsonObject& ready, qint64 time = now());
    void addStats(const QJsonObject& stats, qint64 time = now());

    const QString& device() const { return m_device; }  // Empty if it never was ready
    double gpuShare() const { return m_gpuShare; }      // Of the model, the rest is on the CPU
    qint64 gpuMemoryUsed() const { return m_gpuMemoryUsed; }    // By all programs, in bytes
    qint64 gpuMemoryTotal() const { return m_gpuMemoryTotal; }  // 0 if it isn't known
    qint64 waiting() const { return m_waiting; }

    // Share of the time that it was working, over the last seconds before each sample
    const QList<Sample>& load() const { return m_load; }
    // Of the last part of it. Empty without measurements
    std::optional<double> averageLoad(qint64 span) const;
    // How much it does in a second of work. Empty if there was none lately
    std::optional<double> speed() const;

    // Of its process, in bytes. 0 if it isn't known
    struct Memory {
        qint64 ram = 0;
        qint64 files = 0;  // Part of it that only is a copy of files, such as the model
        qint64 gpu = 0;
    };
    const Memory& memory() const { return m_memory; }
    // Its CPU time as a share of one core, over the last part of the time
    std::optional<double> cpuLoad(qint64 span) const;
    qint64 started() const { return m_started; }

    // Measured by its client, in seconds
    Series delays;      // Until the result was there
    Series firstWords;  // Speech recognition: until the first words of a phrase were there
    QString problem;    // Why the last request failed
    int results = 0;    // Texts since it was started
    int skips = 0;      // How often it was too slow and left something out

private:
    struct Counters {
        qint64 time = 0;
        qint64 busy = 0;
        qint64 done = 0;
        qint64 cpu = 0;
    };

    // Of a counter for milliseconds, as a share of the time
    std::optional<double> average(qint64 Counters::*milliseconds, qint64 span) const;

    QString m_device;
    double m_gpuShare = 0;
    qint64 m_gpuMemoryUsed = 0;
    qint64 m_gpuMemoryTotal = 0;
    qint64 m_waiting = 0;
    Memory m_memory;
    qint64 m_started = 0;
    QList<Counters> m_counters;
    QList<Sample> m_load;
};

#endif // MODEL_STATS_H
