# SpectralSuite_VST3 — ОБЗОР ПРОФФЕСИОНАЛЬНОЙ ПОРТАТИВНОЙ СБОРКИ!!!

Привет, друзья! В этом очередном познавательном README мы разберём два плагина из **LMMS X**, которые вынесены в **два независимых VST3-бинарника** и собраны из цельнометаллического **C++17 / JUCE 8** (да, я и так работаю по 12 часов в неделю, но ради вас постарался).

Размер проекта — меньше двух футбольных полей, но больше зерна риса. И нет, это не фотошоп и не монтаж: оно реально работает под **Windows (64/32-бит)** и **Linux (64/32-бит)** и ничего не гадит в систему. Если этот README окажется для вас абсолютно бесполезен — поставьте звёздочку и сделайте красную кнопку «подписаться» нормальной.

- **`SpectralQ4.vst3`** — динамический и спектральный 24-полосный EQ в тёмной матовой теме (`#111418`, `#1A1F26`, циан-бирюза `#2AD1C9`, янтарь `#F29F4B`, коралл `#F06A5E`). Внутри 64-битная обработка, крутизны 6–96 дБ/окт и Brickwall, M/S, Dynamic EQ, Spectral Dynamics, режимы Character/Phase, анализатор спектра, Undo/Redo и A/B. Идеально ложится даже на микрофон **«Союз»** (просьба не воровать мою инновацию с поп-фильтром) и на вашу **Apollo Solo USB** — даже если вы не знаете, для чего она нужна.
- **`PitchCraft.vst3`** — коррекция питча и тайминга в **тёмной матовой теме** (обсидиан `#111418`, сланец `#1A1F26`, терракотовые блобы `#E07A5F` — без светло-серого фона, который выглядит как понедельник). Включает YIN-детектирование частоты, Scale Snap с настройкой `A4`, 5 алгоритмов детектора, управление формантой/сибилянтами/вибрато, Auto Correct и Undo/Redo.

Оценка обоим плагинам объективно 10 из 10, но по классике ставлю 8 из 10 — потому что я прогуливал уроки информатики, вот вам справка от мамы.

## 4 портативные цели сборки

| Цель | Установщик / архив | Сборка в CI | Статус / примечание |
| :--- | :--- | :--- | :--- |
| **Windows 64-bit (`win-x64`)** | `SpectralSuite_Portable_Setup_win_x64.exe` | MSVC `-A x64` + NSIS `/DARCH=x64` | Основная сборка |
| **Windows 32-bit (`win-x86`)** | `SpectralSuite_Portable_Setup_win_x86.exe` | MSVC `-A Win32` + NSIS `/DARCH=x86` | Основная сборка |
| **Linux 64-bit (`linux-x86_64`)** | `SpectralSuite_Portable_Setup_linux_x86_64.sh` | Ninja + `g++` + POSIX `sh` | Основная сборка |
| **Linux 32-bit (`linux-i686`)** | `SpectralSuite_Portable_Setup_linux_i686.sh` | Контейнер `i386/ubuntu:22.04` + POSIX `sh` | *Best-effort* (`continue-on-error: true`, см. ниже) |

*(Внимание: тесты на то, тянет ли эта сборка Киберпанк в 4K в 60 FPS и даже в X2, не проводились — по факту я здесь ни при чём, я ничего не делал.)*

## 100% портативная структура (мусор в системе? подводит по причине его отсутствия!)

Оба плагина определяют путь к своему бинарнику динамически (`common/PortablePaths.h`):
- **Windows (x64 & x86):** Win32 `GetModuleHandleExW` + `GetModuleFileNameW`.
- **Linux (x86_64 & i686):** `dladdr()` через `<dlfcn.h>` с `std::filesystem::weakly_canonical`.

Хранилище **никогда** не обращается к `%AppData%`, `%LocalAppData%`, `Documents`, `~/.config`, `~/.local/share`, `/usr/lib` или реестру Windows. Дизайну папки 9 из 10, виду 9 из 10, а вот система записи в реестр и `%AppData%` стабильно подводит **по причине её отсутствия**:

