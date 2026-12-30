# Speech test fixtures

Оба файла преобразованы в mono PCM WAV 16 kHz и предназначены только для автоматических integration-тестов. Ожидаемые подстроки: `достопримечательности` (русский) и `surprised` (английский).

## `russian.wav`

- Текст: «По утрам они ездили осматривать достопримечательности, по вечерам участвовали в национальных удовольствиях».
- Источник речи: Mozilla Common Voice, как указано в исходном `desktop/TESTING.md` проекта. Common Voice распространяется под CC0: https://commonvoice.mozilla.org/
- Файл восстановлен из ранее созданного проектного `desktop/build/Release/Testing/speech-integration/russian.mp3`; исходный clip ID в старом test metadata не сохранился.
- SHA-256 WAV: `5a163f8c158de568241f2de7ab3ede78da305a4d372b460331b18b22f83b01f7`.

## `english.wav`

- Начало записи: “Chapter 1. Mrs Rachel Lynde is surprised…”, глава из *Anne of Green Gables*.
- Исходный LibriSpeech clip: `103-1240-0000.flac` (`train-clean-100`).
- LibriSpeech: https://www.openslr.org/12/ — CC BY 4.0.
- Промежуточный mirror: Resemblyzer, файл `audio_data/librispeech_train-clean-100/103-1240-0000.flac`, commit `15d828edebe06bc72b9cabc8ef8ca5ab2cb457ce`.
- Immutable source URL: https://raw.githubusercontent.com/resemble-ai/Resemblyzer/15d828edebe06bc72b9cabc8ef8ca5ab2cb457ce/audio_data/librispeech_train-clean-100/103-1240-0000.flac
- Преобразование: `ffmpeg -i 103-1240-0000.flac -ac 1 -ar 16000 english.wav`.
- SHA-256 WAV: `3d468482d3d870ae8a959d0d7cbf914972036776a5117ada88d33dde29ace9eb`.
