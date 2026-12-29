#include "ui/MicrophonePage.h"

namespace
{
juce::String languageName(const std::string& code)
{
    if (code == "ru")
        return juce::String(u8"Русский");
    if (code == "en")
        return juce::String(u8"Английский");
    if (code == "uk")
        return juce::String(u8"Украинский");
    return juce::String::fromUTF8(code.c_str());
}

juce::String formatClock(double seconds)
{
    const auto wholeSeconds = juce::jmax(0, static_cast<int>(seconds));
    return juce::String::formatted("%02d:%02d", wholeSeconds / 60, wholeSeconds % 60);
}
} // namespace

void MicrophonePage::LevelMeter::setLevels(float rms, float peak)
{
    rmsLevel = juce::jlimit(0.0F, 1.0F, rms);
    const auto limitedPeak = juce::jlimit(0.0F, 1.0F, peak);
    peakLevel = juce::jmax(limitedPeak, peakLevel * 0.88F);
    repaint();
}

void MicrophonePage::LevelMeter::paint(juce::Graphics& graphics)
{
    auto area = getLocalBounds().toFloat();
    graphics.setColour(findColour(juce::Label::backgroundColourId).darker(0.25F));
    graphics.fillRoundedRectangle(area, 4.0F);

    const auto rmsWidth = area.getWidth() * std::sqrt(rmsLevel);
    if (rmsWidth > 0.0F)
    {
        graphics.setColour(rmsLevel > 0.85F ? juce::Colour(0xffe05b55) : juce::Colour(0xff54b77a));
        graphics.fillRoundedRectangle(area.withWidth(rmsWidth), 4.0F);
    }

    const auto peakX = area.getX() + area.getWidth() * std::sqrt(peakLevel);
    graphics.setColour(juce::Colour(0xffe5c05b));
    graphics.fillRect(peakX - 1.0F, area.getY(), 2.0F, area.getHeight());
    graphics.setColour(findColour(juce::Label::textColourId).withAlpha(0.35F));
    graphics.drawRoundedRectangle(area, 4.0F, 1.0F);
}

MicrophonePage::MicrophonePage(std::shared_ptr<desktop::asr::AsrModel> asrModel,
                               const juce::String& initialError,
                               std::shared_ptr<desktop::settings::Store> settingsStore,
                               desktop::asr::StreamingOptions options)
    : model(std::move(asrModel)), settings(std::move(settingsStore)), streamingOptions(std::move(options))
{
    title.setText(juce::String(u8"Потоковое распознавание"), juce::dontSendNotification);
    title.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    addAndMakeVisible(title);

    deviceLabel.setText(juce::String(u8"Микрофон"), juce::dontSendNotification);
    deviceLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(deviceLabel);
    deviceCombo.onChange = [this]
    {
        if (settings != nullptr)
            settings->setValue("microphone.device", deviceCombo.getText());
    };
    addAndMakeVisible(deviceCombo);
    refreshButton.onClick = [this] { refreshDevices(); };
    addAndMakeVisible(refreshButton);

    languageLabel.setText(juce::String(u8"Язык"), juce::dontSendNotification);
    languageLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(languageLabel);
    languageCombo.addItem(juce::String(u8"Автоматически"), 1);
    if (model != nullptr)
    {
        const auto& languages = model->getLanguages();
        for (std::size_t index = 0; index < languages.size(); ++index)
            languageCombo.addItem(languageName(languages[index]), static_cast<int>(index) + 2);
    }
    auto selectedLanguageId = 1;
    if (settings != nullptr && model != nullptr)
    {
        const auto storedLanguage = settings->getValue("microphone.language", "auto");
        const auto& languages = model->getLanguages();
        for (std::size_t index = 0; index < languages.size(); ++index)
        {
            if (storedLanguage == juce::String::fromUTF8(languages[index].c_str()))
                selectedLanguageId = static_cast<int>(index) + 2;
        }
    }
    languageCombo.setSelectedId(selectedLanguageId, juce::dontSendNotification);
    languageCombo.onChange = [this]
    {
        if (settings == nullptr)
            return;
        const auto selectedId = languageCombo.getSelectedId();
        settings->setValue("microphone.language", selectedId == 1 ? "auto"
                           : model->getLanguages()[static_cast<std::size_t>(selectedId - 2)]);
    };
    addAndMakeVisible(languageCombo);

    startButton.onClick = [this] { requestStart(); };
    addAndMakeVisible(startButton);
    stopButton.onClick = [this] { stopRecording(); };
    addAndMakeVisible(stopButton);

    levelLabel.setText(juce::String(u8"Уровень"), juce::dontSendNotification);
    levelLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(levelLabel);
    addAndMakeVisible(levelMeter);

    statusLabel.setText(juce::String(u8"Выберите микрофон и нажмите Start"), juce::dontSendNotification);
    statusLabel.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(statusLabel);
    timeLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(timeLabel);

    partialTitle.setText(juce::String(u8"Текущая фраза"), juce::dontSendNotification);
    partialTitle.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    addAndMakeVisible(partialTitle);
    partialEditor.setMultiLine(true);
    partialEditor.setReadOnly(true);
    partialEditor.setScrollbarsShown(true);
    partialEditor.setCaretVisible(false);
    partialEditor.setPopupMenuEnabled(true);
    partialEditor.setTextToShowWhenEmpty(juce::String(u8"Незавершённая фраза появится здесь"),
                                         juce::Colours::grey);
    addAndMakeVisible(partialEditor);

    errorLabel.setColour(juce::Label::textColourId, juce::Colour(0xffc63f3f));
    errorLabel.setMinimumHorizontalScale(0.55F);
    addAndMakeVisible(errorLabel);
    addChildComponent(resultView);
    resultView.setSettingsStore(settings);

    if (model != nullptr)
    {
        try
        {
            transcriber = std::make_unique<desktop::audio::MicrophoneTranscriber>(*model);
        }
        catch (const std::exception& error)
        {
            errorLabel.setText(juce::String::fromUTF8(error.what()), juce::dontSendNotification);
        }
    }
    else
    {
        errorLabel.setText(initialError, juce::dontSendNotification);
    }

    refreshDevices();
    updateControls();
    startTimer(50);
}

