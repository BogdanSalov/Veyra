# Veyra Engine 0.4.0 — Unified World & Rendering

Нативний Linux-рушій оригінального симулятора життя. Гравець керує лише своїм персонажем. Основний пріоритет — автономні жителі, соціальні зв'язки й глобальна історія світу незалежно від того, що бачить гравець.

## Запуск ядра світу без графіки

Цей режим потрібен для розробки AI, автоматичних експериментів і профілювання. C++23, CMake >= 3.24, Ninja; жодної графічної бібліотеки.

```bash
cmake --preset sim
cmake --build --preset sim
ctest --preset sim
./build-sim/veyra_simulate --population 1000 --days 30 --seed 42 --csv town.csv
```

Економічний експеримент з ідентичним початковим світом:
```bash
./build-sim/veyra_simulate --population 1000 --days 30 --seed 42 \
    --close-day 7 --close-firm 0 --csv closure.csv --trace 0 --events events.csv
```
Закриття підприємства є реальною подією в симуляції, а не зміною показника у звіті. Ідентифікатори жителів починаються з 0. `--trace` показує індивідуальні рішення та останні спогади; `--events` виводить обмежений хвіст подій (не всю історію). Прапорці `--save world.bin` і `--load world.bin` дають змогу зупинити/продовжити експеримент з тим самим станом та чергою подій. При завантаженні населення й seed беруться зі snapshot, а `--days` означає додаткові дні.

## Повний рушій (Fedora, Linux)

```bash
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel vulkan-loader-devel \
  vulkan-headers vulkan-tools vulkan-validation-layers glslang \
  glm-devel assimp-devel stb_image-devel mesa-vulkan-drivers
cmake --preset release
cmake --build --preset release
ctest --preset release
./build/veyra
```

Потрібні заголовки, loader і фізичний пристрій з підтримкою **Vulkan 1.4**, SDL3 >= 3.2. Для NVIDIA — відповідний драйвер Vulkan 1.4. SDL3 працює лише з вікном, вводом і WSI; без SDL_GPU, OpenGL або стороннього графічного рушія. Wayland — за замовчуванням, `--x11` — додатково. Назви/версії пакетів можуть залежати від Fedora. У Debian 13 використовувалися g++, cmake, ninja-build, libsdl3-dev, libvulkan-dev, vulkan-tools, vulkan-validationlayers, glslang-tools, libglm-dev, libassimp-dev, libstb-dev, mesa-vulkan-drivers.

Стандартний світ: `--population 36 --seed 42`. Гравець фізично переміщується будинком і районом (приблизно 46×46 м доступної території), а AI усіх мешканців продовжує працювати незалежно від камери. Магазин, парк, центр зайнятості та три підприємства мають власні зв'язані з глобальним світом зони і фізичні місця взаємодії.

| Клавіша | Дія |
|---|---|
| W/A/S/D | Рух |
| Миша | Огляд |
| Left Shift | Біг |
| V | Перше / третє лице |
| E | Використати найближчу доступну станцію; повторно — скасування |
| F | Спілкування з NPC поруч |
| T | Пропустити 1 ігрову годину для всього світу |
| Esc | Вихід |

### Ігровий цикл

- Удома: холодильник, ліжко, диван, комп'ютер, умивальник.
- Магазин (SHOP на мінікарті): E біля стійки, якщо є вільне місце в запасі та гроші. Купівля списує кошти сім'ї, змінює ринок та запаси.
- Центр зайнятості (JOB): E біля стійки — заявка на роботу через той самий ринок праці, що й у NPC.
- WORK 1/2/3: підійти до робочої станції свого роботодавця (Foundry/Services/Logistics). E починає зміну до 17:00, T прискорює час. Зарплата з каси фірми. Якщо вже запізно для початку зміни або немає роботи, дія відхиляється.
- PARK: відпочинок на лавці, розмови з присутніми NPC.
- HUD показує місце, час, бюджет, домашні запаси, борг, роботу, п'ять потреб, доступну дію, прогрес і карту району. F має індивідуальну затримку між розмовами, NPC може бути зайнятий.

### Збереження

```bash
./build/veyra --save-game myworld.vyg
./build/veyra --load-game myworld.vyg --save-game myworld.vyg
```

