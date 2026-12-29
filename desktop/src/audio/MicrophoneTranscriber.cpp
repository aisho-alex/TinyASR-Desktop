#include "audio/MicrophoneTranscriber.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace desktop::audio
{
namespace
{
using Clock = std::chrono::steady_clock;

double monotonicClock()
{
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

void clearOutputs(float* const* outputChannelData, int numOutputChannels, int numSamples) noexcept
{
    for (int channel = 0; channel < numOutputChannels; ++channel)
    {
        if (outputChannelData[channel] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[channel], numSamples);
    }
}
} // namespace

MicrophoneTranscriber::MicrophoneTranscriber(const asr::AsrModel& asrModel)
    : juce::Thread("TinyASR microphone streaming"), model(asrModel)
{
    initialisationError = deviceManager.initialiseWithDefaultDevices(0, 1);
    deviceManager.addChangeListener(this);
}

MicrophoneTranscriber::~MicrophoneTranscriber()
{
    deviceManager.removeChangeListener(this);
    abort();
    stopThread();
}

juce::StringArray MicrophoneTranscriber::getInputDeviceNames()
{
    juce::StringArray names;
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (type == nullptr)
        return names;

    type->scanForDevices();
    const auto candidates = type->getDeviceNames(true);
    for (const auto& candidate : candidates)
    {
        std::unique_ptr<juce::AudioIODevice> device(type->createDevice({}, candidate));
        if (device != nullptr && ! device->getInputChannelNames().isEmpty())
            names.add(candidate);
    }
    names.removeDuplicates(false);
    return names;
}

juce::String MicrophoneTranscriber::getInitialisationError() const
{
    return initialisationError;
}

void MicrophoneTranscriber::selectInputDevice(const juce::String& inputDeviceName)
{
    juce::AudioIODeviceType* selectedType = nullptr;
    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        if (type->getDeviceNames(true).contains(inputDeviceName))
        {
            selectedType = type;
            break;
        }
    }

    if (selectedType == nullptr)
        throw asr::AsrError("Микрофон не найден: " + inputDeviceName.toStdString());
    if (deviceManager.getCurrentDeviceTypeObject() != selectedType)
        deviceManager.setCurrentAudioDeviceType(selectedType->getTypeName(), true);

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.inputDeviceName = inputDeviceName;
    setup.outputDeviceName = inputDeviceName;
    std::unique_ptr<juce::AudioIODevice> probe(selectedType->createDevice(inputDeviceName, inputDeviceName));
    const auto inputChannelCount = probe != nullptr ? probe->getInputChannelNames().size() : 0;
    if (inputChannelCount <= 0)
        throw asr::AsrError("У выбранного устройства нет входных каналов");
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange(0, juce::jmin(2, inputChannelCount), true);
    setup.useDefaultOutputChannels = false;
    setup.outputChannels.clear();
    setup.sampleRate = 48'000.0;
    setup.bufferSize = 512;

    const auto error = deviceManager.setAudioDeviceSetup(setup, true);
    if (error.isNotEmpty())
        throw asr::AsrError("Не удалось открыть микрофон: " + error.toStdString());

    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr || device->getActiveInputChannels().countNumberOfSetBits() == 0)
        throw asr::AsrError("У выбранного устройства нет активного входного канала");

    selectedDevice = inputDeviceName;
}

void MicrophoneTranscriber::start(const juce::String& inputDeviceName, std::string selectedLanguage,
                                  asr::StreamingOptions streamingOptions, Callbacks newCallbacks)
{
    if (active.load(std::memory_order_acquire) || isThreadRunning())
        throw asr::AsrError("Микрофонная задача уже запущена");
    if (inputDeviceName.isEmpty())
        throw asr::AsrError("Выберите микрофон");

    deviceManager.removeAudioCallback(this);
    selectInputDevice(inputDeviceName);

    language = std::move(selectedLanguage);
    options = std::move(streamingOptions);
    callbacks = std::move(newCallbacks);
    fifo.reset();
    droppedSamples.store(0, std::memory_order_release);
    rmsLevel.store(0.0F, std::memory_order_release);
    peakLevel.store(0.0F, std::memory_order_release);
    stopRequested.store(false, std::memory_order_release);
    abortRequested.store(false, std::memory_order_release);
    deviceError.store(false, std::memory_order_release);
    active.store(true, std::memory_order_release);
    capturing.store(true, std::memory_order_release);

    if (! startThread())
    {
        active.store(false, std::memory_order_release);
        capturing.store(false, std::memory_order_release);
        throw asr::AsrError("Не удалось запустить streaming thread");
    }

    deviceManager.addAudioCallback(this);
}

