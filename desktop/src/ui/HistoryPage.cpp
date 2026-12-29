#include "ui/HistoryPage.h"

namespace
{
juce::String makeParametersJson(std::uint32_t threads)
{
    juce::DynamicObject::Ptr parameters = new juce::DynamicObject();
    parameters->setProperty("beam", 4);
    parameters->setProperty("threads", static_cast<int>(threads));
    parameters->setProperty("paragraphs", true);
    parameters->setProperty("context_score", 1.5);
    return juce::JSON::toString(juce::var(parameters.get()), true);
}

juce::String timestamp(const juce::Time& time)
{
    return juce::String::formatted("%02d.%02d.%04d %02d:%02d",
                                   time.getDayOfMonth(), time.getMonth() + 1, time.getYear(),
                                   time.getHours(), time.getMinutes());
}
} // namespace

HistoryPage::HistoryPage(std::shared_ptr<desktop::settings::Store> settingsStore)
    : store(std::make_unique<desktop::history::Store>(desktop::history::Store::defaultDatabaseFile())),
      settings(std::move(settingsStore))
{
    title.setText(juce::String(u8"История транскрибаций"), juce::dontSendNotification);
    title.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    addAndMakeVisible(title);

    searchLabel.setText(juce::String(u8"Поиск"), juce::dontSendNotification);
    searchLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(searchLabel);
    searchEditor.setMultiLine(false);
    searchEditor.setTextToShowWhenEmpty(juce::String(u8"Текст или имя файла"), juce::Colours::grey);
    searchEditor.onTextChange = [this] { startTimer(250); };
    searchEditor.onReturnKey = [this] { stopTimer(); reload(); };
    addAndMakeVisible(searchEditor);

    sourceCombo.addItem(juce::String(u8"Все источники"), 1);
    sourceCombo.addItem(juce::String(u8"Файл"), 2);
    sourceCombo.addItem(juce::String(u8"Микрофон"), 3);
    sourceCombo.setSelectedId(settings != nullptr ? juce::jlimit(1, 3, settings->getIntValue("history.source", 1)) : 1,
                              juce::dontSendNotification);
    sourceCombo.onChange = [this]
    {
        if (settings != nullptr)
            settings->setValue("history.source", sourceCombo.getSelectedId());
        reload();
    };
    addAndMakeVisible(sourceCombo);

    languageCombo.onChange = [this]
    {
        if (settings != nullptr)
            settings->setValue("history.language", languageCombo.getSelectedId() > 1 ? languageCombo.getText()
                                                                                     : juce::String());
        reload();
    };
    addAndMakeVisible(languageCombo);

    periodCombo.addItem(juce::String(u8"За всё время"), 1);
    periodCombo.addItem(juce::String(u8"Сегодня"), 2);
    periodCombo.addItem(juce::String(u8"Последние 7 дней"), 3);
    periodCombo.addItem(juce::String(u8"Последние 30 дней"), 4);
    periodCombo.setSelectedId(settings != nullptr ? juce::jlimit(1, 4, settings->getIntValue("history.period", 1)) : 1,
                              juce::dontSendNotification);
    periodCombo.onChange = [this]
    {
        if (settings != nullptr)
            settings->setValue("history.period", periodCombo.getSelectedId());
        reload();
    };
    addAndMakeVisible(periodCombo);

    deleteButton.onClick = [this] { confirmDelete(); };
    addAndMakeVisible(deleteButton);
    clearButton.onClick = [this] { confirmClear(); };
    addAndMakeVisible(clearButton);

    description.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(description);

    entriesList.setModel(this);
    entriesList.setRowHeight(76);
    entriesList.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(entriesList);
    addChildComponent(resultView);
    resultView.setSettingsStore(settings);

    reload();
}

void HistoryPage::focusSearch()
{
    searchEditor.grabKeyboardFocus();
    searchEditor.selectAll();
}

ResultView& HistoryPage::getResultView() noexcept
{
    return resultView;
}

bool HistoryPage::addFileResult(const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
                                std::optional<double> durationSeconds, std::uint32_t threads)
{
    HistoryEntry entry;
    entry.result = result;
    entry.source = HistorySource::file;
    entry.sourceFile = sourceFile;
    entry.sourceName = sourceFile.getFileName();
    entry.durationSeconds = durationSeconds;
    entry.parametersJson = makeParametersJson(threads);

    const auto id = store->add(entry);
    if (! id.has_value())
    {
        showStoreError();
        return false;
    }

    reload(*id);
    return true;
}

