#include "MainComponent.h"

namespace
{
desktop::asr::TranscriptionOptions fileOptions(const desktop::settings::AppSettings& settings)
{
    return {
        settings.beam,
        settings.title.toStdString(),
        settings.description.toStdString(),
        settings.caption.toStdString(),
        settings.contextScore
    };
}

desktop::asr::StreamingOptions streamingOptions(const desktop::settings::AppSettings& settings)
{
    return {
        settings.beam,
        false,
        settings.title.toStdString(),
        settings.description.toStdString(),
        settings.caption.toStdString(),
        settings.contextScore
    };
}

desktop::asr::AsrModelSettings modelOptions(const desktop::settings::AppSettings& settings)
{
    return { settings.threads, settings.paragraphs };
}
} // namespace

MainComponent::MainComponent(std::shared_ptr<desktop::settings::Store> settingsStore)
    : settings(std::move(settingsStore)), appSettings(settings->load()), tabs()
{
    setSize(1040, 720);
    applyTheme();

    std::shared_ptr<desktop::asr::AsrModel> model;
    juce::String modelError;
    try
    {
        model = std::make_shared<desktop::asr::AsrModel>(modelOptions(appSettings));
    }
    catch (const std::exception& error)
    {
        modelError = juce::String(u8"Не удалось инициализировать TinyASR: ")
                     + juce::String::fromUTF8(error.what());
    }

    historyPage = new HistoryPage(settings);
    settingsPage = new SettingsPage(settings);
    settingsPage->onSettingsChanged = [this](const desktop::settings::AppSettings& value)
    {
        return applySettings(value);
    };
    rebuildWorkPages(model, modelError);

    const auto background = getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
    tabs.addTab(juce::String(u8"История"), background, historyPage, true);
    tabs.addTab(juce::String(u8"Настройки"), background, settingsPage, true);
    tabs.setCurrentTabIndex(juce::jlimit(0, 3, settings->getIntValue("ui.tab", 0)), juce::dontSendNotification);
    settings->setValue("ui.tab", tabs.getCurrentTabIndex());
    addAndMakeVisible(tabs);

    setWantsKeyboardFocus(true);
    installHotkeys(*this);
    tabs.onTabChanged = [this](int index)
    {
        if (index >= 0)
            settings->setValue("ui.tab", index);
    };
    juce::Desktop::getInstance().addDarkModeSettingListener(this);
}