MicrophonePage::~MicrophonePage()
{
    stopTimer();
    if (transcriber != nullptr)
    {
        transcriber->abort();
        transcriber.reset();
    }
}

void MicrophonePage::toggleRecording()
{
    if (recording)
        stopRecording();
    else if (! stopping)
        requestStart();
}

bool MicrophonePage::isBusy() const noexcept
{
    return recording || stopping;
}

ResultView& MicrophonePage::getResultView() noexcept
{
    return resultView;
}

void MicrophonePage::refreshDevices()
{
    if (transcriber == nullptr || recording || stopping)
    {
        updateControls();
        return;
    }

    auto previous = deviceCombo.getText();
    if (previous.isEmpty() && settings != nullptr)
        previous = settings->getValue("microphone.device");
    const auto devices = transcriber->getInputDeviceNames();
    deviceCombo.clear(juce::dontSendNotification);
    for (int index = 0; index < devices.size(); ++index)
        deviceCombo.addItem(devices[index], index + 1);

    const auto previousIndex = devices.indexOf(previous);
    deviceCombo.setSelectedItemIndex(previousIndex >= 0 ? previousIndex : 0, juce::dontSendNotification);
    deviceCombo.setEnabled(! devices.isEmpty());

    if (devices.isEmpty())
    {
        auto message = juce::String(u8"Входные аудиоустройства не найдены");
        const auto initialisationError = transcriber->getInitialisationError();
        if (initialisationError.isNotEmpty())
            message += ": " + initialisationError;
        errorLabel.setText(message, juce::dontSendNotification);
        errorLabel.setTooltip(message);
    }
    else if (errorLabel.getText().startsWith(juce::String(u8"Входные аудиоустройства")))
    {
        errorLabel.setText(juce::String(), juce::dontSendNotification);
    }

    updateControls();
}

void MicrophonePage::requestStart()
{
    if (recording || stopping || transcriber == nullptr)
        return;

    if (juce::RuntimePermissions::isRequired(juce::RuntimePermissions::recordAudio)
        && ! juce::RuntimePermissions::isGranted(juce::RuntimePermissions::recordAudio))
    {
        statusLabel.setText(juce::String(u8"Запрос доступа к микрофону…"), juce::dontSendNotification);
        juce::RuntimePermissions::request(
            juce::RuntimePermissions::recordAudio,
            [safe = juce::Component::SafePointer<MicrophonePage>(this)](bool granted)
            {
                if (safe == nullptr)
                    return;
                if (granted)
                    safe->startRecording();
                else
                    safe->showError(juce::String(u8"Доступ к микрофону отклонён"));
            });
        return;
    }

    startRecording();
}

