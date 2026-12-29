#include "ui/ResultView.h"

#include <cmath>

namespace
{
juce::String formatDuration(double seconds)
{
    const auto totalSeconds = static_cast<int>(seconds + 0.5);
    const auto hours = totalSeconds / 3600;
    const auto minutes = totalSeconds / 60 % 60;
    const auto remainingSeconds = totalSeconds % 60;
    if (hours > 0)
        return juce::String::formatted("%d:%02d:%02d", hours, minutes, remainingSeconds);
    return juce::String::formatted("%d:%02d", minutes, remainingSeconds);
}

juce::String formatTimestamp(double seconds)
{
    const auto milliseconds = juce::jmax(std::int64_t { 0 },
                                         static_cast<std::int64_t>(std::llround(seconds * 1000.0)));
    const auto hours = static_cast<long long>(milliseconds / 3'600'000);
    const auto minutes = static_cast<long long>(milliseconds / 60'000 % 60);
    const auto secondsPart = static_cast<long long>(milliseconds / 1000 % 60);
    const auto millisPart = static_cast<long long>(milliseconds % 1000);
    if (hours > 0)
        return juce::String::formatted("%02lld:%02lld:%02lld.%03lld", hours, minutes, secondsPart, millisPart);
    return juce::String::formatted("%02lld:%02lld.%03lld", minutes, secondsPart, millisPart);
}

juce::String wordText(const desktop::asr::Word& word)
{
    if (word.text == "\n")
        return "\\n";
    if (word.text == "\n\n")
        return "\\n\\n";
    return juce::String::fromUTF8(word.text.c_str());
}

void configureReadOnlyEditor(juce::TextEditor& editor, float fontSize, bool monospaced = false)
{
    editor.setMultiLine(true);
    editor.setReadOnly(true);
    editor.setScrollbarsShown(true);
    editor.setCaretVisible(false);
    editor.setPopupMenuEnabled(true);
    editor.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    editor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);

    if (monospaced)
        editor.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), fontSize, juce::Font::plain));
    else
        editor.setFont(juce::FontOptions(fontSize));
}
} // namespace

ResultView::WordTableModel::WordTableModel(ResultView& owner)
    : resultView(owner)
{
}

int ResultView::WordTableModel::getNumRows()
{
    return static_cast<int>(resultView.currentWords.size());
}

void ResultView::WordTableModel::paintRowBackground(juce::Graphics& graphics, int rowNumber,
                                                    int, int, bool rowIsSelected)
{
    auto colour = resultView.findColour(juce::ListBox::backgroundColourId);
    if (rowIsSelected)
        colour = colour.contrasting(0.15F);
    else if ((rowNumber & 1) != 0)
        colour = colour.contrasting(0.035F);
    graphics.fillAll(colour);
}

void ResultView::WordTableModel::paintCell(juce::Graphics& graphics, int rowNumber, int columnId,
                                           int width, int height, bool)
{
    if (! juce::isPositiveAndBelow(rowNumber, static_cast<int>(resultView.currentWords.size())))
        return;

    const auto& word = resultView.currentWords[static_cast<std::size_t>(rowNumber)];
    juce::String value;
    if (columnId == 1)
        value = wordText(word);
    else if (columnId == 2)
        value = formatTimestamp(word.start);
    else if (columnId == 3)
        value = formatTimestamp(word.end);

    graphics.setColour(resultView.findColour(juce::Label::textColourId));
    graphics.setFont(juce::FontOptions(14.0F));
    graphics.drawText(value, 8, 0, width - 16, height, juce::Justification::centredLeft, true);
}

