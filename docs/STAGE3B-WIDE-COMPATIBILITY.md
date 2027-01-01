# Stage 3B handed-down handheld Wide compatibility observations

The bundled `app/src/main/assets/db/duo_wide_compatibility.csv` is the 122 observations supplied by Krystovirus in “GBA Duo широкий экран по играм - Широкий экран.csv”. The byte-exact original upload is preserved separately at `docs/compatibility/duo_wide_compatibility-original.csv` (SHA-256 `b049a327e9e1c9d3017e8f15e444f21a7da96d8242e8e9cf1c880b04fa58dcd3`). The app asset has one generated index column and normalized quoting; all 122 × 5 original data cells and the header have been independently compared and are exact. It is not a new game-compatibility certification.

The entries have platform, title, observed result, recommendation and edge notes, but no ROM CRC or product/game code. Matching intentionally uses only exact platform + complete filename stem after canonical Unicode, case and whitespace normalization. Region/version/translation tags and punctuation are kept. Similar, alternate, tagged, or ambiguous titles are left unknown; never infer or install a ROM patch.

Runtime precedence:
1. Manual Native Wide/Original made in the game menu is persisted by platform + actual staged cartridge SHA-256. Auto clears that preference.
2. Auto honors the game's recognized native Wide ROM marker.
3. Auto requests real native Wide for an exact match recommended “Включать”.
4. For “Выключить”, “Не нужен”, or unknown titles, Auto asks the core to keep its original ratio unless a recognized intentional marker exists.

A wide recommendation is empirical and title-level. Even a matching filename isn't a verified ROM identity. Forced Native Wide can reveal partially populated/unmasked tiles. Displayed frame geometry follows the native runtime and does not stretch a narrower frame. Notes are presented as user observations, not compatibility guarantees. No ROMs, screenshots or patch payloads are contained in this table.