void MicrophoneTranscriber::stop() noexcept
{
    if (! active.load(std::memory_order_acquire))
        return;

    stopRequested.store(true, std::memory_order_release);
    capturing.store(false, std::memory_order_release);
    deviceManager.removeAudioCallback(this);
}

void MicrophoneTranscriber::abort() noexcept
{
    abortRequested.store(true, std::memory_order_release);
    stop();
}

bool MicrophoneTranscriber::isActive() const noexcept
{
    return active.load(std::memory_order_acquire);
}

bool MicrophoneTranscriber::isCapturing() const noexcept
{
    return capturing.load(std::memory_order_acquire);
}

float MicrophoneTranscriber::getRmsLevel() const noexcept
{
    return rmsLevel.load(std::memory_order_acquire);
}

float MicrophoneTranscriber::getPeakLevel() const noexcept
{
    return peakLevel.load(std::memory_order_acquire);
}

std::uint64_t MicrophoneTranscriber::getDroppedSampleCount() const noexcept
{
    return droppedSamples.load(std::memory_order_acquire);
}

void MicrophoneTranscriber::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    const auto inputRate = device->getCurrentSampleRate();
    resamplingRatio = inputRate > 0.0 ? inputRate / asr::sampleRate : 1.0;
    bufferCapacity = juce::jmax(1024, device->getCurrentBufferSizeSamples() * 2);
    monoInput.resize(static_cast<std::size_t>(bufferCapacity));
    resampledInput.resize(static_cast<std::size_t>(std::ceil(bufferCapacity / resamplingRatio)) + 16);
    interpolator.reset();
    rmsLevel.store(0.0F, std::memory_order_release);
    peakLevel.store(0.0F, std::memory_order_release);
}

void MicrophoneTranscriber::audioDeviceIOCallbackWithContext(
    const float* const* inputChannelData, int numInputChannels, float* const* outputChannelData,
    int numOutputChannels, int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    clearOutputs(outputChannelData, numOutputChannels, numSamples);
    if (! capturing.load(std::memory_order_acquire) || numInputChannels <= 0 || numSamples <= 0
        || bufferCapacity <= 0)
        return;

    double squareSum = 0.0;
    float peak = 0.0F;
    int processedSamples = 0;

    while (processedSamples < numSamples)
    {
        const auto count = juce::jmin(bufferCapacity, numSamples - processedSamples);
        int channelsUsed = 0;
        std::fill_n(monoInput.begin(), count, 0.0F);

        for (int channel = 0; channel < numInputChannels; ++channel)
        {
            const auto* input = inputChannelData[channel];
            if (input == nullptr)
                continue;

            ++channelsUsed;
            for (int index = 0; index < count; ++index)
                monoInput[static_cast<std::size_t>(index)] += input[processedSamples + index];
        }

        if (channelsUsed == 0)
            return;

        const auto scale = 1.0F / static_cast<float>(channelsUsed);
        for (int index = 0; index < count; ++index)
        {
            auto& sample = monoInput[static_cast<std::size_t>(index)];
            sample *= scale;
            squareSum += static_cast<double>(sample) * sample;
            peak = juce::jmax(peak, std::abs(sample));
        }

        const auto outputCount = static_cast<int>(count / resamplingRatio);
        if (outputCount > 0)
        {
            interpolator.process(resamplingRatio, monoInput.data(), resampledInput.data(), outputCount);
            int start1 = 0;
            int size1 = 0;
            int start2 = 0;
            int size2 = 0;
            fifo.prepareToWrite(outputCount, start1, size1, start2, size2);

            if (size1 > 0)
                std::memcpy(fifoStorage.data() + start1, resampledInput.data(),
                            static_cast<std::size_t>(size1) * sizeof(float));
            if (size2 > 0)
                std::memcpy(fifoStorage.data() + start2, resampledInput.data() + size1,
                            static_cast<std::size_t>(size2) * sizeof(float));

            fifo.finishedWrite(size1 + size2);
            if (size1 + size2 < outputCount)
                droppedSamples.fetch_add(static_cast<std::uint64_t>(outputCount - size1 - size2),
                                         std::memory_order_acq_rel);
        }

        processedSamples += count;
    }

    if (processedSamples > 0)
    {
        rmsLevel.store(static_cast<float>(std::sqrt(squareSum / processedSamples)), std::memory_order_release);
        peakLevel.store(peak, std::memory_order_release);
    }
}

