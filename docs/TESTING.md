# Veyra 0.5.0 — фактична перевірка

Linux Debian 13 x86-64, GCC 14.2, SDL 3.2.10, Vulkan loader/headers 1.4.309, Mesa lavapipe/llvmpipe Vulkan API **1.4.305**, Release/Ninja. Jolt 5.4.0 зібраний з pinned source, без AVX2. Використано validation layers + synchronization validation.

## Automated tests

- `life_simulation`: глобальний світ і детерміновані події.
- `physics_core`: справжній Jolt solver — rigid body stacking/sleep, rebound, tunnelling protection (CCD), raycast, spring carry/drop, capsule stair/wall/jump/crouch + low ceiling, hinge open/close, camera sweep.
- `engine_core`: інтеграція сцени й логічного світу, імпорт ресурсів, маршрут, дії гравця, save/load включно із фізичним тілом, HUD, visibility та batching.
- `vulkan_headless`: 30 кадрів HDR/bloom/FXAA.
- `vulkan_headless_low`: 15 кадрів 50% scale, bloom і FXAA вимкнено.
- **5/5 PASS**; CTest у render-results-0.5/ctest.log.
- Окрема симуляційна збірка (preset sim) не вимагає Jolt, SDL чи Vulkan.

## Render profile 0.5

120 кадрів на кожну конфігурацію district (fixed seed 42, identical camera, 1280×720 output, validation + sync validation). Підсумковий кадр зчитується у PPM; GPU timestamp включає весь записаний frame. Результати усереднені по кадрах.

| Конфігурація | Внутрішня роздільність | Main draws/frame | Shadow draws/frame | GPU ms/frame | CPU prepare ms/frame |
|---|---:|---:|---:|---:|---:|
| Baseline, HDR + bloom + FXAA | 1280×720 | 194 | 194 | 40.64 | 0.135 |
| Optimized, HDR + bloom + FXAA | 1280×720 | 39 | 39 | 34.22 | 0.187 |
| Optimized, scale 75% | 960×540 | 39 | 39 | 28.15 | 0.156 |
| Optimized, scale 50%, no bloom/FXAA | 640×360 | 39 | 39 | 17.01 | 0.163 |

Baseline та optimized full-resolution мають **RMSE 0** (ідентичний RGB кадр). 79.9% менше main draw calls, близько 15.8% коротший GPU timestamp. Scale 75% зменшує внутрішній pixel count на 43.75%, GPU timestamp приблизно на 17.7% проти optimized full. При scale 50% і відключених ефектах якість інша. Це разовий software-driver тест, а не FPS/приріст на фізичному GPU. 120×5 + 20 office + 45 CTest = **665 кадрів, 0 validation errors**. Скріншоти `docs/screenshots/05-*.png` — фактичні framebuffer captures, не концепт-арт.

```bash
cmake --preset release -DVEYRA_HEADLESS_GPU_TESTS=ON
cmake --build --preset release
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ctest --preset release
./build/veyra --headless --validation --frames 120 --preview district --baseline-render --capture base.ppm
./build/veyra --headless --validation --frames 120 --preview district --capture opt.ppm
./build/veyra --headless --validation --frames 120 --preview district --render-scale .75 --capture scaled.ppm
./build/veyra --headless --validation --frames 120 --preview district --render-scale .5 --no-bloom --no-fxaa --capture low.ppm
./build/veyra --headless --validation --frames 120 --preview physics --capture physics.ppm
magick compare -metric RMSE base.ppm opt.ppm null:
```

Обмеження: Wayland та фізичний GPU в цій сесії не перевірені; відсутня перевірка realtime mouse/keyboard у вікні. Фізичні тести покривають локальний runtime, а не навантаження великого відкритого світу. HDR — внутрішній scene-linear буфер, вихід SDR; немає HDR display, TAA, IBL, SSAO. Меблі мають наближені collider shapes, не triangle-accurate; NPC усе ще з примітивними render proxies, публічні мешканці без локальних character bodies.

Історичний звіт: [0.4](TESTING-0.4.md), попередні `render-results/`, `simulation-results/` і скріншоти без 05-prefix.
