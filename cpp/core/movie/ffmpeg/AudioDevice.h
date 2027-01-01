#pragma once

#include "AEChannelInfo.h"
#include "AEStream.h"
#include "Thread.h"

extern "C" {
#include "libavcodec/avcodec.h"
}

NS_KRMOVIE_BEGIN

typedef struct stDVDAudioFrame DVDAudioFrame;

class CDVDClock;

class CDVDAudio : IAEClockCallback {
public:
    CDVDAudio(CDVDClock *clock);

    ~CDVDAudio();

    // Scripts may set these before the first packet creates the stream, so they
    // are kept here and given to every stream.
    void SetVolume(float volume); // 0 - 1
    float GetVolume() const { return m_volume; }
    void SetPan(float pan); // -1 - 1
    float GetPan() const { return m_pan; }
    // void SetDynamicRangeCompression(long drc);
    // float GetCurrentAttenuation();
    void Pause();

    void Resume();

    bool Create(const DVDAudioFrame &audioframe, AVCodecID codec,
                bool needresampler);

    bool IsValidFormat(const DVDAudioFrame &audioframe);

    void Destroy();

    unsigned int AddPackets(const DVDAudioFrame &audioframe);

    double GetPlayingPts();

    double GetCacheTime();

    double GetCacheTotal(); // returns total amount the audio device
                            // can buffer
    double GetDelay(); // returns the time it takes to play a packet
                       // if we add one at this time
    double GetSyncError();

    void SetSyncErrorCorrection(double correction);

    double GetResampleRatio();

    void SetResampleMode(int mode);

    void Flush();

    void Drain();

    void AbortAddPackets();

    double GetClock() override;

    double GetClockSpeed() override;

    IAEStream *m_pAudioStream;

protected:
    double m_playingPts;
    double m_timeOfPts;
    double m_syncError;
    unsigned int m_syncErrorTime;
    double m_resampleRatio{};
    std::recursive_mutex m_critSection;

    unsigned int m_sampeRate;
    int m_iBitsPerSample;
    bool m_bPassthrough;
    CAEChannelInfo m_channelLayout;
    bool m_bPaused;

    std::atomic_bool m_bAbort{};
    std::atomic<float> m_volume{ 1.0f };
    std::atomic<float> m_pan{ 0.0f };
    CDVDClock *m_pClock;
};
NS_KRMOVIE_END