ResultView::ResultView()
{
    information.setFont(juce::FontOptions(14.0f));
    information.setMinimumHorizontalScale(0.55F);
    addAndMakeVisible(information);

    copyButton.onClick = [this] { copyText(); };
    addAndMakeVisible(copyButton);

    timestampsButton.onClick = [this]
    {
        setViewMode(viewMode == ViewMode::timestamps ? ViewMode::text : ViewMode::timestamps);
    };
    addAndMakeVisible(timestampsButton);

    jsonButton.onClick = [this]
    {
        setViewMode(viewMode == ViewMode::json ? ViewMode::text : ViewMode::json);
    };
    addAndMakeVisible(jsonButton);

    exportTextButton.onClick = [this] { saveDocument(false); };
    addAndMakeVisible(exportTextButton);
    exportJsonButton.onClick = [this] { saveDocument(true); };
    addAndMakeVisible(exportJsonButton);

    operationStatus.setFont(juce::FontOptions(13.0F));
    operationStatus.setJustificationType(juce::Justification::centredRight);
    operationStatus.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(operationStatus);

    configureReadOnlyEditor(textEditor, 17.0F);
    addAndMakeVisible(textEditor);

    wordsTable.setModel(&tableModel);
    wordsTable.setRowHeight(26);
    wordsTable.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    auto& header = wordsTable.getHeader();
    header.addColumn(juce::String(u8"Текст"), 1, 480, 100, 2000);
    header.addColumn(juce::String(u8"Начало"), 2, 125, 100, 180);
    header.addColumn(juce::String(u8"Конец"), 3, 125, 100, 180);
    addChildComponent(wordsTable);

    configureReadOnlyEditor(jsonEditor, 14.0F, true);
    addChildComponent(jsonEditor);

    setViewMode(ViewMode::text);
    updateControls();
    setVisible(false);
}

ResultView::~ResultView()
{
    stopTimer();
    wordsTable.setModel(nullptr);
}

void ResultView::showResult(const desktop::asr::TranscriptionResult& result, const juce::String& source,
                            const juce::String& name, std::optional<double> durationSeconds)
{
    finalResult = result;
    currentWords = result.words;
    currentLanguage = result.language;
    currentProbability = result.languageProbability;
    sourceName = name;
    displayText = juce::String::fromUTF8(result.text.c_str());

    auto summary = juce::String(u8"Язык: ") + juce::String::fromUTF8(result.language.c_str());
    if (result.languageProbability.has_value())
        summary += juce::String::formatted(" (%.1f%%)", *result.languageProbability * 100.0);
    summary += juce::String(u8"  •  Источник: ") + source;
    if (name.isNotEmpty())
        summary += juce::String(u8" — ") + name;
    if (durationSeconds.has_value())
        summary += juce::String(u8"  •  Длительность: ") + formatDuration(*durationSeconds);

    information.setText(summary, juce::dontSendNotification);
    updatePanels();
}

void ResultView::showInterim(const std::string& language, const std::vector<desktop::asr::Word>& words)
{
    finalResult.reset();
    currentWords = words;
    currentLanguage = language;
    currentProbability.reset();
    sourceName.clear();
    displayText = juce::String::fromUTF8(desktop::asr::wordsToText(words).c_str());

    information.setText(juce::String(u8"Язык: ") + juce::String::fromUTF8(language.c_str())
                            + juce::String(u8"  •  Распознавание…"),
                        juce::dontSendNotification);
    updatePanels();
}

void ResultView::clear()
{
    stopTimer();
    finalResult.reset();
    currentWords.clear();
    currentLanguage.clear();
    currentProbability.reset();
    sourceName.clear();
    displayText.clear();
    information.setText(juce::String(), juce::dontSendNotification);
    operationStatus.setText(juce::String(), juce::dontSendNotification);
    textEditor.clear();
    jsonEditor.clear();
    wordsTable.updateContent();
    setViewMode(ViewMode::text);
    updateControls();
    setVisible(false);
}

desktop::asr::TranscriptionResult ResultView::makeCurrentResult() const
{
    if (finalResult.has_value())
        return *finalResult;

    desktop::asr::TranscriptionResult result;
    result.language = currentLanguage;
    result.languageProbability = currentProbability;
    result.words = currentWords;
    result.rebuildText();
    return result;
}

void ResultView::updatePanels()
{
    textEditor.setText(displayText, false);
    textEditor.moveCaretToTop(false);

    if (viewMode == ViewMode::json)
        updateJsonPanel();
    else if (viewMode == ViewMode::timestamps)
        wordsTable.updateContent();

    updateControls();
    setVisible(true);
}

void ResultView::updateJsonPanel()
{
    jsonEditor.setText(juce::String::fromUTF8(makeCurrentResult().toJson().c_str()), false);
    jsonEditor.moveCaretToTop(false);
}

void ResultView::updateControls()
{
    const auto hasWords = ! currentWords.empty();
    copyButton.setEnabled(displayText.isNotEmpty());
    timestampsButton.setEnabled(hasWords);
    jsonButton.setEnabled(hasWords);
    exportTextButton.setEnabled(displayText.isNotEmpty());
    exportJsonButton.setEnabled(hasWords);
    timestampsButton.setToggleState(viewMode == ViewMode::timestamps, juce::dontSendNotification);
    jsonButton.setToggleState(viewMode == ViewMode::json, juce::dontSendNotification);
}

