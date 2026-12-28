#pragma once

#include "record_helper.h"

namespace Zalos::Core::Platform::Record {

std::unique_ptr<Sound> openSystemSound();
std::unique_ptr<Sound> openMicrophone();

class Mixer {
public:
    explicit Mixer(size_t tracks) : m_next(tracks, 0) {}

    void add(size_t track, qint64 frame, const QByteArray& pcm);
    QByteArray take(qint64 upTo);
    qint64 taken() const { return m_taken; }

private:
    std::vector<qint32> m_sum;
    std::vector<qint64> m_next;
    qint64 m_taken{0};
};

}