bool HistoryPage::addMicrophoneResult(const desktop::asr::TranscriptionResult& result,
                                      const juce::String& deviceName, double durationSeconds,
                                      std::uint32_t threads)
{
    HistoryEntry entry;
    entry.result = result;
    entry.source = HistorySource::microphone;
    entry.sourceName = deviceName;
    entry.durationSeconds = durationSeconds;
    entry.parametersJson = makeParametersJson(threads);

    const auto id = store->add(entry);
    if (! id.has_value())
    {
        showStoreError();
        return false;
    }

    reload(*id);
    return true;
}

desktop::history::Query HistoryPage::makeQuery() const
{
    desktop::history::Query query;
    query.search = searchEditor.getText().trim();
    if (sourceCombo.getSelectedId() == 2)
        query.source = HistorySource::file;
    else if (sourceCombo.getSelectedId() == 3)
        query.source = HistorySource::microphone;
    if (languageCombo.getSelectedId() > 1)
        query.language = languageCombo.getText();

    if (periodCombo.getSelectedId() > 1)
    {
        const auto now = juce::Time::getCurrentTime();
        auto start = juce::Time(now.getYear(), now.getMonth(), now.getDayOfMonth(), 0, 0);
        if (periodCombo.getSelectedId() == 3)
            start -= juce::RelativeTime::days(6);
        else if (periodCombo.getSelectedId() == 4)
            start -= juce::RelativeTime::days(29);
        query.fromMilliseconds = start.toMilliseconds();
    }
    return query;
}

void HistoryPage::reload(std::optional<std::int64_t> selectId)
{
    if (! selectId.has_value() && juce::isPositiveAndBelow(entriesList.getSelectedRow(), static_cast<int>(entries.size())))
        selectId = entries[static_cast<std::size_t>(entriesList.getSelectedRow())].id;

    entries = store->query(makeQuery());
    updateLanguageFilter();
    entriesList.updateContent();

    int rowToSelect = -1;
    if (selectId.has_value())
    {
        for (std::size_t index = 0; index < entries.size(); ++index)
        {
            if (entries[index].id == *selectId)
            {
                rowToSelect = static_cast<int>(index);
                break;
            }
        }
    }
    if (rowToSelect < 0 && ! entries.empty())
        rowToSelect = 0;
    entriesList.selectRow(rowToSelect);

    if (store->getError().isNotEmpty())
        showStoreError();
    else
    {
        description.setColour(juce::Label::textColourId, findColour(juce::Label::textColourId));
        description.setText(juce::String(u8"Найдено записей: ") + juce::String(entries.size())
                                + juce::String(u8"  •  ") + desktop::history::Store::defaultDatabaseFile().getFullPathName(),
                            juce::dontSendNotification);
        description.setTooltip(desktop::history::Store::defaultDatabaseFile().getFullPathName());
    }
    updateButtons();
}

void HistoryPage::updateLanguageFilter()
{
    const auto previous = languageCombo.getSelectedId() > 1
                              ? languageCombo.getText()
                              : (settings != nullptr ? settings->getValue("history.language") : juce::String());
    languageCombo.clear(juce::dontSendNotification);
    languageCombo.addItem(juce::String(u8"Все языки"), 1);
    auto selectedId = 1;
    auto nextId = 2;
    for (const auto& language : store->getLanguages())
    {
        languageCombo.addItem(juce::String::fromUTF8(language.c_str()), nextId);
        if (previous == juce::String::fromUTF8(language.c_str()))
            selectedId = nextId;
        ++nextId;
    }
    languageCombo.setSelectedId(selectedId, juce::dontSendNotification);
}

int HistoryPage::getNumRows()
{
    return static_cast<int>(entries.size());
}

void HistoryPage::paintListBoxItem(int rowNumber, juce::Graphics& graphics, int width, int height,
                                   bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow(rowNumber, static_cast<int>(entries.size())))
        return;

    const auto& entry = entries[static_cast<std::size_t>(rowNumber)];
    if (rowIsSelected)
        graphics.fillAll(findColour(juce::ListBox::backgroundColourId).contrasting(0.12F));

    auto area = juce::Rectangle<int>(0, 0, width, height).reduced(10, 7);
    graphics.setColour(findColour(juce::Label::textColourId));
    graphics.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    graphics.drawFittedText(entry.sourceName, area.removeFromTop(21), juce::Justification::centredLeft, 1);

    graphics.setFont(juce::FontOptions(12.0f));
    graphics.setColour(findColour(juce::Label::textColourId).withAlpha(0.7F));
    const auto metadata = timestamp(entry.created) + juce::String(u8"  •  ")
                          + juce::String::fromUTF8(entry.result.language.c_str())
                          + (entry.source == HistorySource::file ? juce::String(u8"  •  Файл")
                                                                 : juce::String(u8"  •  Микрофон"));
    graphics.drawFittedText(metadata, area.removeFromTop(18), juce::Justification::centredLeft, 1);

    const auto snippet = juce::String::fromUTF8(entry.result.text.c_str()).replaceCharacters("\r\n", "  ");
    graphics.drawFittedText(snippet, area, juce::Justification::centredLeft, 1);
}