void MicrophonePage::startRecording()
{
    if (recording || stopping || transcriber == nullptr || deviceCombo.getSelectedId() <= 0)
        return;

    committedWords.clear();
    detection.reset();
    resultView.clear();
    partialEditor.clear();
    errorLabel.setText(juce::String(), juce::dontSendNotification);
    currentLanguage = languageCombo.getSelectedId() == 1
                          ? "auto"
                          : model->getLanguages().at(static_cast<std::size_t>(languageCombo.getSelectedId() - 2));
    finalDuration = 0.0;
    lastDroppedSamples = 0;

    desktop::audio::MicrophoneTranscriber::Callbacks callbacks;
    callbacks.onCommit = [safe = juce::Component::SafePointer<MicrophonePage>(this)](
                             const std::vector<desktop::asr::Word>& words)
    {
        juce::MessageManager::callAsync([safe, words] { if (safe != nullptr) safe->handleCommit(words); });
    };
    callbacks.onReplace = [safe = juce::Component::SafePointer<MicrophonePage>(this)](
                              const std::vector<desktop::asr::Word>& words)
    {
        juce::MessageManager::callAsync([safe, words] { if (safe != nullptr) safe->handleReplace(words); });
    };
    callbacks.onPartial = [safe = juce::Component::SafePointer<MicrophonePage>(this)](
                              const std::vector<desktop::asr::Word>& words)
    {
        juce::MessageManager::callAsync([safe, words] { if (safe != nullptr) safe->handlePartial(words); });
    };
    callbacks.onEndOfTurn = [safe = juce::Component::SafePointer<MicrophonePage>(this)](double, double probability)
    {
        juce::MessageManager::callAsync([safe, probability]
        {
            if (safe != nullptr)
                safe->partialTitle.setText(juce::String(u8"Текущая фраза  •  EOU ")
                                               + juce::String::formatted("%.0f%%", probability * 100.0),
                                           juce::dontSendNotification);
        });
    };
    callbacks.onLanguageDetected = [safe = juce::Component::SafePointer<MicrophonePage>(this)](
                                       const desktop::asr::LanguageDetection& value)
    {
        juce::MessageManager::callAsync([safe, value] { if (safe != nullptr) safe->handleLanguage(value); });
    };
    callbacks.onFinished = [safe = juce::Component::SafePointer<MicrophonePage>(this)](
                               desktop::audio::MicrophoneOutcome outcome)
    {
        juce::MessageManager::callAsync([safe, outcome = std::move(outcome)]() mutable
        {
            if (safe != nullptr)
                safe->handleFinished(std::move(outcome));
        });
    };

    try
    {
        transcriber->start(deviceCombo.getText(), currentLanguage, streamingOptions, std::move(callbacks));
        recording = true;
        stopping = false;
        recordingStartedMs = juce::Time::getMillisecondCounterHiRes();
        partialTitle.setText(juce::String(u8"Текущая фраза"), juce::dontSendNotification);
        statusLabel.setText(currentLanguage == "auto" ? juce::String(u8"Запись. Определение языка…")
                                                      : juce::String(u8"Запись…"),
                            juce::dontSendNotification);
    }
    catch (const std::exception& error)
    {
        showError(juce::String::fromUTF8(error.what()));
    }
    updateControls();
}

void MicrophonePage::stopRecording()
{
    if (! recording || stopping || transcriber == nullptr)
        return;

    stopping = true;
    statusLabel.setText(juce::String(u8"Завершение распознавания…"), juce::dontSendNotification);
    transcriber->stop();
    updateControls();
}

void MicrophonePage::handleCommit(const std::vector<desktop::asr::Word>& words)
{
    committedWords.insert(committedWords.end(), words.begin(), words.end());
    partialEditor.clear();
    updateCommittedView();
}

void MicrophonePage::handleReplace(const std::vector<desktop::asr::Word>& words)
{
    committedWords = words;
    partialEditor.clear();
    updateCommittedView();
}

void MicrophonePage::handlePartial(const std::vector<desktop::asr::Word>& words)
{
    partialEditor.setText(juce::String::fromUTF8(desktop::asr::wordsToText(words).c_str()), false);
    partialEditor.moveCaretToTop(false);
}

void MicrophonePage::handleLanguage(const desktop::asr::LanguageDetection& value)
{
    detection = value;
    currentLanguage = value.language;
    statusLabel.setText(juce::String(u8"Запись  •  ") + juce::String::fromUTF8(value.language.c_str()),
                        juce::dontSendNotification);
    updateCommittedView();
}

