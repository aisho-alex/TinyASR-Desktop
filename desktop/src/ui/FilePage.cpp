#include "ui/FilePage.h"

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

juce::String formatBytes(std::int64_t bytes)
{
    constexpr double kilobyte = 1024.0;
    constexpr double megabyte = kilobyte * 1024.0;
    constexpr double gigabyte = megabyte * 1024.0;
    if (bytes >= static_cast<std::int64_t>(gigabyte))
        return juce::String::formatted("%.2f", bytes / gigabyte) + juce::String(u8" ГиБ");
    if (bytes >= static_cast<std::int64_t>(megabyte))
        return juce::String::formatted("%.1f", bytes / megabyte) + juce::String(u8" МиБ");
    if (bytes >= static_cast<std::int64_t>(kilobyte))
        return juce::String::formatted("%.1f", bytes / kilobyte) + juce::String(u8" КиБ");
    return juce::String(bytes) + juce::String(u8" Б");
}

juce::String formatClock(double seconds)
{
    const auto wholeSeconds = juce::jmax(0, static_cast<int>(seconds));
    const auto hours = wholeSeconds / 3600;
    const auto minutes = wholeSeconds / 60 % 60;
    const auto remainingSeconds = wholeSeconds % 60;
    if (hours > 0)
        return juce::String::formatted("%d:%02d:%02d", hours, minutes, remainingSeconds);
    return juce::String::formatted("%02d:%02d", minutes, remainingSeconds);
}
} // namespace

