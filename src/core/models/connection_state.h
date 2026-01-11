#ifndef CONNECTION_STATE_H
#define CONNECTION_STATE_H

#include <QString>

enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Error
};

inline QString connectionStateToString(ConnectionState state) {
    switch (state) {
        case ConnectionState::Disconnected: return "Disconnected";
        case ConnectionState::Connecting: return "Connecting...";
        case ConnectionState::Connected: return "Connected";
        case ConnectionState::Reconnecting: return "Reconnecting...";
        case ConnectionState::Error: return "Error";
    }
    return "Unknown";
}

#endif // CONNECTION_STATE_H
