#include "sync_scanner.h"
#include <QtGlobal>

#ifdef Q_OS_ANDROID
#include "services/sync_manager.h"
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>

namespace {
constexpr const char* ACTIVITY = "com/streamchat/app/SyncScanActivity";

// Only used in Android's UI thread. Qt's event loop stands still while the
// scanner covers the app, so the codes are put together without it.
SyncCodeReader s_reader;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_streamchat_app_SyncScanActivity_reset(JNIEnv*, jclass)
{
    s_reader = SyncCodeReader();
}

// Returns the text to show, or null when everything is there
JNIEXPORT jstring JNICALL
Java_com_streamchat_app_SyncScanActivity_addCode(JNIEnv* env, jclass, jstring code)
{
    const auto toJava = [env](const QString& text) {
        return env->NewString(reinterpret_cast<const jchar*>(text.constData()), jsize(text.size()));
    };
    if (!s_reader.add(QJniObject(code).toString()))
        return toJava("This is not a StreamChat code");
    if (!s_reader.isComplete())
        return toJava(QString("Hold still: %1 of %2 codes").arg(s_reader.received()).arg(s_reader.total()));

    QMetaObject::invokeMethod(SyncManager::instance(), [data = s_reader.data()]() {
        SyncManager::instance()->importData(data);
    }, Qt::QueuedConnection);
    return nullptr;
}

}

bool SyncScanner::open()
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(ACTIVITY, "open", "(Landroid/content/Context;)V", context.object());
    return true;
}
#else
bool SyncScanner::open()
{
    return false;
}
#endif