void ResultView::setSettingsStore(std::shared_ptr<desktop::settings::Store> settingsStore)
{
    settings = std::move(settingsStore);
    if (settings != nullptr)
        setViewMode(static_cast<ViewMode>(juce::jlimit(0, 2, settings->getIntValue("result.viewMode", 0))));
}

void ResultView::copyText()
{
    if (displayText.isNotEmpty())
    {
        juce::SystemClipboard::copyTextToClipboard(displayText);
        showOperationStatus(juce::String(u8"Текст скопирован"));
    }
}

void ResultView::setViewMode(ViewMode mode)
{
    viewMode = mode;
    if (settings != nullptr)
        settings->setValue("result.viewMode", static_cast<int>(mode));
    if (mode == ViewMode::json)
        updateJsonPanel();
    else if (mode == ViewMode::timestamps)
        wordsTable.updateContent();

    textEditor.setVisible(mode == ViewMode::text);
    wordsTable.setVisible(mode == ViewMode::timestamps);
    jsonEditor.setVisible(mode == ViewMode::json);
    timestampsButton.setToggleState(mode == ViewMode::timestamps, juce::dontSendNotification);
    jsonButton.setToggleState(mode == ViewMode::json, juce::dontSendNotification);
}

void ResultView::saveDocument(bool json)
{
    const auto extension = json ? "json" : "txt";
    const auto baseName = sourceName.isNotEmpty() ? juce::File::createLegalFileName(sourceName)
                                                  : juce::String("transcription");
    saveChooser = std::make_unique<juce::FileChooser>(
        json ? juce::String(u8"Сохранить JSON") : juce::String(u8"Сохранить текст"),
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(baseName + "." + extension),
        "*." + juce::String(extension));

    const auto browserFlags = juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting;
    saveChooser->launchAsync(browserFlags,
                             [safe = juce::Component::SafePointer<ResultView>(this), json](const juce::FileChooser& chooser)
                             {
                                 if (safe != nullptr && chooser.getResult() != juce::File())
                                     safe->saveToFile(chooser.getResult(), json);
                             });
}

void ResultView::saveToFile(const juce::File& file, bool json)
{
    const auto content = json ? juce::String::fromUTF8(makeCurrentResult().toJson().c_str()) : displayText;
    if (file.replaceWithData(content.toUTF8().getAddress(), content.getNumBytesAsUTF8()))
        showOperationStatus(juce::String(u8"Сохранено: ") + file.getFileName());
    else
        showOperationStatus(juce::String(u8"Не удалось сохранить файл"), true);
}

void ResultView::showOperationStatus(const juce::String& message, bool isError)
{
    operationStatus.setColour(juce::Label::textColourId,
                              isError ? juce::Colour(0xffc63f3f) : findColour(juce::Label::textColourId));
    operationStatus.setText(message, juce::dontSendNotification);
    operationStatus.setTooltip(message);
    startTimer(4'000);
}

void ResultView::timerCallback()
{
    stopTimer();
    operationStatus.setText(juce::String(), juce::dontSendNotification);
}

void ResultView::resized()
{
    auto area = getLocalBounds();
    information.setBounds(area.removeFromTop(28).reduced(0, 2));
    area.removeFromTop(3);

    auto primaryButtons = area.removeFromTop(32);
    copyButton.setBounds(primaryButtons.removeFromLeft(125).reduced(0, 2));
    primaryButtons.removeFromLeft(6);
    timestampsButton.setBounds(primaryButtons.removeFromLeft(115).reduced(0, 2));
    primaryButtons.removeFromLeft(6);
    jsonButton.setBounds(primaryButtons.removeFromLeft(75).reduced(0, 2));
    area.removeFromTop(3);

    auto exportButtons = area.removeFromTop(32);
    exportTextButton.setBounds(exportButtons.removeFromLeft(125).reduced(0, 2));
    exportButtons.removeFromLeft(6);
    exportJsonButton.setBounds(exportButtons.removeFromLeft(125).reduced(0, 2));
    exportButtons.removeFromLeft(10);
    operationStatus.setBounds(exportButtons.reduced(0, 2));
    area.removeFromTop(5);

    textEditor.setBounds(area);
    wordsTable.setBounds(area);
    jsonEditor.setBounds(area);
}
