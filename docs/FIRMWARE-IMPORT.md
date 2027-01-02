> **0.3.2 Restored** | [Private build, installation, firmware and tests](../RESTORED-RU.md). The historical Stage 3B notes below describe the base release.

# Local firmware import / Импорт локальных firmware

In the ROM library, open **Firmware** (in the platform tab strip). For a specific slot, press **Импорт** (Import) or **Заменить** (Replace). Android's document picker lets you choose your own legally obtained file. BitPrism16 does not download firmware, request broad storage access, or bundle proprietary firmware. No file-picker grant is persisted. Reopen the game after importing; configured files live in the app-private `filesDir/saves/firmware` directory, except the FDS BIOS which retains FCEUmm's existing `filesDir/saves/disksys.rom` location. Back up files you own separately before uninstalling.

If a core rejects a game due to a recognized required firmware slot, a dialog lists the needed file names and lengths. **Импорт firmware** opens the library importer with the first required slot listed first. Relaunch the game afterward.

The slot fixes the destination name. Filename checks are case-insensitive; `.bin` is allowed as an alias for the corresponding `.rom` chip slot. Sizes are validated while streaming; a rejected replacement preserves the previous file. No authenticity or compatibility of a dump is implied by length alone.

| Slot / canonical stored name | Length (bytes) |
| --- | ---: |
| `dsp1.rom`, `dsp1b.rom`, `dsp2.rom`, `dsp3.rom`, `dsp4.rom` | 8192 each |
| `st010.rom`, `st011.rom` | 53248 each |
| `st018.rom` | 163840 |
| `cx4.rom` | 3072 |
| `sgb_boot.bin`, `sgb2_boot.bin` | 256 each |
| `sgb-cart.gb` (separate SGB cartridge slot, choose a local `.gb` or `.gbc` file) | 32768–8388608 |
| `tgd-window.bin` (FCEUmm mapper 562 only) | 32 or 2048 |
| `disksys.rom` (Famicom Disk System BIOS, stored directly in `filesDir/saves`) | 8192 |

Откройте **Firmware** в строке вкладок библиотеки, выберите нужный слот и нажмите **Импорт**. Для замены уже импортированного файла нажмите **Заменить**. Приложение принимает только указанные выше имена (для специального слота SGB — локальный `.gb`/`.gbc`), проверяет длину и хранит файлы в приватном каталоге приложения. Для Famicom Disk System выберите слот `disksys.rom` (8192 байта); прежнее расположение в приватной папке `filesDir/saves` сохранено. Перезапустите игру после установки. Используйте только свои законно полученные файлы. Отдельно сохраняйте свои оригиналы перед удалением приложения. Длина не подтверждает подлинность содержимого.

## Host smoke test (generated filler, no firmware)

```sh
classes=$(mktemp -d)
javac -d "$classes" app/src/main/java/com/bitprism16/firmware/FirmwareStore.java scripts/Stage3BFirmwareImportSmoke.java
java -cp "$classes" Stage3BFirmwareImportSmoke
```

The native launch diagnostic capture can also be tested without ROMs or firmware:

```sh
c++ -std=c++20 scripts/stage3b_firmware_diagnostic_smoke.cpp -o /tmp/bp-firmware-diagnostic
/tmp/bp-firmware-diagnostic
```

With the host FCEUmm plugin built, verify the actual wrapper rejects a synthetic FDS disk when the BIOS is missing or malformed, and forwards the exact diagnostic:

```sh
c++ -std=c++20 -Iplugin-sdk/include -Inative-engine scripts/stage3b_fds_firmware_transport_smoke.cpp native-engine/router/runtime_router.cpp -ldl -o /tmp/bp-fds-firmware-transport
/tmp/bp-fds-firmware-transport /path/to/host/libfceumm_prism_plugin.so
```
