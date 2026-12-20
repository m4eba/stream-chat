#ifndef FIRST_TIMESTAMP_H
#define FIRST_TIMESTAMP_H

#include <QByteArray>
#include <optional>

// When the picture and sound in this data begin, in the stream's own time
std::optional<double> firstTimestamp(const QByteArray& data);

#endif // FIRST_TIMESTAMP_H
