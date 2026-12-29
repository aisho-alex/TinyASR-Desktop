#include "MainComponent.h"

#include "ui/FilePage.h"
#include "ui/HistoryPage.h"
#include "ui/MicrophonePage.h"

MainComponent::MainComponent()
    : tabs(juce::TabbedButtonBar::TabsAtTop)
{
    setSize(1040, 720);

    std::shared_ptr<desktop::asr::AsrModel> model;
    juce::String modelError;
    try
    {
        model = std::make_shared<desktop::asr::AsrModel>();
    }
    catch (const std::exception& error)
    {
        modelError = juce::String(u8"Не удалось инициализировать TinyASR: ")
                     + juce::String::fromUTF8(error.what());
    }

    auto* historyPage = new HistoryPage();
    auto* filePage = new FilePage(model, modelError);
    filePage->onTranscriptionCompleted =
        [historyPage](const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
                      std::optional<double> duration, std::uint32_t threads)
        {
            return historyPage->addFileResult(result, sourceFile, duration, threads);
        };

    auto* microphonePage = new MicrophonePage(model, modelError);
    microphonePage->onTranscriptionCompleted =
        [historyPage](const desktop::asr::TranscriptionResult& result, const juce::String& deviceName,
                      double duration, std::uint32_t threads)
        {
            return historyPage->addMicrophoneResult(result, deviceName, duration, threads);
        };

    const auto background = getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
    tabs.addTab(juce::String(u8"Файл"), background, filePage, true);
    tabs.addTab(juce::String(u8"Микрофон"), background, microphonePage, true);
    tabs.addTab(juce::String(u8"История"), background, historyPage, true);

    addAndMakeVisible(tabs);
}

void MainComponent::resized()
{
    tabs.setBounds(getLocalBounds());
}