void HistoryPage::selectedRowsChanged(int lastRowSelected)
{
    if (! juce::isPositiveAndBelow(lastRowSelected, static_cast<int>(entries.size())))
    {
        resultView.clear();
        updateButtons();
        return;
    }

    const auto& entry = entries[static_cast<std::size_t>(lastRowSelected)];
    resultView.showResult(entry.result,
                          entry.source == HistorySource::file ? juce::String(u8"Файл")
                                                              : juce::String(u8"Микрофон"),
                          entry.sourceName, entry.durationSeconds);
    updateButtons();
}

void HistoryPage::confirmDelete()
{
    const auto row = entriesList.getSelectedRow();
    if (! juce::isPositiveAndBelow(row, static_cast<int>(entries.size())))
        return;

    const auto id = entries[static_cast<std::size_t>(row)].id;
    const auto options = juce::MessageBoxOptions {}
        .withIconType(juce::MessageBoxIconType::WarningIcon)
        .withTitle(juce::String(u8"Удалить запись?"))
        .withMessage(juce::String(u8"Выбранная транскрибация будет удалена без возможности восстановления."))
        .withButton(juce::String(u8"Удалить"), 1)
        .withButton(juce::String(u8"Отмена"), 0);
    confirmationBox = juce::AlertWindow::showScopedAsync(
        options,
        [safe = juce::Component::SafePointer<HistoryPage>(this), id](int result)
        {
            if (result == 1 && safe != nullptr)
            {
                if (safe->store->remove(id))
                    safe->reload();
                else
                    safe->showStoreError();
            }
        });
}

void HistoryPage::confirmClear()
{
    const auto options = juce::MessageBoxOptions {}
        .withIconType(juce::MessageBoxIconType::WarningIcon)
        .withTitle(juce::String(u8"Очистить всю историю?"))
        .withMessage(juce::String(u8"Все транскрибации будут удалены без возможности восстановления."))
        .withButton(juce::String(u8"Очистить"), 1)
        .withButton(juce::String(u8"Отмена"), 0);
    confirmationBox = juce::AlertWindow::showScopedAsync(
        options,
        [safe = juce::Component::SafePointer<HistoryPage>(this)](int result)
        {
            if (result == 1 && safe != nullptr)
            {
                if (safe->store->clear())
                    safe->reload();
                else
                    safe->showStoreError();
            }
        });
}

void HistoryPage::showStoreError()
{
    description.setColour(juce::Label::textColourId, juce::Colour(0xffc63f3f));
    const auto message = juce::String(u8"История недоступна: ") + store->getError();
    description.setText(message, juce::dontSendNotification);
    description.setTooltip(message);
    updateButtons();
}

void HistoryPage::updateButtons()
{
    deleteButton.setEnabled(store->isAvailable()
                            && juce::isPositiveAndBelow(entriesList.getSelectedRow(), static_cast<int>(entries.size())));
    clearButton.setEnabled(store->isAvailable());
}

void HistoryPage::timerCallback()
{
    stopTimer();
    reload();
}

void HistoryPage::resized()
{
    auto area = getLocalBounds().reduced(24, 18);
    title.setBounds(area.removeFromTop(34));
    area.removeFromTop(4);

    auto search = area.removeFromTop(34);
    searchLabel.setBounds(search.removeFromLeft(80));
    searchEditor.setBounds(search);
    area.removeFromTop(6);

    auto filters = area.removeFromTop(34);
    clearButton.setBounds(filters.removeFromRight(130).reduced(2, 0));
    deleteButton.setBounds(filters.removeFromRight(120).reduced(2, 0));
    filters.removeFromRight(8);
    sourceCombo.setBounds(filters.removeFromLeft(155));
    filters.removeFromLeft(6);
    languageCombo.setBounds(filters.removeFromLeft(135));
    filters.removeFromLeft(6);
    periodCombo.setBounds(filters.removeFromLeft(175));
    area.removeFromTop(6);

    description.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);
    entriesList.setBounds(area.removeFromLeft(juce::jmin(330, area.getWidth() / 3)));
    area.removeFromLeft(20);
    resultView.setBounds(area);
}
