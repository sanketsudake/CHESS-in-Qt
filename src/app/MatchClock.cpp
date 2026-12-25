#include "MatchClock.hpp"

#include <algorithm>

namespace cines {

void MatchClock::reset(Times times, int increment)
{
    running_.reset();
    times_ = times;
    increment_ = increment;
}

void MatchClock::start(chess::Color side)
{
    if (running_ == side)
        return;
    stop();
    running_ = side;
    elapsed_.start();
}

qint64 MatchClock::left(chess::Color side) const
{
    const auto elapsed = running_ == side ? elapsed_.elapsed() : 0;
    return std::max<qint64>(0, times_[static_cast<std::size_t>(side)] - elapsed);
}

Times MatchClock::snapshot() const
{
    return {left(chess::Color::White), left(chess::Color::Black)};
}

void MatchClock::stop()
{
    times_ = snapshot();
    running_.reset();
}

void MatchClock::completeTurn()
{
    if (!running_)
        return;
    const auto index = static_cast<std::size_t>(*running_);
    stop();
    times_[index] += increment_ * 1000;
}

QString MatchClock::display(chess::Color side) const
{
    const auto seconds = (left(side) + 999) / 1000;
    return QStringLiteral("%1:%2")
        .arg(seconds / 60, 2, 10, QChar(u'0'))
        .arg(seconds % 60, 2, 10, QChar(u'0'));
}
} // namespace cines
