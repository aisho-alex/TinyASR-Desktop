#include "asr/AsrJson.h"

#include <cmath>
#include <utility>

namespace desktop::asr
{
namespace
{
juce::var parseJson(const char* json)
{
    if (json == nullptr)
        return juce::var();

    juce::var parsed;
    const auto result = juce::JSON::parse(juce::String::fromUTF8(json), parsed);
    if (result.failed())
        throw AsrError("TinyASR вернул некорректный JSON: " + result.getErrorMessage().toStdString());

    return parsed;
}

const juce::Array<juce::var>* requireArray(const juce::var& value, const std::string& context)
{
    const auto* array = value.getArray();
    if (array == nullptr)
        throw AsrError("TinyASR вернул неожиданный формат: " + context + " должно быть массивом");
    return array;
}

double requiredNumber(const juce::DynamicObject& object, const juce::Identifier& name)
{
    const auto value = object.getProperty(name);
    if (! value.isDouble() && ! value.isInt() && ! value.isInt64())
        throw AsrError("TinyASR вернул слово без числового поля " + name.toString().toStdString());

    const auto number = static_cast<double>(value);
    if (! std::isfinite(number))
        throw AsrError("TinyASR вернул нечисловой таймкод");
    return number;
}

std::optional<double> optionalNumber(const juce::DynamicObject& object, const juce::Identifier& name)
{
    const auto value = object.getProperty(name);
    if (value.isVoid())
        return std::nullopt;
    if (! value.isDouble() && ! value.isInt() && ! value.isInt64())
        throw AsrError("TinyASR вернул нечисловое поле " + name.toString().toStdString());

    const auto number = static_cast<double>(value);
    if (! std::isfinite(number))
        throw AsrError("TinyASR вернул нечисловое поле " + name.toString().toStdString());
    return number;
}

Word parseWord(const juce::var& value)
{
    const auto* object = value.getDynamicObject();
    if (object == nullptr)
        throw AsrError("TinyASR вернул элемент списка слов не в форме объекта");

    const auto text = object->getProperty("text");
    if (! text.isString())
        throw AsrError("TinyASR вернул слово без текстового поля text");

    Word word;
    word.text = text.toString().toStdString();
    word.start = requiredNumber(*object, "start");
    word.end = requiredNumber(*object, "end");

    const auto join = object->getProperty("join");
    if (! join.isVoid())
    {
        if (! join.isBool())
            throw AsrError("TinyASR вернул небулево поле join");
        word.hasJoin = true;
        word.join = static_cast<bool>(join);
    }

    return word;
}

std::vector<Word> parseWordArray(const juce::var& value, const std::string& context)
{
    if (value.isVoid())
        return {};

    const auto* array = requireArray(value, context);
    std::vector<Word> words;
    words.reserve(static_cast<std::size_t>(array->size()));
    for (const auto& item : *array)
        words.push_back(parseWord(item));
    return words;
}
} // namespace

std::vector<Word> parseWordsJson(const char* json)
{
    return parseWordArray(parseJson(json), "результат");
}

TranscriptionResult parseTranscriptionResultJson(const char* json)
{
    const auto parsed = parseJson(json);
    const auto* object = parsed.getDynamicObject();
    if (object == nullptr)
        throw AsrError("Результат TinyASR должен быть JSON-объектом");

    TranscriptionResult result;
    const auto language = object->getProperty("language");
    const auto text = object->getProperty("text");
    if (! language.isString() || ! text.isString())
        throw AsrError("В JSON результата нет строковых полей language/text");

    result.language = language.toString().toStdString();
    result.languageProbability = optionalNumber(*object, "language_probability");
    result.text = text.toString().toStdString();
    result.words = parseWordArray(object->getProperty("words"), "words");
    return result;
}

std::vector<StreamingEvent> parseStreamingEventsJson(const char* json)
{
    const auto parsed = parseJson(json);
    if (parsed.isVoid())
        return {};

    const auto* array = requireArray(parsed, "список событий");
    std::vector<StreamingEvent> events;
    events.reserve(static_cast<std::size_t>(array->size()));

    for (const auto& item : *array)
    {
        const auto* object = item.getDynamicObject();
        if (object == nullptr)
            throw AsrError("TinyASR вернул событие не в форме объекта");

        StreamingEvent event;
        const auto type = object->getProperty("type").toString();
        if (type == "commit")
            event.type = StreamingEvent::Type::commit;
        else if (type == "replace")
            event.type = StreamingEvent::Type::replace;
        else if (type == "partial")
            event.type = StreamingEvent::Type::partial;
        else if (type == "eou")
            event.type = StreamingEvent::Type::endOfTurn;

        event.words = parseWordArray(object->getProperty("words"), "words");
        event.open = parseWordArray(object->getProperty("open"), "open");
        event.tail = parseWordArray(object->getProperty("tail"), "tail");
        event.at = optionalNumber(*object, "at");
        event.probability = optionalNumber(*object, "p");
        events.push_back(std::move(event));
    }

    return events;
}
} // namespace desktop::asr
