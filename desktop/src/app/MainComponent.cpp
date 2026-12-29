#include "MainComponent.h"

#include "ui/PlaceholderPage.h"

MainComponent::MainComponent()
    : tabs(juce::TabbedButtonBar::TabsAtTop)
{
    setSize(1040, 720);

    const auto background = getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
    tabs.addTab(juce::String(u8"Файл"), background,
                new PlaceholderPage(juce::String(u8"Транскрибация файла"),
                                    juce::String(u8"Выберите аудио или видео. Здесь появятся настройки языка, прогресс и результат.")),
                true);
    tabs.addTab(juce::String(u8"Микрофон"), background,
                new PlaceholderPage(juce::String(u8"Потоковое распознавание"),
                                    juce::String(u8"Здесь появятся выбор микрофона, индикатор уровня и непрерывная запись.")),
                true);
    tabs.addTab(juce::String(u8"История"), background,
                new PlaceholderPage(juce::String(u8"История транскрибаций"),
                                    juce::String(u8"Здесь появятся сохранённые результаты, поиск, фильтры и удаление.")),
                true);

    addAndMakeVisible(tabs);
}

void MainComponent::resized()
{
    tabs.setBounds(getLocalBounds());
}