void MicrophonePage::handleFinished(desktop::audio::MicrophoneOutcome outcome)
{
    recording = false;
    stopping = false;
    finalDuration = outcome.durationSeconds;
    partialEditor.clear();

    switch (outcome.completion)
    {
        case desktop::audio::MicrophoneCompletion::completed:
            committedWords = outcome.result->words;
            statusLabel.setText(juce::String(u8"Готово"), juce::dontSendNotification);
            resultView.showResult(*outcome.result, juce::String(u8"Микрофон"), deviceCombo.getText(), finalDuration);
            if (onTranscriptionCompleted
                && ! onTranscriptionCompleted(*outcome.result, deviceCombo.getText(), finalDuration,
                                              model->getThreadCount()))
                showError(juce::String(u8"Результат готов, но не сохранён в историю"));
            break;
        case desktop::audio::MicrophoneCompletion::cancelled:
            committedWords.clear();
            resultView.clear();
            statusLabel.setText(juce::String(u8"Остановлено"), juce::dontSendNotification);
            break;
        case desktop::audio::MicrophoneCompletion::failed:
            statusLabel.setText(juce::String(u8"Ошибка"), juce::dontSendNotification);
            showError(juce::String::fromUTF8(outcome.error.c_str()));
            break;
    }
    updateControls();
}

void MicrophonePage::updateCommittedView()
{
    if (committedWords.empty())
        resultView.clear();
    else
        resultView.showInterim(currentLanguage, committedWords);
}

void MicrophonePage::showError(const juce::String& message)
{
    const auto summary = message.upToFirstOccurrenceOf("\n", false, false);
    errorLabel.setText(summary, juce::dontSendNotification);
    errorLabel.setTooltip(message);
}

void MicrophonePage::updateControls()
{
    const auto hasDevice = deviceCombo.getSelectedId() > 0;
    deviceCombo.setEnabled(! recording && ! stopping && deviceCombo.getNumItems() > 0);
    refreshButton.setEnabled(! recording && ! stopping && transcriber != nullptr);
    languageCombo.setEnabled(! recording && ! stopping && model != nullptr);
    startButton.setEnabled(! recording && ! stopping && transcriber != nullptr && hasDevice);
    stopButton.setEnabled(recording && ! stopping);
}

void MicrophonePage::timerCallback()
{
    if (transcriber != nullptr)
    {
        levelMeter.setLevels(transcriber->getRmsLevel(), transcriber->getPeakLevel());
        const auto dropped = transcriber->getDroppedSampleCount();
        if (dropped != lastDroppedSamples)
        {
            lastDroppedSamples = dropped;
            showError(juce::String(u8"Буфер переполнен, пропущено сэмплов: ") + juce::String(dropped));
        }
    }
    else
    {
        levelMeter.setLevels(0.0F, 0.0F);
    }

    if (recording || stopping)
        timeLabel.setText(formatClock((juce::Time::getMillisecondCounterHiRes() - recordingStartedMs) / 1000.0),
                          juce::dontSendNotification);
    else if (finalDuration > 0.0)
        timeLabel.setText(formatClock(finalDuration), juce::dontSendNotification);

    if (! recording && ! stopping && ++refreshCountdown >= 100)
    {
        refreshCountdown = 0;
        refreshDevices();
    }
}

void MicrophonePage::resized()
{
    auto area = getLocalBounds().reduced(24, 18);
    title.setBounds(area.removeFromTop(34));
    area.removeFromTop(8);

    auto device = area.removeFromTop(36);
    deviceLabel.setBounds(device.removeFromLeft(100));
    deviceCombo.setBounds(device.removeFromLeft(juce::jmin(460, device.getWidth() - 120)));
    device.removeFromLeft(10);
    refreshButton.setBounds(device.removeFromLeft(110));
    area.removeFromTop(8);

    auto language = area.removeFromTop(34);
    languageLabel.setBounds(language.removeFromLeft(100));
    languageCombo.setBounds(language.removeFromLeft(240));
    area.removeFromTop(8);

    auto buttons = area.removeFromTop(38);
    startButton.setBounds(buttons.removeFromLeft(140));
    buttons.removeFromLeft(10);
    stopButton.setBounds(buttons.removeFromLeft(140));
    area.removeFromTop(8);

    auto level = area.removeFromTop(20);
    levelLabel.setBounds(level.removeFromLeft(100));
    levelMeter.setBounds(level);
    area.removeFromTop(6);

    auto status = area.removeFromTop(25);
    timeLabel.setBounds(status.removeFromRight(140));
    statusLabel.setBounds(status);
    area.removeFromTop(5);

    partialTitle.setBounds(area.removeFromTop(24));
    partialEditor.setBounds(area.removeFromTop(62));
    area.removeFromTop(5);
    errorLabel.setBounds(area.removeFromTop(28));
    area.removeFromTop(6);
    resultView.setBounds(area);
}
