# EDRDG dictionary data

Two files of the Japanese text pass are made from data of the Electronic Dictionary Research and Development Group (EDRDG), https://www.edrdg.org/.

| File | Made from |
|---|---|
| `tools/assets/joyo_kanji.json` | KANJIDIC2: the characters of grades 1 to 8 (the 2,136 Joyo kanji) |
| `tools/assets/ja_fallback_readings.json` | JMdict and KANJIDIC2: the words and readings the replacements were chosen from (an uncommon word or kanji is replaced by a common word, kana only where nothing fits) |

The data is used under the Creative Commons Attribution-ShareAlike 4.0 licence (CC BY-SA 4.0), https://creativecommons.org/licenses/by-sa/4.0/. Both files are in this folder's licence terms: a copy or an edit of them stays CC BY-SA 4.0 and keeps this credit.

They are read at build time. The game itself carries only the replaced text in the Japanese subtitles, HUD and menus; no dictionary data is on the disc.
