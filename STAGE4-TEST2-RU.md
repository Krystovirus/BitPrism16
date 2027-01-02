# BitPrism16 0.4.0 · Stage 4 · Test 2

2 января 2027 · тестовая ARM64-сборка для Android 9+ · com.bitprism16.restored · versionCode 401

Подпись совпадает с Test 1 и Stage 3C. Резервная копия сохранений рекомендуется перед обновлением. Для возврата к более раннему APK Android может потребовать удаления приложения. Ключ подписи в исходники не входит.

## Как проверить второй экран

Откройте картридж MD или ZIP с одной игрой и подключите второй экран. При известной ревизии появится вкладка «Игра» или «Кнопки». «Deck» открывает привычные графические настройки, Wide и три слота. Без точного совпадения остаётся обычный Command Deck. Вкладка «Игра» читает WRAM до 10 раз в секунду только пока открыта. На заставке доступны подсказки, а в распознанной сцене — игровые показатели. Изменённые в самой игре раскладки могут отличаться от стандартных подсказок.

Для первой проверки удобен Sonic 2. Запустите одиночную игру в Emerald Hill, соберите кольца и переключитесь с карты на кнопки и обратно. Золотая точка на схеме обозначает игрока. Схема показывает блоки столкновений вокруг персонажа, без отрисовки игровых ресурсов, объектов, врагов и секретов. Если данных о рельефе нет, останутся счётчики. Для Golden Axe проверьте смену показателей после расходования магии, для Shinobi III — после броска сюрикена.

## Что входит