Файл записується при нормальному виході; містить єдиний глобальний snapshot, точну позицію та напрямок гравця, камеру, частку ігрової хвилини і незавершену ручну дію. Позиції/анімації NPC-проксі перераховуються. Старі `--save-life` / `--load-life` підтримують лише логічний snapshot (при завантаженні гравець з'являється біля точки поточного місця, незавершена ручна дія скасовується). Не використовувати чужі snapshot для іншого формату. 

## Структура

- `src/life` — незалежна подієва модель міста, агенти, планувальник, економіка, snapshot.
- `src/simulation` — адаптер фізичної ділянки до глобальної симуляції, навігація.
- `src/game` — будинок і район, камера, інтеракції, save-game та render proxies.
- `src/render/visibility.*`, `src/render/hud.*` — незалежні CPU-модулі frustum culling, instance batching і генерації HUD.
- `src/assets` — власні CPU handles, Assimp (glTF/GLB і інші статичні меші), stb_image. GLM — математика.
- `src/platform` — SDL3/Wayland, ввід і WSI.
- `src/render/vulkan` — нативний Vulkan 1.4, VMA 3.3.0, dynamic rendering, synchronization2, shadow map 2048², 4 point lights, PCF, fog, tone compression, GPU timestamps.
- `src/tools` — симулятор для експериментів; `tests` — тести.
- `docs/ARCHITECTURE.md`, `docs/TESTING.md`, `docs/simulation-results/`, `docs/render-results/`, `docs/screenshots/` — архітектура, перевірка, вимірювання, справжні кадри.
- `assets/ATTRIBUTION.md` — ліцензії ресурсів.

Shader compiler: glslangValidator; якщо він підтримує ціль vulkan1.4, вона використовується; інакше застосовується SPIR-V 1.6 для сумісної підмножини Vulkan 1.3 на обов'язковому Vulkan 1.4 runtime. Немає fallback runtime на Vulkan 1.3.

## Діагностика графіки

```bash
./build/veyra --validation
./build/veyra --third-person
./build/veyra --headless --validation --frames 120 --capture frame.ppm
./build/veyra --headless --frames 10 --preview living --capture living.ppm
./build/veyra --headless --validation --frames 120 --preview district --capture district.ppm
./build/veyra --headless --frames 120 --baseline-render --preview district
./build/veyra --no-hud
```

Headless потребує VK_EXT_headless_surface. Для GPU CTest: увімкнути `-DVEYRA_HEADLESS_GPU_TESTS=ON` при конфігурації. Для CPU-збірки з asset importer, але без SDL/Vulkan: `cmake --preset cpu && cmake --build --preset cpu && ctest --preset cpu`. Для AI без жодної цієї залежності використовувати preset sim. `--assets PATH` і `--shaders PATH` дозволяють замінити каталоги.

## Межі версії

Це перша функціональна ітерація автономного світу, а не готова гра. NPC мають індивідуальні риси, потреби, довгострокові прагнення, обмежену пам'ять, знання, стосунки й Utility AI з багатокроковим плануванням (hand-coded HTN-style). Немає LLM, навчання, повноцінного природномовного діалогу, народжень, смерті, шлюбу, складних конфліктів, будівництва чи демографії. Є малий фізичний район, а решта міста — логічні місця із часом подорожі. Вулиця й парк тимчасово відповідають одному публічному Site; до шести справжніх присутніх агентів на кожне публічне місце проектуються як прості візуальні представлення. Вони не є повною фізичною симуляцією кожного жителя. Економіка умовна: робота, продукти, каси, зарплата, оренда/рахунки, заборгованість, найм/звільнення, запаси та зміна цін, не повна модель реальної економіки.

Поточна симуляція однопотокова. Сцена має базові AABB-колізії, grid navigation, примітивних персонажів, простий HUD і освітлення з тінями; немає складної фізики, скелетної анімації, повного відкритого світу, IBL, SSAO, каскадних тіней, стримінгу ресурсів чи повноцінного меню/інвентаря. Локальні point lights поки без тіней, shadow map одна на район. Візуальна якість залишається прототипною. Assimp зараз імпортує статичні гілки; анімації, шкіра та специфічні розширення матеріалів — майбутні задачі. Wayland гілка компілюється, але інтерактивна сесія та фізичний GPU у тестовому середовищі не перевірені.