```text
<выбранная_папка>/
├── SpectralQ4.vst3/
├── PitchCraft.vst3/
├── SpectralQ4_Data/
│   ├── settings.ini
│   ├── Presets/
│   └── Cache/
├── PitchCraft_Data/
│   ├── settings.ini
│   ├── Presets/
│   └── Cache/
└── PORTABLE_INFO_RU.txt
```

Конечно, я мог бы сказать, что это неплохой способ хранить пресеты на флешке, но я не получу с этого денег, так что просто пользуйтесь бесплатно.

## Использование на Linux Mint / Ubuntu (REAPER)

Установщик `.sh` — это чистый POSIX `sh` самораспаковщик (`sh` + `base64` + `tar`), которому не нужны `sudo`, Flatpak, дополнительные пакеты или две руки, две ноги и другие столовые приборы:

```bash
chmod +x SpectralSuite_Portable_Setup_linux_x86_64.sh

# Интерактивный выбор папки:
./SpectralSuite_Portable_Setup_linux_x86_64.sh

# Или сразу указать любую папку (например, портативную папку VST или USB-флешку):
./SpectralSuite_Portable_Setup_linux_x86_64.sh --dir ~/PortableVST3
```

В **REAPER**: `Options` → `Preferences` → `Plug-ins` → `VST` → `Edit path list` → `Add path...` → укажите выбранную папку (или явно передайте `--dir ~/.vst3`, если хотите хранить плагины там — данные `SpectralQ4_Data/` и `PitchCraft_Data/` всё равно останутся строго рядом с `.vst3`).

## Честный нюанс про 32-бит Linux (`linux-i686`)

Банальный вопрос — апельсиновый ответ: официально **JUCE 8** и раннеры GitHub Actions (`ubuntu-latest`, только 64-бит) ориентированы на `x86_64`. На современных 64-битных Ubuntu-образах установка `:i386` dev-пакетов для X11/ALSA/FreeType/OpenGL часто конфликтует через `multilib`. Поэтому в `.github/workflows/build-all.yml` задача `linux-i686` запускается внутри 32-битного контейнера **`i386/ubuntu:22.04`** и помечена флагом **`continue-on-error: true`** — даже если upstream-пакеты или JUCE 8 решат уехать в отпуск в Псковскую область, остальные 3 сборки (`win-x64`, `win-x86`, `linux-x86_64`) завершатся успешно. Если нужна гарантированная локальная сборка 32-битного Linux `.vst3`, используйте Docker с образом `i386/ubuntu:22.04` или реальную 32-битную VM.

## Сборка через GitHub Actions

1. Загрузите содержимое архива в репозиторий на GitHub.
2. Откройте вкладку **Actions** → **Build SpectralSuite VST3 Portable (All 4 Targets)** → **Run workflow** (или сделайте `push` в `main`/`master`).
3. Готовые установщики появятся в разделе **Artifacts** (бесплатно — даже 20 000 руб хватит до конца жизни):
   - `SpectralSuite_Portable_Setup_win_x64`
   - `SpectralSuite_Portable_Setup_win_x86`
   - `SpectralSuite_Portable_Setup_linux_x86_64`
   - `SpectralSuite_Portable_Setup_linux_i686` *(при успешной сборке контейнера)*

## Локальная проверка DSP-ядер и портативных скриптов

Чтобы точно убедиться, что наушники «надеваются на уши», а DSP-математика не врёт:

```bash
g++ -std=c++17 -Wall -Wextra -Werror -pedantic-errors -DNOMINMAX -Iplugins/SpectralQ4/Source -Icommon tests/spectralq4_unit_test.cpp -o /tmp/sq4_test && /tmp/sq4_test
g++ -std=c++17 -Wall -Wextra -Werror -pedantic-errors -DNOMINMAX -Iplugins/PitchCraft/Source -Icommon tests/pitchcraft_unit_test.cpp -o /tmp/pc_test && /tmp/pc_test
g++ -std=c++17 -Wall -Wextra -Werror -pedantic-errors -DNOMINMAX -Icommon tests/portable_paths_test.cpp -ldl -o /tmp/pp_test && /tmp/pp_test
sh -n installer/build_linux_installer.sh
```

Всё, всем спасибо, всем пока, люблю, целую, обнимаю — и извините за внимание!
