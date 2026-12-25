#include "caption_trace.h"
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>

namespace {

struct Trace {
    Trace()
        : file(qEnvironmentVariable("STREAMCHAT_CAPTION_TRACE"))
    {
        if (!file.fileName().isEmpty() && !file.open(QIODevice::WriteOnly | QIODevice::Text))
            qWarning("Can't write the caption trace: %s", qPrintable(file.errorString()));
        since.start();
    }

    QFile file;
    QElapsedTimer since;
    double position = 0;
};

Trace& trace()
{
    static Trace trace;
    return trace;
}

}  // namespace

bool CaptionTrace::isOn()
{
    return trace().file.isOpen();
}

void CaptionTrace::setPosition(double seconds)
{
    trace().position = seconds;
}

void CaptionTrace::write(const QString& step, QJsonObject details)
{
    if (!isOn()) return;
    details["step"] = step;
    details["at"] = trace().since.elapsed();
    details["position"] = trace().position;
    trace().file.write(QJsonDocument(details).toJson(QJsonDocument::Compact) + '\n');
    trace().file.flush();
}
