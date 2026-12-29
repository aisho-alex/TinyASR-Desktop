#include "asr/AsrTypes.h"

namespace desktop::asr
{
std::string wordsToText(const std::vector<Word>& words)
{
    juce::String output;

    for (const auto& word : words)
    {
        const auto rawText = juce::String::fromUTF8(word.text.c_str());
        const auto text = rawText == "\n" || rawText == "\n\n" ? rawText : rawText.trim();

        if (text.isEmpty())
            continue;

        if (output.isEmpty() || word.join || output.endsWith("\n") || text.startsWith("\n"))
            output += text;
        else
            output += " " + text;
    }

    return output.trim().toStdString();
}

void TranscriptionResult::rebuildText()
{
    text = wordsToText(words);
}

juce::var wordToVar(const Word& word)
{
    juce::DynamicObject::Ptr object = new juce::DynamicObject();
    object->setProperty("text", juce::String::fromUTF8(word.text.c_str()));
    object->setProperty("start", word.start);
    object->setProperty("end", word.end);

    if (word.hasJoin)
        object->setProperty("join", word.join);

    return object.get();
}

juce::var TranscriptionResult::toVar() const
{
    juce::DynamicObject::Ptr object = new juce::DynamicObject();
    object->setProperty("language", juce::String::fromUTF8(language.c_str()));
    object->setProperty("language_probability",
                        languageProbability.has_value() ? juce::var(*languageProbability) : juce::var());
    object->setProperty("text", juce::String::fromUTF8(text.c_str()));

    juce::Array<juce::var> jsonWords;
    jsonWords.ensureStorageAllocated(static_cast<int>(words.size()));
    for (const auto& word : words)
        jsonWords.add(wordToVar(word));

    object->setProperty("words", jsonWords);
    return object.get();
}

std::string TranscriptionResult::toJson(bool formatted) const
{
    return juce::JSON::toString(toVar(), ! formatted).toStdString();
}
} // namespace desktop::asr