FilePage::FilePage(std::shared_ptr<desktop::asr::AsrModel> asrModel, const juce::String& initialError,
                   std::shared_ptr<desktop::settings::Store> settingsStore,
                   desktop::asr::TranscriptionOptions options)
    : model(std::move(asrModel)), settings(std::move(settingsStore)), transcriptionOptions(std::move(options))
{
    title.setText(juce::String(u8"Транскрибация файла"), juce::dontSendNotification);
    title.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    addAndMakeVisible(title);

    notification.setJustificationType(juce::Justification::centred);
    notification.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    notification.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(notification);
    notification.setVisible(false);

    chooseButton.onClick = [this] { chooseFile(); };
    addAndMakeVisible(chooseButton);

    dropHint.setText(juce::String(u8"или перетащите аудио/видео в это окно"), juce::dontSendNotification);
    dropHint.setColour(juce::Label::textColourId, findColour(juce::Label::textColourId).withAlpha(0.7F));
    addAndMakeVisible(dropHint);

    fileNameLabel.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    fileNameLabel.setMinimumHorizontalScale(0.5F);
    addAndMakeVisible(fileNameLabel);

    fileDetailsLabel.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(fileDetailsLabel);

    filePathLabel.setMinimumHorizontalScale(0.45F);
    filePathLabel.setColour(juce::Label::textColourId, findColour(juce::Label::textColourId).withAlpha(0.7F));
    addAndMakeVisible(filePathLabel);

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
        const auto storedLanguage = settings->getValue("file.language", "auto");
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
        settings->setValue("file.language", selectedId == 1 ? "auto"
                           : model->getLanguages()[static_cast<std::size_t>(selectedId - 2)]);
    };
    addAndMakeVisible(languageCombo);

    startButton.onClick = [this] { startTranscription(); };
    addAndMakeVisible(startButton);
    cancelButton.onClick = [this] { cancelTranscription(); };
    addAndMakeVisible(cancelButton);

    addAndMakeVisible(progressBar);
    statusLabel.setText(juce::String(u8"Выберите файл для начала"), juce::dontSendNotification);
    statusLabel.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(statusLabel);
    timeLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(timeLabel);

    errorLabel.setColour(juce::Label::textColourId, juce::Colour(0xffc63f3f));
    errorLabel.setMinimumHorizontalScale(0.45F);
    addAndMakeVisible(errorLabel);
    addChildComponent(resultView);
    resultView.setSettingsStore(settings);

    if (model != nullptr)
    {
        try
        {
            auto tools = desktop::audio::MediaTools::resolve();
            metadataDecoder = std::make_unique<desktop::audio::AudioDecoder>(tools);
            worker = std::make_unique<desktop::asr::TranscriptionWorker>(*model, tools);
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

    fileChooser = std::make_unique<juce::FileChooser>(
        juce::String(u8"Выберите аудио или видео"),
        juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*");
    updateControls();
}

FilePage::~FilePage()
{
    stopTimer();
    joinMetadataProbe();
    if (worker != nullptr)
    {
        worker->cancel();
        worker.reset();
    }
}

void FilePage::openFileDialog()
{
    chooseFile();
}

void FilePage::openFile(const juce::File& file)
{
    setSelectedFile(file);
}

bool FilePage::isBusy() const noexcept
{
    return running;
}

ResultView& FilePage::getResultView() noexcept
{
    return resultView;
}

void FilePage::cancelWithConfirmation()
{
    if (! running || cancelRequested)
        return;

    const auto options = juce::MessageBoxOptions {}
        .withIconType(juce::MessageBoxIconType::WarningIcon)
        .withTitle(juce::String(u8"Отменить транскрибацию?"))
        .withMessage(juce::String(u8"Текущая обработка файла будет остановлена. Результат не попадёт в историю."))
        .withButton(juce::String(u8"Отменить задачу"), 1)
        .withButton(juce::String(u8"Продолжить"), 0);
    cancelConfirmation = juce::AlertWindow::showScopedAsync(
        options,
        [safe = juce::Component::SafePointer<FilePage>(this)](int result)
        {
            if (result == 1 && safe != nullptr)
                safe->cancelTranscription();
        });
}

void FilePage::chooseFile()
{
    if (running)
        return;

    const auto browserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(browserFlags,
                             [safe = juce::Component::SafePointer<FilePage>(this)](const juce::FileChooser& chooser)
                             {
                                 if (safe != nullptr && chooser.getResult().existsAsFile())
                                     safe->setSelectedFile(chooser.getResult());
                             });
}

void FilePage::setSelectedFile(const juce::File& file)
{
    if (running || ! file.existsAsFile())
        return;

    joinMetadataProbe();
    ++metadataGeneration;
    selectedFile = file;
    totalDuration.reset();
    metadataProbing = metadataDecoder != nullptr;
    currentWords.clear();
    resultView.clear();
    errorLabel.setText(juce::String(), juce::dontSendNotification);
    progressValue = 0.0;
    progressBar.setPercentageDisplay(true);
    statusLabel.setText(juce::String(u8"Файл выбран"), juce::dontSendNotification);
    timeLabel.setText(juce::String(), juce::dontSendNotification);
    fileNameLabel.setText(file.getFileName(), juce::dontSendNotification);
    filePathLabel.setText(file.getFullPathName(), juce::dontSendNotification);
    filePathLabel.setTooltip(file.getFullPathName());
    updateFileDetails();
    updateControls();
    startMetadataProbe();
}

void FilePage::updateFileDetails()
{
    if (! selectedFile.existsAsFile())
        return;

    auto details = formatBytes(selectedFile.getSize()) + juce::String(u8"  •  Длительность: ");
    if (totalDuration.has_value())
        details += formatClock(*totalDuration);
    else
        details += metadataProbing ? juce::String(u8"определение…") : juce::String(u8"неизвестна");
    fileDetailsLabel.setText(details, juce::dontSendNotification);
}

void FilePage::startMetadataProbe()
{
    if (metadataDecoder == nullptr || ! selectedFile.existsAsFile())
        return;

    metadataCancelled.store(false, std::memory_order_release);
    const auto file = selectedFile;
    const auto generation = metadataGeneration;
    metadataProbe = std::thread(
        [this, safe = juce::Component::SafePointer<FilePage>(this), file, generation]
        {
            std::optional<double> duration;
            try
            {
                duration = metadataDecoder->probeDuration(
                    file, [this] { return metadataCancelled.load(std::memory_order_acquire); });
            }
            catch (...)
            {
                duration.reset();
            }

            juce::MessageManager::callAsync(
                [safe, file, generation, duration]
                {
                    if (safe == nullptr || generation != safe->metadataGeneration || safe->selectedFile != file)
                        return;
                    safe->totalDuration = duration;
                    safe->metadataProbing = false;
                    safe->updateFileDetails();
                });
        });
}

void FilePage::joinMetadataProbe()
{
    metadataCancelled.store(true, std::memory_order_release);
    if (metadataProbe.joinable())
        metadataProbe.join();
    metadataCancelled.store(false, std::memory_order_release);
}

void FilePage::startTranscription()
{
    if (running || worker == nullptr || ! selectedFile.existsAsFile())
        return;

    joinMetadataProbe();
    ++metadataGeneration;
    metadataProbing = false;
    updateFileDetails();
    running = true;
    cancelRequested = false;
    currentWords.clear();
    resultView.clear();
    errorLabel.setText(juce::String(), juce::dontSendNotification);
    currentLanguage = languageCombo.getSelectedId() == 1
                          ? "auto"
                          : model->getLanguages().at(static_cast<std::size_t>(languageCombo.getSelectedId() - 2));
    progressValue = -1.0;
    statusLabel.setText(juce::String(u8"Подготовка…"), juce::dontSendNotification);
    timeLabel.setText(juce::String(), juce::dontSendNotification);
    updateControls();

    desktop::asr::TranscriptionWorker::Callbacks callbacks;
    callbacks.onProgress = [safe = juce::Component::SafePointer<FilePage>(this)](
                               const desktop::asr::TranscriptionProgress& progress)
    {
        juce::MessageManager::callAsync([safe, progress]
        {
            if (safe != nullptr)
                safe->handleProgress(progress);
        });
    };
    callbacks.onWords = [safe = juce::Component::SafePointer<FilePage>(this)](
                            const std::vector<desktop::asr::Word>& words)
    {
        juce::MessageManager::callAsync([safe, words]
        {
            if (safe != nullptr)
                safe->handleWords(words);
        });
    };
    callbacks.onFinished = [safe = juce::Component::SafePointer<FilePage>(this)](
                               desktop::asr::TranscriptionOutcome outcome)
    {
        juce::MessageManager::callAsync([safe, outcome = std::move(outcome)]() mutable
        {
            if (safe != nullptr)
                safe->handleFinished(std::move(outcome));
        });
    };

    if (! worker->start({ selectedFile, currentLanguage, transcriptionOptions }, std::move(callbacks)))
    {
        running = false;
        statusLabel.setText(juce::String(u8"Ошибка"), juce::dontSendNotification);
        updateControls();
        showError(juce::String(u8"Не удалось запустить задачу. Дождитесь завершения предыдущего запуска."));
    }
}

void FilePage::cancelTranscription()
{
    if (! running || cancelRequested || worker == nullptr)
        return;

    cancelRequested = true;
    worker->cancel();
    statusLabel.setText(juce::String(u8"Отмена…"), juce::dontSendNotification);
    updateControls();
}

void FilePage::handleProgress(const desktop::asr::TranscriptionProgress& progress)
{
    if (! running)
        return;

    totalDuration = progress.totalSeconds;
    metadataProbing = false;
    updateFileDetails();
    progressValue = progress.fraction.value_or(-1.0);
    timeLabel.setText(formatClock(progress.processedSeconds)
                          + (totalDuration.has_value() ? " / " + formatClock(*totalDuration) : juce::String()),
                      juce::dontSendNotification);

    switch (progress.stage)
    {
        case desktop::asr::TranscriptionStage::probing:
            statusLabel.setText(juce::String(u8"Получение информации о файле…"), juce::dontSendNotification);
            break;
        case desktop::asr::TranscriptionStage::detectingLanguage:
            statusLabel.setText(juce::String(u8"Определение языка…"), juce::dontSendNotification);
            break;
        case desktop::asr::TranscriptionStage::transcribing:
            if (! cancelRequested)
                statusLabel.setText(juce::String(u8"Распознавание…"), juce::dontSendNotification);
            break;
    }
}

void FilePage::handleWords(const std::vector<desktop::asr::Word>& words)
{
    if (! running || cancelRequested)
        return;

    currentWords.insert(currentWords.end(), words.begin(), words.end());
    resultView.showInterim(currentLanguage, currentWords);
}

void FilePage::handleFinished(desktop::asr::TranscriptionOutcome outcome)
{
    running = false;
    cancelRequested = false;

    switch (outcome.completion)
    {
        case desktop::asr::TranscriptionCompletion::completed:
        {
            progressValue = 1.0;
            statusLabel.setText(juce::String(u8"Готово"), juce::dontSendNotification);
            resultView.showResult(*outcome.result, juce::String(u8"Файл"), selectedFile.getFileName(), totalDuration);
            auto historySaved = true;
            if (onTranscriptionCompleted)
                historySaved = onTranscriptionCompleted(*outcome.result, selectedFile, totalDuration,
                                                        model->getThreadCount());
            showNotification(historySaved ? juce::String(u8"Готово. Результат добавлен в историю.")
                                          : juce::String(u8"Готово, но история недоступна."),
                             ! historySaved);
            break;
        }
        case desktop::asr::TranscriptionCompletion::cancelled:
            currentWords.clear();
            resultView.clear();
            progressValue = 0.0;
            statusLabel.setText(juce::String(u8"Отменено"), juce::dontSendNotification);
            showNotification(juce::String(u8"Транскрибация отменена"));
            break;
        case desktop::asr::TranscriptionCompletion::failed:
            progressValue = 0.0;
            statusLabel.setText(juce::String(u8"Ошибка"), juce::dontSendNotification);
            showError(juce::String::fromUTF8(outcome.error.c_str()));
            break;
    }

    updateControls();
}

void FilePage::showError(const juce::String& message)
{
    const auto summary = message.upToFirstOccurrenceOf("\n", false, false);
    errorLabel.setText(summary, juce::dontSendNotification);
    errorLabel.setTooltip(message);
    showNotification(juce::String(u8"Ошибка транскрибации"), true);
}

void FilePage::showNotification(const juce::String& message, bool isError)
{
    notification.setText(message, juce::dontSendNotification);
    notification.setColour(juce::Label::textColourId,
                           isError ? juce::Colour(0xffc63f3f) : findColour(juce::Label::textColourId));
    notification.setVisible(true);
    notification.toFront(false);
    startTimer(6'000);
}

void FilePage::timerCallback()
{
    stopTimer();
    notification.setVisible(false);
}

void FilePage::updateControls()
{
    chooseButton.setEnabled(! running);
    languageCombo.setEnabled(! running && model != nullptr);
    startButton.setEnabled(! running && worker != nullptr && selectedFile.existsAsFile());
    cancelButton.setEnabled(running && ! cancelRequested);
}

bool FilePage::isInterestedInFileDrag(const juce::StringArray& files)
{
    return ! running && ! files.isEmpty();
}

void FilePage::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& path : files)
    {
        const juce::File file(path);
        if (file.existsAsFile())
        {
            setSelectedFile(file);
            break;
        }
    }
}

void FilePage::resized()
{
    auto area = getLocalBounds().reduced(24, 18);
    auto heading = area.removeFromTop(34);
    notification.setBounds(heading.removeFromRight(juce::jmin(460, heading.getWidth() / 2)));
    title.setBounds(heading);
    area.removeFromTop(8);

    auto selection = area.removeFromTop(38);
    chooseButton.setBounds(selection.removeFromLeft(180));
    selection.removeFromLeft(16);
    dropHint.setBounds(selection);
    area.removeFromTop(8);

    fileNameLabel.setBounds(area.removeFromTop(25));
    fileDetailsLabel.setBounds(area.removeFromTop(23));
    filePathLabel.setBounds(area.removeFromTop(23));
    area.removeFromTop(8);

    auto language = area.removeFromTop(34);
    languageLabel.setBounds(language.removeFromLeft(90));
    languageCombo.setBounds(language.removeFromLeft(240));
    area.removeFromTop(8);

    auto buttons = area.removeFromTop(38);
    startButton.setBounds(buttons.removeFromLeft(140));
    buttons.removeFromLeft(10);
    cancelButton.setBounds(buttons.removeFromLeft(140));
    area.removeFromTop(8);

    progressBar.setBounds(area.removeFromTop(16));
    area.removeFromTop(4);
    auto status = area.removeFromTop(25);
    timeLabel.setBounds(status.removeFromRight(220));
    statusLabel.setBounds(status);
    area.removeFromTop(3);
    errorLabel.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);
    resultView.setBounds(area);
}