void MicrophoneTranscriber::audioDeviceStopped()
{
    capturing.store(false, std::memory_order_release);
    rmsLevel.store(0.0F, std::memory_order_release);
    peakLevel.store(0.0F, std::memory_order_release);
}

void MicrophoneTranscriber::audioDeviceError(const juce::String&)
{
    deviceError.store(true, std::memory_order_release);
    stopRequested.store(true, std::memory_order_release);
    capturing.store(false, std::memory_order_release);
}

void MicrophoneTranscriber::changeListenerCallback(juce::ChangeBroadcaster*)
{
    if (! active.load(std::memory_order_acquire))
        return;

    if (deviceManager.getCurrentAudioDevice() == nullptr
        || ! getInputDeviceNames().contains(selectedDevice))
        audioDeviceError(juce::String(u8"Микрофон отключён"));
}

void MicrophoneTranscriber::emitEvents(const std::vector<asr::StreamingEvent>& events,
                                       asr::StreamingResultAccumulator& accumulator)
{
    for (const auto& event : events)
    {
        switch (event.type)
        {
            case asr::StreamingEvent::Type::commit:
                if (callbacks.onCommit)
                    callbacks.onCommit(event.words);
                break;
            case asr::StreamingEvent::Type::replace:
                if (callbacks.onReplace)
                    callbacks.onReplace(event.words);
                break;
            case asr::StreamingEvent::Type::partial:
                if (callbacks.onPartial)
                {
                    auto partial = event.open;
                    partial.insert(partial.end(), event.tail.begin(), event.tail.end());
                    callbacks.onPartial(partial);
                }
                break;
            case asr::StreamingEvent::Type::endOfTurn:
                if (callbacks.onEndOfTurn && event.at.has_value())
                    callbacks.onEndOfTurn(*event.at, event.probability.value_or(0.0));
                break;
            case asr::StreamingEvent::Type::unknown:
                break;
        }
        accumulator.apply(event);
    }
}

