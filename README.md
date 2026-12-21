# CyberLauncher 3.2 · тестова гілка

Настільний лаунчер Minecraft Java Edition 1.19+ на C++17 та Qt 6. Підтримує власні профілі, пошук модів, шейдерів і ресурспаків через Modrinth, резервні копії світів і діагностику збоїв. Підтримка Forge та NeoForge експериментальна.

**Перед переходом з попередньої гілки** скопіюйте свою папку game за межі репозиторію. Файли гри, журнали та збереження більше не входять до вихідного коду. Перемикання гілок Git може прибрати файли, які попередня версія відстежувала.

[Інструкція та налаштування інтеграцій](docs/USER_MANUAL.md) · [Збірки й перевірки](https://github.com/DenyRun0/CyberLauncher/actions)

## Завантажити й запустити

Опубліковані версії доступні в [Releases](https://github.com/DenyRun0/CyberLauncher/releases). Для тестування цієї гілки використовуйте артефакти відповідної успішної збірки GitHub Actions або зберіть програму локально.

**Windows:** `CyberLauncher-windows.zip` → розпакувати → `CyberLauncher.exe`.
Дані гри зберігаються в теці `game` поруч з exe.

**macOS (Intel):** `CyberLauncher-macos-intel.zip` → розпакувати → відкрити `CyberLauncher.app` після перевірки походження програми.

**macOS (Apple Silicon, M1/M2/M3/M4 та новіші):** `CyberLauncher-macos-arm64.zip` → розпакувати → відкрити `CyberLauncher.app`.

Цільова мінімальна версія для обох нових збірок — macOS 12 Monterey (Qt 6.8.3). Запуск релізу на Intel Mac провірено; сумісність з усіма версіями macOS не гарантується. Попередній архів `CyberLauncher-macos.zip` у релізі v3.0 призначений для Apple Silicon.
Дані гри: `~/Library/Application Support/CyberLauncher/game`.


Ядро визначає потрібну версію Java за метаданими Minecraft, шукає встановлену Java та за її відсутності передбачає автоматичне завантаження.

## Збірка з вихідного коду

Потрібні: CMake 3.20+, Qt 6 (Widgets, Network, Concurrent), libcurl. Заголовки nlohmann/json лежать у `include/`.

**macOS**
```
cmake -B build -DCMAKE_PREFIX_PATH=<шлях до Qt>
cmake --build build
open build/CyberLauncher.app
```

**Windows** (Visual Studio + vcpkg)
```
vcpkg install curl:x64-windows
cmake -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=<шлях до Qt>
cmake --build build --config Release
build\Release\CyberLauncher.exe
```

Після збірки можна користуватись `run-windows.bat` або `run-mac.command`.


**Linux** (перевірка в CI для Ubuntu 24.04)

~~~sh
sudo apt install cmake g++ qt6-base-dev libcurl4-openssl-dev libgl1-mesa-dev unzip
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/CyberLauncher
~~~

Архів Linux містить виконуваний файл. Для запуску потрібні встановлені системні бібліотеки Qt 6 і libcurl.

## Перевірка

У тестах перевіряються файли модів, перенесення профілів в архів, копіювання світів, робота черги завантажень, кешування Fabric, розпізнавання помилок та відповіді тестового сервісу авторизації. Перевірка desktop_smoke відкриває вікно з тимчасовими даними та перемикає вкладки без підключення до мережі.

Перед релізом перевірте реальний вхід Microsoft зі схваленим публічним Client ID, запуск гри на всіх завантажувачах, повторний старт Fabric без мережі й відновлення копії тестового світу.

## Керування модами

У розділі «Моди» виберіть встановлений мод і натисніть «Увімкнути / вимкнути». Вимкнення змінює розширення `.jar` на `.jar.disabled`; повторне натискання відновлює назву. Файл зберігається. Якщо однойменний файл уже існує, операція відхиляється. Перемикання заблоковане під час роботи гри та завантажень.

## Документація

- [Практичні №1–20](CyberLauncher_Labs.md)
- [Інструкція користувача](docs/USER_MANUAL.md)
- [Реліз v3.1-build-8](https://github.com/DenyRun0/CyberLauncher/releases/tag/v3.1-build-8)

- [Скріншоти попередньої версії](docs/SCREENSHOTS.md)