MainComponent::~MainComponent()
{
    juce::Desktop::getInstance().removeDarkModeSettingListener(this);
    removeKeyListener(this);
    tabs.clearTabs();
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

void MainComponent::openFile(const juce::File& file)
{
    tabs.setCurrentTabIndex(0);
    filePage->openFile(file);
}

void MainComponent::rebuildWorkPages(std::shared_ptr<desktop::asr::AsrModel> model,
                                     const juce::String& modelError)
{
    const auto previousTab = tabs.getCurrentTabIndex();
    if (filePage != nullptr)
        tabs.removeTab(0);
    if (microphonePage != nullptr)
        tabs.removeTab(0);

    filePage = new FilePage(model, modelError, settings, fileOptions(appSettings));
    microphonePage = new MicrophonePage(model, modelError, settings, streamingOptions(appSettings));

    filePage->onTranscriptionCompleted =
        [this](const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
               std::optional<double> duration, std::uint32_t threads)
        {
            return historyPage->addFileResult(result, sourceFile, duration, threads);
        };
    microphonePage->onTranscriptionCompleted =
        [this](const desktop::asr::TranscriptionResult& result, const juce::String& deviceName,
               double duration, std::uint32_t threads)
        {
            return historyPage->addMicrophoneResult(result, deviceName, duration, threads);
        };

    const auto background = getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
    tabs.addTab(juce::String(u8"Файл"), background, filePage, true, 0);
    tabs.addTab(juce::String(u8"Микрофон"), background, microphonePage, true, 1);
    if (previousTab >= 0)
        tabs.setCurrentTabIndex(juce::jmin(previousTab, tabs.getNumTabs() - 1), juce::dontSendNotification);

    installHotkeys(*filePage);
    installHotkeys(*microphonePage);
}

juce::String MainComponent::applySettings(const desktop::settings::AppSettings& value)
{
    if ((filePage != nullptr && filePage->isBusy())
        || (microphonePage != nullptr && microphonePage->isBusy()))
        return juce::String(u8"Сначала завершите или отмените активную задачу");

    std::shared_ptr<desktop::asr::AsrModel> newModel;
    try
    {
        desktop::settings::AppSettings validated = value;
        validated.beam = juce::jlimit<std::uint32_t>(1, 32, validated.beam);
        validated.threads = juce::jlimit<std::uint32_t>(1, 64, validated.threads);
        if (! std::isfinite(validated.contextScore))
            validated.contextScore = 1.5F;
        validated.contextScore = juce::jlimit(0.0F, 10.0F, validated.contextScore);
        newModel = std::make_shared<desktop::asr::AsrModel>(modelOptions(validated));
        if (! settings->save(validated))
            return juce::String(u8"Не удалось записать файл настроек");
        appSettings = validated;
    }
    catch (const std::exception& error)
    {
        return juce::String::fromUTF8(error.what());
    }

    rebuildWorkPages(newModel, {});
    return {};
}

void MainComponent::applyTheme()
{
    const auto dark = juce::Desktop::getInstance().isDarkModeActive();
    auto updated = std::make_unique<juce::LookAndFeel_V4>();
    updated->setColourScheme(dark ? juce::LookAndFeel_V4::getDarkColourScheme()
                                  : juce::LookAndFeel_V4::getLightColourScheme());
    lookAndFeel = std::move(updated);
    juce::LookAndFeel::setDefaultLookAndFeel(lookAndFeel.get());
    setLookAndFeel(lookAndFeel.get());

    const auto background = lookAndFeel->findColour(juce::ResizableWindow::backgroundColourId);
    for (int index = 0; index < tabs.getNumTabs(); ++index)
        tabs.setTabBackgroundColour(index, background);
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setBackgroundColour(background);
    repaint();
}

void MainComponent::darkModeSettingChanged()
{
    applyTheme();
}

void MainComponent::installHotkeys(juce::Component& component)
{
    component.addKeyListener(this);
    for (int index = 0; index < component.getNumChildComponents(); ++index)
        installHotkeys(*component.getChildComponent(index));
}

bool MainComponent::keyPressed(const juce::KeyPress& key, juce::Component* originatingComponent)
{
    if (key == juce::KeyPress::createFromDescription("ctrl+o"))
    {
        tabs.setCurrentTabIndex(0);
        filePage->openFileDialog();
        return true;
    }
    if (key == juce::KeyPress::createFromDescription("ctrl+r"))
    {
        tabs.setCurrentTabIndex(1);
        microphonePage->toggleRecording();
        return true;
    }
    if (key == juce::KeyPress::createFromDescription("ctrl+f"))
    {
        tabs.setCurrentTabIndex(2);
        historyPage->focusSearch();
        return true;
    }
    if (key == juce::KeyPress::createFromDescription("ctrl+c"))
    {
        if (dynamic_cast<juce::TextEditor*>(originatingComponent) != nullptr)
            return false;

        if (tabs.getCurrentTabIndex() == 0)
            filePage->getResultView().copyText();
        else if (tabs.getCurrentTabIndex() == 1)
            microphonePage->getResultView().copyText();
        else if (tabs.getCurrentTabIndex() == 2)
            historyPage->getResultView().copyText();
        else
            return false;
        return true;
    }
    if (key == juce::KeyPress::createFromDescription("escape") && filePage->isBusy())
    {
        tabs.setCurrentTabIndex(0);
        filePage->cancelWithConfirmation();
        return true;
    }
    return false;
}

void MainComponent::resized()
{
    tabs.setBounds(getLocalBounds());
    if (getWidth() > 0 && getHeight() > 0)
    {
        settings->setValue("window.width", getWidth());
        settings->setValue("window.height", getHeight());
        if (tabs.getCurrentTabIndex() >= 0)
            settings->setValue("ui.tab", tabs.getCurrentTabIndex());
    }
}
