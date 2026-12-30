# Veyra 0.4.0 — фактична перевірка

Linux Debian 13 x86-64, GCC 14.2, CMake 3.31.6, SDL 3.2.10, Vulkan loader/headers 1.4.309, Mesa lavapipe/llvmpipe (пристрій API 1.4.305), VMA 3.3.0. Release/Ninja. glslang у цьому середовищі використовує shader target vulkan1.3 (SPIR-V 1.6), але runtime вимагає Vulkan 1.4.

## Автоматичні тести

- life_simulation: детермінованість, ресурсні гонки, спільна економіка, локальні beliefs, соціальні зв'язки, snapshot.
- engine_core: asset import, data textures, колізії, маршрути, фізичні переходи гравця, купівля із сімейного бюджету, працевлаштування, зарплата, активна покупка через повний save/load та ідентичне продовження, HUD, frustum і instance batches.
- vulkan_headless: 30 кадрів з validation.
- Підсумок: 3/3 PASS, синхронізаційна validation увімкнена.

## A/B рендерера 0.4

120 кадрів кожен, 1280×720, seed 42, синхронізаційна validation. Обидва режими мають **однакові** шейдери, тіні, матеріали, HUD, час і камеру; baseline лише відключає culling та batching. 
| Ракурс | Режим | Видимі/кандидати на кадр | Main draw calls/кадр | Shadow draw calls/кадр | GPU timestamp/кадр | CPU prepare/кадр |
|---|---|---:|---:|---:|---:|---:|
| First person | Baseline | 176/176 | 176 | 176 | 26.75 мс | 0.124 мс |
| First person | Optimized | 59/176 | 23 | 28 | 22.03 мс | 0.134 мс |
| District | Baseline | 176/176 | 176 | 176 | 24.00 мс | 0.135 мс |
| District | Optimized | 153/176 | 28 | 28 | 21.44 мс | 0.144 мс |

Main draw calls зменшилися на 86.9% та 84.1%. GPU timestamp на програмному Vulkan-драйвері в цьому запуску зменшився приблизно на 17.6% та 10.6%; CPU preparation (culling, sorting, HUD, uploads) дещо збільшився. Timestamp включає записані GPU-команди кадру, зокрема capture останнього кадру, без гарантії FPS у звичайній грі. **Однакові результатні кадри:** ImageMagick RMSE 0 в обох парах. Це разові вимірювання на CPU software Vulkan із validation, а не універсальний приріст на фізичному GPU.

480 кадрів A/B + 15 living + 15 third-person після завантаження game checkpoint + 30 CTest = **540 кадрів**, 0 validation errors. Логи у render-results/. Кадри у screenshots/ — actual Vulkan swapchain capture, не концепт-арт.

```bash
cmake --preset release -DVEYRA_HEADLESS_GPU_TESTS=ON
cmake --build --preset release
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ctest --preset release
./build/veyra --headless --validation --frames 120 --baseline-render --capture base.ppm
./build/veyra --headless --validation --frames 120 --capture opt.ppm
./build/veyra --headless --validation --frames 120 --preview district --baseline-render --capture district-base.ppm
./build/veyra --headless --validation --frames 120 --preview district --capture district-opt.ppm
magick compare -metric RMSE base.ppm opt.ppm null:
```

Headless потребує VK_EXT_headless_surface та validation layer. Wayland гілка компілюється, але фізичний GPU, інтерактивне вікно та керування мишею в цьому середовищі не перевірялися.

## Історичні вимірювання симуляції 0.3

Логи simulation-results/ отримані у попередній версії 0.3 і залишені для історії: 100 мешканців × 365 днів, 1000 × 30 днів, 10000 × 7 днів, експеримент з закриттям підприємства. Не використовувати ці часи як новий бенчмарк 0.4.
