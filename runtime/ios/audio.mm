// SPDX-License-Identifier: GPL-3.0-only
#import <AVFoundation/AVFoundation.h>

#include "audio.h"
#include "pcm_queue.h"

#include <memory>
#include <mutex>

namespace ios_host::audio
{
    namespace
    {
        std::mutex producer;
        std::shared_ptr<PcmQueue> output;

        AVAudioEngine* engine;
        bool sceneActive = false;
        bool interrupted = false;
        bool requested = false;

        void CloseOutput()
        {
            {
                std::lock_guard lock(producer);
                output.reset();
            }
            if (!engine) return;
            [engine stop];
            engine = nil;
            [AVAudioSession.sharedInstance setActive:NO error:nullptr];
        }

        const char* OpenOutput()
        {
            if (engine || !requested || !sceneActive || interrupted) return nullptr;
            AVAudioSession* session = AVAudioSession.sharedInstance;
            auto queue = std::make_shared<PcmQueue>();
            AVAudioEngine* candidate = [AVAudioEngine new];
            AVAudioFormat* format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:apu::pcm::Frequency channels:2];
            if (!format) return "AVAudioEngine rechazó PCM estéreo a 48 kHz";
            if (![session setCategory:AVAudioSessionCategoryAmbient error:nullptr] ||
                ![session setActive:YES error:nullptr]) return "iOS rechazó la sesión de audio";
            AVAudioSourceNode* source = [[AVAudioSourceNode alloc] initWithFormat:format
                renderBlock:^OSStatus(BOOL* silence, const AudioTimeStamp*, AVAudioFrameCount count, AudioBufferList* list) {
                    if (list->mNumberBuffers != 2) return kAudio_ParamError;
                    auto& left = list->mBuffers[0];
                    auto& right = list->mBuffers[1];
                    if (left.mNumberChannels != 1 || right.mNumberChannels != 1 || !left.mData || !right.mData ||
                        count > left.mDataByteSize / sizeof(float) || count > right.mDataByteSize / sizeof(float))
                        return kAudio_ParamError;
                    *silence = queue->Pull(static_cast<float*>(left.mData), static_cast<float*>(right.mData), count) == 0;
                    return noErr;
                }];
            bool started = false;
            @try
            {
                if (source)
                {
                    [candidate attachNode:source];
                    [candidate connect:source to:candidate.mainMixerNode format:format];
                    started = [candidate startAndReturnError:nullptr];
                }
            }
            @catch (NSException*) { started = false; }
            if (!started)
            {
                [session setActive:NO error:nullptr];
                return "AVAudioEngine no pudo iniciar el dispositivo de salida";
            }
            engine = candidate;
            std::lock_guard lock(producer);
            output = std::move(queue);
            return nullptr;
        }
    }

    const char* SetSceneActive(bool active)
    {
        sceneActive = active;
        if (active) return OpenOutput();
        CloseOutput();
        return nullptr;
    }

    const char* SetInterrupted(bool active, bool shouldResume)
    {
        interrupted = active;
        if (active) CloseOutput();
        else if (shouldResume) return OpenOutput();
        else requested = false;
        return nullptr;
    }

    const char* Start()
    {
        if (!sceneActive || interrupted) return "La sesión de audio aún no está disponible";
        requested = true;
        return OpenOutput();
    }

    void Stop()
    {
        requested = false;
        CloseOutput();
    }

    bool IsRunning()
    {
        std::lock_guard lock(producer);
        return bool(output);
    }

    uint32_t QueuedBlocks()
    {
        std::lock_guard lock(producer);
        if (!output) return 0;
        return uint32_t((output->QueuedSamples() + PcmQueue::BlockSamples - 1) / PcmQueue::BlockSamples);
    }

    bool SubmitGuestPcm(std::span<const uint8_t, apu::pcm::FrameBytes> guest)
    {
        std::lock_guard lock(producer);
        if (!output) return false;
        std::array<float, apu::pcm::FrameFloats> frame;
        apu::pcm::Interleave(guest, frame);
        return output->Push(frame);
    }
}