- База MD содержит 107 профилей и 250 идентификаторов SHA-1. Для 19 профилей включено чтение игровых показателей на 20 проверенных образах. У TMNT два варианта. Из 312 образов MD, использованных при прогоне, ещё 51 получил только справку по кнопкам. Остальные используют обычный Deck.
- Адаптированы справки по 104 модулям [MD Companion](https://github.com/MDCompanion/md-companion) и выбранные алгоритмы чтения. Добавлены отдельные маршруты Sonic & Knuckles, Knuckles in Sonic 2 и TMNT. В модуле Speedball 2 не было готовой раскладки. Внешние патчи, макросы, исполнение Rust-модулей и полная функциональность всех страниц MD Companion в этот тест не входят.
- На NES и SNES активированы 28 дополнительных профилей из подготовленного набора. Они дают строку счётчиков на втором экране. При нехватке места строку можно прокрутить. Совпадение проверяется для всего распакованного файла, включая заголовок. Другие патчи и ревизии требуют проверки. Название само по себе профиль не включает.
- Все новые профили предназначены для чтения. Слоты, SRAM и выбор графики отделены от игровых показателей. Маршруты Triforge и профили GB, GBC, GBA, SMS, GG и FDS не менялись.

## Поддержка живых показателей Mega Drive

| Игра | Проверенные образы | Рельеф |
|---|---:|---|
| Aladdin | 1 | — |
| Contra: Hard Corps | 1 | — |
| Castlevania: Bloodlines | 1 | — |
| Golden Axe | 1 | — |
| Golden Axe II | 1 | — |
| Golden Axe III | 1 | — |
| Streets of Rage 2 | 1 | — |
| QuackShot Starring Donald Duck | 1 | — |
| Sonic the Hedgehog | 1 | Да |
| Sonic the Hedgehog 2 | 1 | Да |
| Sonic 3 & Knuckles | 1 | Да |
| World of Illusion Starring Mickey Mouse & Donald Duck | 1 | — |
| Rolo to the Rescue | 1 | — |
| Taz-Mania | 1 | — |
| Tiny Toon Adventures: Buster's Hidden Treasure | 1 | — |
| Shinobi III: Return of the Ninja Master | 1 | — |
| Sonic & Knuckles | 1 | Да |
| Knuckles in Sonic 2 | 1 | Да |
| TMNT · The Hyperstone Heist | 2 | — |

## Дополнительные профили Nintendo

| Система | Игра | Показатели |
|---|---|---|
| NES | Arkanoid | жизни |
| NES | Bubble Bobble | враги, уровень id, жизни |
| NES | Contra Force | жизни |
| NES | Galaga Demons Of Death | жизни |
| NES | Ice Climber | блоки |
| NES | Jackal | жизни |
| NES | Pac Man Namco | жизни |
| NES | Smash TV | жизни |
| NES | Teenage Mutant Ninja Turtles IIThe Arcade Game | здоровье |
| NES | Teenage Mutant Ninja Turtles Tournament Fighters | hp врага, здоровье |
| SNES | Donkey Kong Country | жизни, бананы |
| SNES | Donkey Kong Country 2: Diddy's Kong Quest | жизни, монеты, кремкоины, монеты dk |
| SNES | Mighty Morphin Power Rangers: The Movie | продолжения, жизни 1p, hp 1p, сила 1p |
| SNES | Super Metroid | энергия, ракеты, суперракеты, силовые бомбы |
| SNES | Aero Fighters | жизни |
| SNES | Darius Twin | жизни |
| SNES | Final Fight2 | здоровье, жизни |
| SNES | Final Fight3 | здоровье, жизни |
| SNES | Joe And Mac2Lost In The Tropics | здоровье, жизни |
| SNES | King Of Dragons | здоровье |
| SNES | Knights Of The Round | здоровье |
| SNES | Pirates Of Dark Water | здоровье, жизни |
| SNES | Popn Twin Bee | здоровье |
| SNES | Run Saber | здоровье |
| SNES | Sonic Blast Man II | здоровье, жизни |
| SNES | Super Double Dragon | жизни |
| SNES | Super Smash TV | жизни |
| SNES | Teenage Mutant Ninja Turtles IVTurtles In Time | жизни |

## Проверки и ограничения

На Windows в GX Wide выполнено 145 902 кадра с 312 MD, 37 SMS и 25 GG. На каждом образе проверены видеовыход, получение аудиобуферов, смена режима, запись и восстановление слота, запрет записи WRAM, границы чтения и доступность памяти только для MD. В проверке MD первый прогон охватил 71 образ по 3000 кадров. Для 12 из них повторён другой ввод по 6600 кадров. С каждой тридцатой итерации сохранялся снимок для JVM-проверки. Все 20 выбранных образов показали как минимум по одному активному и одному неактивному состоянию. На пяти вариантах Sonic получены непустые схемы. Снимки не входят в дистрибутив.

Для NES и SNES вспомогательный прогон на ПК использовал libretro FCEUmm и Snes9x. На каждом выбранном образе зафиксированы изменения как минимум одного счётчика. Точность каждого значения на всех уровнях, меню, заставках и в мультиплеере не подтверждена. Некоторые показатели могут сохранять последнее значение при паузе или на переходах. Android-версия SNES использует bsnes-hd. Физический двухэкранный Android в этом тесте не проверялся.

Источники и лицензии указаны в assets/licenses/sega/MD-Companion.txt и assets/licenses/Companion-profiles.txt. Сведения о сборке и об ограничениях GX Wide находятся в [инструкции Test 1](STAGE4-RU.md). После сборки дополнительно запустите следующие проверки из корня.

    python scripts/verify_stage4_profiles.py app/build/outputs/apk/prerelease/app-prerelease.apk
    python scripts/verify_stage3c.py app/build/outputs/apk/prerelease/app-prerelease.apk
    python scripts/verify_release_notices.py app/build/outputs/apk/prerelease/app-prerelease.apk

Скомпилируйте MdHud.java и ProfileRoutes.java из tests/stage4 с app/build/tmp/kotlin-classes/prerelease и kotlin-stdlib 2.1.10 в classpath. Запуск MdHud без параметров проверяет таблицы и синтетические сценарии. Для полного повтора передайте папки снимков обычного и альтернативного прогона. Утилита CaptureMd.cpp собирается тем же способом, что test.cpp. В новой временной папке используйте CaptureMd.exe cart.md 3000 ID-SHA1.bin или CaptureMd.exe cart.md 6600 ID-SHA1.bin alt. Подставьте имя без дефисов и SHA-1 в нижнем регистре из md_companions.tsv. Давайте каждому запуску отдельный выходной файл. ProfileRoutes принимает путь к корню с подкаталогами MD, NES и SNES, содержащими распакованные файлы.