void MicrophoneTranscriber::run()
{
    MicrophoneOutcome outcome;
    const auto started = Clock::now();

    try
    {
        asr::StreamingResultAccumulator accumulator;
        std::unique_ptr<asr::StreamingSession> session;
        std::unique_ptr<asr::LanguageIdentifier> identifier;
        std::optional<asr::LanguageDetection> detection;
        std::vector<float> detectionAudio;
        std::size_t nextDetectionSamples = 5 * asr::sampleRate;

        if (language == "auto")
        {
            identifier = std::make_unique<asr::LanguageIdentifier>(model.getResources(), 1);
            detectionAudio.reserve(asr::languageDetectionSamples);
        }
        else
        {
            session = std::make_unique<asr::StreamingSession>(model, language, options, monotonicClock);
        }

        const auto pushSession = [&](std::span<const float> pcm)
        {
            if (! pcm.empty())
                emitEvents(session->push(pcm), accumulator);
        };

        const auto detectAndStart = [&]
        {
            detection = identifier->detect(detectionAudio, model.getLanguages());
            session = std::make_unique<asr::StreamingSession>(model, detection->language, options, monotonicClock);
            if (callbacks.onLanguageDetected)
                callbacks.onLanguageDetected(*detection);

            auto buffered = std::move(detectionAudio);
            detectionAudio.clear();
            for (std::size_t offset = 0; offset < buffered.size(); offset += 320)
                pushSession(std::span<const float>(buffered.data() + offset,
                                                   std::min<std::size_t>(320, buffered.size() - offset)));
        };

        const auto processPcm = [&](std::span<const float> pcm)
        {
            if (session != nullptr)
            {
                pushSession(pcm);
                return;
            }

            detectionAudio.insert(detectionAudio.end(), pcm.begin(), pcm.end());
            if (detectionAudio.size() > asr::languageDetectionSamples)
            {
                detectionAudio.erase(detectionAudio.begin(),
                                     detectionAudio.end() - static_cast<std::ptrdiff_t>(asr::languageDetectionSamples));
            }

            if (detectionAudio.size() >= nextDetectionSamples)
            {
                try
                {
                    detectAndStart();
                }
                catch (const asr::SpeechNotFoundError&)
                {
                    nextDetectionSamples = detectionAudio.size() + 2 * asr::sampleRate;
                }
            }
        };

        std::vector<float> pcm(320);
        while (! threadShouldExit())
        {
            int start1 = 0;
            int size1 = 0;
            int start2 = 0;
            int size2 = 0;
            fifo.prepareToRead(static_cast<int>(pcm.size()), start1, size1, start2, size2);
            const auto count = size1 + size2;

            if (count > 0)
            {
                if (size1 > 0)
                    std::memcpy(pcm.data(), fifoStorage.data() + start1,
                                static_cast<std::size_t>(size1) * sizeof(float));
                if (size2 > 0)
                    std::memcpy(pcm.data() + size1, fifoStorage.data() + start2,
                                static_cast<std::size_t>(size2) * sizeof(float));
                fifo.finishedRead(count);
                processPcm(std::span<const float>(pcm.data(), static_cast<std::size_t>(count)));
            }
            else if (stopRequested.load(std::memory_order_acquire))
            {
                break;
            }
            else
            {
                juce::Thread::sleep(2);
            }
        }

        outcome.durationSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        capturing.store(false, std::memory_order_release);
        deviceManager.removeAudioCallback(this);

        if (deviceError.load(std::memory_order_acquire))
            throw asr::AsrError("Ошибка захвата или отключение микрофона");
        if (abortRequested.load(std::memory_order_acquire) || threadShouldExit())
        {
            outcome.completion = MicrophoneCompletion::cancelled;
        }
        else
        {
            if (session == nullptr)
            {
                try
                {
                    detectAndStart();
                }
                catch (const asr::SpeechNotFoundError&)
                {
                    throw asr::AsrError("Речь не обнаружена; язык не удалось определить");
                }
            }

            emitEvents(session->finish(), accumulator);
            outcome.result = accumulator.finish(session->getLanguage(),
                                                detection.has_value()
                                                    ? std::optional<double>(detection->probability)
                                                    : std::nullopt);
            if (outcome.result->words.empty())
                throw asr::AsrError("Речь не обнаружена; запись не добавлена в историю");
            outcome.completion = MicrophoneCompletion::completed;
        }
    }
    catch (const std::exception& error)
    {
        capturing.store(false, std::memory_order_release);
        deviceManager.removeAudioCallback(this);
        outcome.completion = MicrophoneCompletion::failed;
        outcome.error = error.what();
    }
    catch (...)
    {
        capturing.store(false, std::memory_order_release);
        deviceManager.removeAudioCallback(this);
        outcome.completion = MicrophoneCompletion::failed;
        outcome.error = "Неизвестная ошибка микрофонного распознавания";
    }

    active.store(false, std::memory_order_release);
    if (callbacks.onFinished)
    {
        try
        {
            callbacks.onFinished(std::move(outcome));
        }
        catch (...)
        {
        }
    }
}
} // namespace desktop::audio
