#include "model_stats.h"
#include <QElapsedTimer>
#include <QtMath>
#include <algorithm>

namespace {
// Sound comes in pieces of some seconds, so the load of single seconds only jumps up and down
constexpr qint64 LOAD_SPAN = 4000;
}

qint64 ModelStats::now()
{
    static const QElapsedTimer timer = [] {
        QElapsedTimer started;
        started.start();
        return started;
    }();
    return timer.elapsed();
}

void ModelStats::Series::add(double value, qint64 time)
{
    while (!m_samples.isEmpty() && m_samples.first().time < time - KEPT) m_samples.removeFirst();
    m_samples.append({time, value});
}

QList<ModelStats::Sample> ModelStats::Series::samples(qint64 time) const
{
    QList<Sample> recent = m_samples;
    recent.removeIf([time](const Sample& sample) { return sample.time < time - KEPT; });
    return recent;
}

std::optional<double> ModelStats::Series::percentile(double share, qint64 time) const
{
    QList<double> values;
    for (const Sample& sample : samples(time)) values.append(sample.value);
    if (values.isEmpty()) return std::nullopt;
    std::sort(values.begin(), values.end());
    return values[qBound(0, qCeil(share * double(values.size())) - 1, int(values.size()) - 1)];
}

void ModelStats::start(const QJsonObject& ready, qint64 time)
{
    *this = {};
    m_started = time;
    m_device = ready["device"].toString();
    m_gpuShare = ready["gpuShare"].toDouble();
}

void ModelStats::addStats(const QJsonObject& stats, qint64 time)
{
    const Counters counters{time, stats["busy"].toInteger(), stats["done"].toInteger(),
                            stats["cpu"].toInteger()};
    m_waiting = stats["waiting"].toInteger();
    m_memory = {stats["memory"].toInteger(), stats["fileMemory"].toInteger(), stats["gpuMemory"].toInteger()};
    m_gpuMemoryUsed = stats["gpuMemoryUsed"].toInteger();
    m_gpuMemoryTotal = stats["gpuMemoryTotal"].toInteger();

    while (!m_counters.isEmpty() && m_counters.first().time < time - KEPT) m_counters.removeFirst();
    while (!m_load.isEmpty() && m_load.first().time < time - KEPT) m_load.removeFirst();
    m_counters.append(counters);
    if (const std::optional<double> load = averageLoad(LOAD_SPAN)) m_load.append({time, *load});
}

std::optional<double> ModelStats::average(qint64 Counters::*milliseconds, qint64 span) const
{
    if (m_counters.isEmpty()) return std::nullopt;
    const Counters& last = m_counters.last();
    const auto first = std::find_if(m_counters.begin(), m_counters.end(),
                                    [&](const Counters& counters) { return counters.time >= last.time - span; });
    if (first->time == last.time) return std::nullopt;
    return double(last.*milliseconds - (*first).*milliseconds) / double(last.time - first->time);
}

std::optional<double> ModelStats::averageLoad(qint64 span) const
{
    const std::optional<double> load = average(&Counters::busy, span);
    return load ? std::optional(qBound(0.0, *load, 1.0)) : std::nullopt;
}

std::optional<double> ModelStats::speed() const
{
    if (m_counters.isEmpty()) return std::nullopt;
    const qint64 busy = m_counters.last().busy - m_counters.first().busy;
    const qint64 done = m_counters.last().done - m_counters.first().done;
    if (busy <= 0 || done <= 0) return std::nullopt;
    return double(done) * 1000 / double(busy);
}

std::optional<double> ModelStats::cpuLoad(qint64 span) const
{
    if (m_counters.isEmpty() || m_counters.last().cpu == 0) return std::nullopt;
    return average(&Counters::cpu, span);
}
