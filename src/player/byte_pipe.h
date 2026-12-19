#ifndef BYTE_PIPE_H
#define BYTE_PIPE_H

#include <QByteArray>
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>

/**
 * Downloaded data on its way to a reader in another thread.
 */
class BytePipe {
public:
    void write(const QByteArray& data)
    {
        if (data.isEmpty()) return;
        {
            std::lock_guard lock(m_mutex);
            if (m_finished) return;  // Closed by the reader
            m_parts.push_back(data);
        }
        m_changed.notify_all();
    }

    // Nothing more will be written
    void finish()
    {
        {
            std::lock_guard lock(m_mutex);
            m_finished = true;
        }
        m_changed.notify_all();
    }

    // Also throws away what hasn't been read
    void close()
    {
        {
            std::lock_guard lock(m_mutex);
            m_finished = true;
            m_parts.clear();
        }
        m_changed.notify_all();
    }

    // Waits for data. Returns 0 at the end
    int read(char* target, int size)
    {
        std::unique_lock lock(m_mutex);
        m_changed.wait(lock, [this] { return m_finished || !m_parts.empty(); });
        if (m_parts.empty()) return 0;

        const QByteArray& part = m_parts.front();
        const int count = std::min(size, int(part.size()) - m_position);
        std::memcpy(target, part.constData() + m_position, count);
        m_position += count;
        if (m_position == part.size()) {
            m_parts.pop_front();
            m_position = 0;
        }
        return count;
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::deque<QByteArray> m_parts;
    int m_position = 0;  // In the first part
    bool m_finished = false;
};

#endif // BYTE_PIPE_H
