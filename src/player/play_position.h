#ifndef PLAY_POSITION_H
#define PLAY_POSITION_H

#include <cmath>

/**
 * A moment of a stream. The timestamps of a stream can start anew, for example
 * after an ad. Then a new part begins.
 */
struct PlayPosition {
    int part = -1;
    double seconds = 0;

    bool isValid() const { return part >= 0; }

    // Seconds until another moment of the same part
    double until(const PlayPosition& other) const
    {
        // MPEG-TS timestamps begin at 0 again after 26.5 hours
        constexpr double WRAP = double(1LL << 33) / 90000;
        return std::remainder(other.seconds - seconds, WRAP);
    }
};

#endif // PLAY_POSITION_H
