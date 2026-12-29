#include "ui/HistoryPage.h"

HistoryPage::HistoryPage()
{
    title.setText(juce::String(u8"История транскрибаций"), juce::dontSendNotification);
    title.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    addAndMakeVisible(title);

    description.setText(juce::String(u8"Успешные результаты текущей сессии. Постоянное хранилище SQLite будет подключено на этапе 7."),
                        juce::dontSendNotification);
    description.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(description);

    entriesList.setModel(this);
    entriesList.setRowHeight(76);
    entriesList.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(entriesList);
    addChildComponent(resultView);
}

void HistoryPage::addFileResult(const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
                                std::optional<double> durationSeconds)
{
    HistoryEntry entry;
    entry.result = result;
    entry.sourceFile = sourceFile;
    entry.sourceName = sourceFile.getFileName();
    entry.durationSeconds = durationSeconds;
    entries.insert(entries.begin(), std::move(entry));

    description.setText(juce::String(u8"Успешных результатов в этой сессии: ") + juce::String(entries.size())
                            + juce::String(u8". SQLite будет подключён на этапе 7."),
                        juce::dontSendNotification);
    entriesList.updateContent();
    entriesList.selectRow(0);
}

void HistoryPage::addMicrophoneResult(const desktop::asr::TranscriptionResult& result,
                                      const juce::String& deviceName, double durationSeconds)
{
    HistoryEntry entry;
    entry.result = result;
    entry.source = HistorySource::microphone;
    entry.sourceName = deviceName;
    entry.durationSeconds = durationSeconds;
    entries.insert(entries.begin(), std::move(entry));

    description.setText(juce::String(u8"Успешных результатов в этой сессии: ") + juce::String(entries.size())
                            + juce::String(u8". SQLite будет подключён на этапе 7."),
                        juce::dontSendNotification);
    entriesList.updateContent();
    entriesList.selectRow(0);
}

int HistoryPage::getNumRows()
{
    return static_cast<int>(entries.size());
}

void HistoryPage::paintListBoxItem(int rowNumber, juce::Graphics& graphics, int width, int height,
                                   bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow(rowNumber, entries.size()))
        return;

    const auto& entry = entries[static_cast<std::size_t>(rowNumber)];
    if (rowIsSelected)
        graphics.fillAll(findColour(juce::ListBox::backgroundColourId).contrasting(0.12F));

    auto area = juce::Rectangle<int>(0, 0, width, height).reduced(10, 7);
    graphics.setColour(findColour(juce::Label::textColourId));
    graphics.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    graphics.drawFittedText(entry.sourceName, area.removeFromTop(21),
                            juce::Justification::centredLeft, 1);

    graphics.setFont(juce::FontOptions(12.0f));
    graphics.setColour(findColour(juce::Label::textColourId).withAlpha(0.7F));
    const auto timestamp = juce::String::formatted("%02d.%02d.%04d %02d:%02d",
                                                   entry.created.getDayOfMonth(), entry.created.getMonth() + 1,
                                                   entry.created.getYear(), entry.created.getHours(),
                                                   entry.created.getMinutes());
    const auto metadata = timestamp + juce::String(u8"  •  ")
                          + juce::String::fromUTF8(entry.result.language.c_str());
    graphics.drawFittedText(metadata, area.removeFromTop(18), juce::Justification::centredLeft, 1);

    auto snippet = juce::String::fromUTF8(entry.result.text.c_str()).replaceCharacters("\r\n", "  ");
    graphics.drawFittedText(snippet, area, juce::Justification::centredLeft, 1);
}

void HistoryPage::selectedRowsChanged(int lastRowSelected)
{
    if (! juce::isPositiveAndBelow(lastRowSelected, entries.size()))
    {
        resultView.clear();
        return;
    }

    const auto& entry = entries[static_cast<std::size_t>(lastRowSelected)];
    resultView.showResult(entry.result,
                          entry.source == HistorySource::file ? juce::String(u8"Файл")
                                                              : juce::String(u8"Микрофон"),
                          entry.sourceName, entry.durationSeconds);
}

void HistoryPage::resized()
{
    auto area = getLocalBounds().reduced(24, 18);
    title.setBounds(area.removeFromTop(34));
    area.removeFromTop(4);
    description.setBounds(area.removeFromTop(30));
    area.removeFromTop(8);

    entriesList.setBounds(area.removeFromLeft(juce::jmin(330, area.getWidth() / 3)));
    area.removeFromLeft(20);
    resultView.setBounds(area);
}
