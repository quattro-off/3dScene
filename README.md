# 3D scene

Базовая 3D-сцена на C++23: скелет человека в окне [SDL3](https://www.libsdl.org/)
с орбитальной камерой, собственной отрисовкой на OpenGL 3.3 Core и
интерфейсом на [Dear ImGui](https://github.com/ocornut/imgui).

Два исполняемых файла: **`scene3d`** — сцена скелета (`scene::Scene`) с
плагинами Animation и Ragdoll: редактор с док-панелью вкладок плагинов и
орбитальной камерой; **`scene3d_editor`** — редактор World Object System (WOS):
сцена из объектов мира (`wos::World`) с режимами Edit / Simulation / Pause, GUI WOS
(тулбар режимов, иерархия объектов, инспектор, статус), выбор мышью и gizmo, файлы
сцен; вне Simulation — свободная камера, в Simulation — камера игрока плагина
character.

Скелет загружается из XML (подмножество COLLADA, `skeleton.xml`; парсер —
tinyxml2). Математика — `osgMath` (`osg::Vec3d`, `osg::Quatd`, `osg::Matrixd`).

## Возможности

- **Скелет.** Загрузка иерархии костей из файла, цепочка от каждой кости к
  корню; поля кости закрыты, доступ — через методы.
- **Прямая кинематика.** `skel::ChainFk` считает мировые положение и
  ориентацию суставов цепочки с кэшем пересчёта.
- **Отрисовка скелета.** Кости-цилиндры, сферы суставов и локальные оси каждой
  кости; подписи костей — отдельной командой.
- **Рендерер OpenGL 3.3 Core.** Сетка, линии постоянной толщины в пикселях,
  сферы, цилиндры, подписи в экранных координатах.
- **Камера.** Орбитальная камера: вращение, панорамирование и масштаб мышью.
- **Интерфейс.** Dear ImGui выводит FPS, подсказку управления и подписи
  сцены; в цикл приложения можно добавить свою панель.
- **Тесты.** Google Test: соглашения osgMath, дополнения к математике,
  загрузчик скелета.
- **Плагин Ragdoll (каркас).** Хост сцены (`scene::Scene`) и стадия
  `update(deltaTime)` в цикле приложения; интерфейсы плагина и физический движок
  Jolt Physics подключены через CMake. Физика в каркасе ещё не реализована:
  менеджер пуст, поведение приложения прежнее.
- **Редактор WOS (`scene3d_editor.exe`).** Сцена из объектов мира по ТЗ
  `docs/Character`: режимы Edit / Simulation / Pause (Play, Pause, Resume, Stop с
  baseline и подтверждениями при несохранённых изменениях), тулбар режимов,
  иерархия объектов по категориям, инспектор по типу (Transform в углах Эйлера,
  здоровье, политика смерти, физические параметры, коллизии, прочность),
  создание / дублирование / удаление / переименование, выбор мышью и gizmo
  (перемещение, поворот, масштаб), загрузка и сохранение Scene File (`scenes/`),
  статус и диагностика. Вне Simulation — режим свободной камеры рига игрока,
  в Simulation — камера игрока плагина character. Вкладок Animation и Ragdoll
  здесь нет — они остаются в `scene3d`.

## Структура проекта

```
3dScene/
├── source/
│   ├── scene3d.cpp         — main(): сцена скелета — хост сцены, док-панель
│   │                         редактора, орбитальная камера
│   ├── scene3d_editor.cpp  — main(): редактор WOS — WorldEditor и WorldPanel,
│   │                         привязка игрока (character::Player ↔ объект WOS),
│   │                         свободная камера вне Simulation, горячие клавиши
│   ├── scene/
│   │   ├── Scene.h/.cpp     — scene::Scene: хост сцены — скелеты, плагин
│   │   │                       Ragdoll, стадия update(deltaTime)
│   ├── worldEditor.h/.cpp  — app::WorldEditor: логика редактора над wos::World —
│   │                         выделение, инструменты, команды режимов с
│   │                         подтверждениями, операции над объектами, файлы сцен
│   ├── worldPanel.h/.cpp   — app::WorldPanel: GUI WOS — меню, тулбар режимов,
│   │                         вкладка World (иерархия, инспектор, статус),
│   │                         модальные окна подтверждений и файла сцены
│   ├── worldViewport.h/.cpp — app::worlddraw: viewport редактора — лучи,
│   │                         пересечения с прокси объектов, gizmo, отрисовка
│   ├── editorDock.h/.cpp   — app::EditorDock: док-панель редактора scene3d —
│   │                         панели Animation и Ragdoll, общее окно, отрисовка
│   │                         скелета с отладкой Ragdoll
│   ├── editorPanel.h/.cpp  — app::EditorPanel: общее окно дока и вкладки
│   ├── animationPanel.h/.cpp — вкладка Animation (загрузка скелета, клипы)
│   ├── ragdollPanel.h/.cpp — вкладка Ragdoll (профиль, экземпляры, отладка)
│   ├── glScene.h           — glscene::Renderer: примитивы OpenGL 3.3 Core —
│   │                         сетка, линии, сферы, цилиндры, подписи,
│   │                         проход от первого лица
│   ├── drawSkeleton.h      — отрисовка скелета, локальных осей и подписей
│   │                         костей через Renderer
│   ├── drawCharacter.h     — отрисовка персонажа и оружия от первого лица
│   │                         через Renderer
│   ├── playerInput.h       — клавиатура и мышь SDL3 → character::PlayerInput
│   ├── playerCamera.h      — препятствия для камеры игрока (пол) и поза камеры →
│   │                         матрица вида
│   ├── cameraStatus.h      — строки статуса камеры и отладки Locomotion
│   ├── dataDirectories.h   — каталоги данных приложения (animations/, scenes/,
│   │                         plugins/ragdoll/profiles/)
│   ├── sceneRender.h       — окно SDL3, контекст OpenGL, Dear ImGui,
│   │                         орбитальная камера, главный цикл со стадией
│   │                         update(deltaTime)
├── core/                   — скелетная система: Skeleton (загрузка, цепочки
│   │                         костей), Bone, ChainFk, tinyxml2.* (XML-парсер,
│   │                         сторонний код)
├── plugins/ragdoll/        — плагин Ragdoll (каркас): открытые заголовки
│   │                         (include/ragdoll), физическое ядро (src), тесты
├── plugins/animation/      — подсистема анимации (источник позы скелета):
│   │                         открытые заголовки (include/animation), src, тесты
├── plugins/character/      — плагин персонажа: персонаж с ружьём и решатель
│   │                         камеры (открытые заголовки include/ и camera/,
│   │                         src, тесты)
├── plugins/wos/            — ядро World Object System: объекты мира, режимы
│   │                         сцены, Scene File (открытые заголовки include/wos,
│   │                         src, тесты)
├── tests/                  — Google Test (цель scene3d_tests) и tests/gui/
│                             (цель gui_tests)
├── osgMath/                — математика Vec3d, Quatd, Matrixd (сторонний форк);
│                             osg/mathCompat.h — дополнения (свой код)
├── ed/                     — контейнеры ed::string, ed::vector, ed::list, …
├── SDL3/                   — SDL3 3.4.22: заголовки, библиотека импорта, SDL3.dll
├── imgui/                  — Dear ImGui 1.93.1: ядро, бэкенды SDL3 и OpenGL3, шрифт
├── glad/                   — загрузчик функций OpenGL 3.3 Core (сгенерирован)
├── animations/             — каталог данных анимации: skeleton.xml (модель
│                             скелета, COLLADA-подмножество), клипы *.anim и
│                             бленд-спейсы *.lua — входы animation_tests
├── scenes/                 — файлы сцен WOS (Scene File, XML): sample.xml —
│                             образец для scene3d_editor и gui_tests
├── CMakeLists.txt         — корневой файл сборки: опции, SDL3, Google Test и
│                             порядок каталогов; цели описаны в CMakeLists.txt
│                             каталогов библиотек (core/, osgMath/, imgui/,
│                             glad/, plugins/*/), приложений (source/) и
│                             тестов (tests/); тесты плагина — в файле плагина
└── CMakePresets.json
```

Загрузчик скелета и XML-парсер собраны в статическую библиотеку `scene3d_core`
(`core/`) и не зависят от GUI — её используют и приложение, и тесты. Прямая
кинематика (`chainPosition.h`) — только заголовок, входит в ту же
include-директорию. Дополнения к математике (`mathCompat.h`) живут в osgMath
(`osgMath/osg/mathCompat.h`) и общие для проектов.

Плагин Ragdoll (`plugins/ragdoll`) — две статические библиотеки: `ragdoll_core`
(интеграция с Jolt Physics и преобразования поз; не зависит от SDL3, OpenGL и
ImGui) и `ragdoll_plugin` (точка входа и жизненный цикл). Приложение подключает
плагин и реализует хост сцены `scene::Scene`. Спецификация и техническое
задание плагина — в `docs/` (`Ragdoll_Plugin_v1.2.md`, `Ragdoll_TZ_v0.3.md`).

Подсистема анимации (`plugins/animation`) — шаблон плагина: статическая
библиотека `animation_core` с открытыми заголовками (не зависит от ImGui,
OpenGL и Jolt); реализованы загрузка скелета, загрузчик клипов `*.anim` на
Assimp (`anim::loadAnimationClip`) и загрузчик бленд-спейсов из Lua-файлов
(`anim::loadBlendSpace`, без интерпретатора Lua), остальное — заглушки с
TODO (спецификация — `docs/Animation_Plugin_v1.0.md`).

Плагин персонажа (`plugins/character`) — персонаж с ружьём и решатель камеры:
статическая библиотека `character_core` (математика позы, скалярный решатель,
риг камеры, проверка препятствий, фасад Player, модель как данные; не зависит
от SDL3, OpenGL и ImGui). Ранее — сабмодуль github.com/quattro-off/character,
вендорен в репозиторий. Плагин подключает редактор WOS `scene3d_editor`: игрок в
нём — персонаж плагина, привязанный к объекту мира «Player».

Система объектов мира (World Object System, WOS) — по ТЗ в `docs/Character/`
(`World_Object_System_Classes_v0.1.md`, `World_Object_System_Engine_Logic_v0.1.md`,
`World_Object_System_GUI_v0.1.md`). Реализовано **ядро** (`plugins/wos`,
библиотека `wos_core`, пространство имён `wos`; зависит только от osgMath, tinyxml2
и стандартной библиотеки — без SDL3, OpenGL, ImGui и Jolt): объекты мира (Character,
Physical/Static/Structural Asset) с устойчивыми `ObjectID`, компонентами и
контроллерами (Player / Script / Hybrid / AI-обёртка), реестр, фабрика, жизненный
цикл с безопасной очередью, `DamageSystem`, режимы сцены Edit / Simulation / Pause
с фиксированным шагом, `SimulationBaseline` и Stop-восстановление, загрузка и
атомарное сохранение Scene File (XML). Устройство — в разделе «Система объектов
мира».

**Редактор WOS** (`scene3d_editor`, код приложения в `source/`): `app::WorldEditor`
— состояние редактора над `wos::World` (выделение, инструмент, команды режимов с
подтверждениями, операции над объектами, файлы сцен, журнал диагностики; без SDL,
ImGui и OpenGL), `app::WorldPanel` — GUI WOS по `World_Object_System_GUI_v0.1.md`
(меню File / Edit / View / Scene, тулбар режимов с Play / Pause / Resume / Stop и
именем сцены, правая док-колонка с вкладкой **World**: иерархия по категориям с
ObjectID в подсказке, кнопки создания и действий, инспектор по типу, статус и
диагностика; модальные окна подтверждений, переименования и файла сцены),
`app::worlddraw` — viewport (луч из позы камеры, пересечения с прокси объектов по
коллизионным фигурам, gizmo постоянного экранного размера, отрисовка прокси).
Файлы сцен — `scenes/*.xml` (образец `sample.xml`). Камера: вне Simulation — режим
свободной камеры рига игрока (WASD/QE — движение, RMB — обзор; фокус на объект —
поездка к нему), в Simulation — камера игрока как раньше. Игрок — объект WOS
«Player» (Character + `PlayerController`): движением управляет `character::Player`,
та же команда зеркально уходит в контроллер WOS, а Transform объекта после каждого
подшага синхронизируется с персонажем плагина (`PlayerBinding : wos::IPhysicsStep`);
правка Transform игрока в Edit/Pause переставляет персонаж плагина. Ещё не
реализовано: физика тел ассетов (описания тел и коллизий уже есть, Jolt
подключается через интерфейс `IPhysicsStep`), вкладки плагинов Animation/Ragdoll
в редакторе WOS, интеграция с `scene::Scene`, Undo/Redo, меши моделей.

## Требования

- **Visual Studio 2026** (компилятор MSVC x64, генератор `Visual Studio 18 2026`)
- **CMake ≥ 3.20** (подойдёт входящий в состав VS)
- Стандарт языка — C++23
- Для приложения — видеодрайвер с **OpenGL 3.3 Core**
- Для сборки с плагином Ragdoll — процессор с **AVX2**: Jolt Physics по
  умолчанию компилируется с наборами инструкций AVX2

SDL3, Dear ImGui, glad и шрифт интерфейса уже в репозитории; Google Test,
Jolt Physics и Assimp скачиваются CMake'ом при первой конфигурации (нужна
сеть один раз, дальше используется кэш в `build/_deps`).

## Сборка

```bash
cmake --preset msvc-x64
cmake --build --preset debug      # или release
ctest --preset debug              # тесты (release — для релизной конфигурации)
```

В VSCode: открыть папку проекта, сборка — **F7**, отладка — **F5**.

Результат: два исполняемых файла — `build/scene3d.exe` (сцена скелета) и
`build/scene3d_editor.exe` (редактор WOS; не собирается при
`SCENE3D_BUILD_CHARACTER=OFF` или `SCENE3D_BUILD_WOS=OFF`) — и исполняемые файлы тестов:
`scene3d_tests.exe`, `ragdoll_tests.exe`, `animation_tests.exe`,
`character_tests.exe`, `gui_tests.exe`, `wos_tests.exe`. Первая сборка с плагином дольше
остальных: Jolt Physics компилируется отдельной целью `Jolt`, Assimp —
целью `assimp` (только импортёр assbin, остальное отключено).
Рядом с исполняемыми файлами лежат `SDL3.dll` и шрифт интерфейса
`Roboto-Medium.ttf` — оба копируются туда после сборки. Исполняемые файлы
кладутся прямо в `build/`, поэтому относительный путь
`../animations/skeleton.xml` работает при запуске из `build/`.

| Опция | По умолчанию | Описание |
|---|---|---|
| `SCENE3D_BUILD_TESTS` | `ON` | строить цели тестов и регистрировать их в CTest |
| `SCENE3D_BUILD_RAGDOLL` | `ON` | строить плагин Ragdoll (`ragdoll_core`, `ragdoll_plugin`, а при включённых тестах — `ragdoll_tests`) и подключать его к приложению; при `OFF` проект собирается как раньше, без Jolt Physics |
| `SCENE3D_BUILD_ANIMATION` | `ON` | строить подсистему анимации (`animation_core`, `animation_tests`) и вкладку Animation редактора |
| `SCENE3D_BUILD_CHARACTER` | `ON` | строить плагин персонажа (`character_core`, `character_tests`); вместе с `SCENE3D_BUILD_WOS` — редактор WOS `scene3d_editor`; при `OFF` собирается только `scene3d` — сцена скелета с орбитальной камерой |
| `SCENE3D_BUILD_WOS` | `ON` | строить ядро World Object System (`wos_core`, `wos_tests`) — объекты мира, режимы сцены, Scene File — и, вместе с `SCENE3D_BUILD_CHARACTER`, редактор WOS `scene3d_editor` (его тесты входят в `gui_tests`) |
| `SCENE3D_CTEST_LOAD_TESTS` | `OFF` | регистрировать `ragdoll_load_tests` (500 экземпляров, Release) в CTest |

### Сторонние библиотеки приложения

Лежат в репозитории, кроме Jolt Physics и Assimp (они скачиваются); SDL3 —
готовая динамическая библиотека, остальное собирается из исходников отдельными
целями CMake (`imgui`, `glad`, `Jolt`, `assimp`) без `/W4`: предупреждения
стороннего кода не смешиваются с предупреждениями проекта.

| Что | Где | Назначение | Лицензия |
|---|---|---|---|
| [SDL3](https://www.libsdl.org/) 3.4.22 | `SDL3/` | окно, ввод, контекст OpenGL. Для запуска exe на другой машине нужны `SDL3.dll`, шрифт и каталог `animations/` (там `skeleton.xml`) | zlib (`SDL3/LICENSE.txt`) |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.93.1, ветка docking | `imgui/` | интерфейс: FPS, подсказка управления, подписи сцены. Ядро и бэкенды SDL3 (`imgui_impl_sdl3`), OpenGL3 (`imgui_impl_opengl3`). Без демо и докинга | MIT (`imgui/LICENSE.txt`) |
| [Roboto Medium](https://fonts.google.com/specimen/Roboto) | `imgui/misc/fonts/` | шрифт интерфейса: латиница и кириллица (встроенный шрифт ImGui кириллицы не содержит) | Apache 2.0 (`LICENSE-Roboto.txt` там же) |
| glad 2.0.8 | `glad/` | загрузчик функций OpenGL 3.3 Core для собственной отрисовки сцены | WTFPL/CC0 и Apache 2.0 (`glad/LICENSE.txt`) |
| [Jolt Physics](https://github.com/jrouwe/JoltPhysics) 5.7.0 | `build/_deps` (скачивается) | физический движок плагина Ragdoll: статическая библиотека `Jolt` в режиме двойной точности, с динамическим CRT и только с CPU-вычислениями. Компилируется со своими флагами (AVX2); они приходят только в цели, подключённые к Jolt напрямую (`ragdoll_core`, `ragdoll_tests`, `gui_tests`), и не переходят в остальные цели проекта | MIT |
| [Assimp](https://github.com/assimp/assimp) 6.0.6 | `build/_deps` (скачивается) | чтение файлов анимаций `*.anim` (бинарный дамп сцены Assimp) подсистемой анимации: статическая библиотека `assimp`, только импортёр assbin, без экспортёров, с динамическим CRT. Закрытая зависимость `animation_core` — заголовки Assimp нужны только `animationLoader.cpp` и тесту сборки импортёра (`animation_tests`) | BSD-3-Clause |

`glad/` — сгенерированный код. Получен генератором
[glad2](https://github.com/Dav1dde/glad) 2.0.8 командой (из корня
репозитория, `glad` — модуль Python):

```
python -m glad --api gl:core=3.3 --extensions GL_ARB_texture_non_power_of_two --reproducible --out-path glad c
```

Флаг `--reproducible` убирает дату из заголовков: повторная генерация даёт
те же файлы. Параметры записаны в заголовке `glad/include/glad/gl.h`.
Расширение `GL_ARB_texture_non_power_of_two` входит в ядро 3.3 и указано
одно лишь для того, чтобы генератор не добавил все расширения спецификации.
Собственной загрузочной функции у загрузчика нет: функции получает
приложение — `gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))`.
При генерации glad2 берёт `KHR/khrplatform.h` из реестра Khronos.

Объявления OpenGL в коде приложения берутся только из `<glad/gl.h>`;
`<SDL3/SDL_opengl.h>` не подключается — объявления GL задваивались бы.

## Запуск

```bash
cd build
scene3d.exe            # сцена скелета: орбитальная камера и док-панель
scene3d_editor.exe     # редактор WOS: объекты мира, режимы, свободная камера
```

Скелет на старте не загружается: вкладка Animation берёт список файлов
скелета из `../animations/` (каталог данных анимации; оттуда же клипы и
бленд-спейсы), профиль Ragdoll — из `plugins/ragdoll/profiles/`. Шрифт
интерфейса ищется рядом с exe; если его нет, берётся встроенный шрифт ImGui
(без кириллицы) и в консоль выводится сообщение.

`scene3d_editor.exe` открывается с новой сценой — пустой мир с персонажем
игрока «Player» в начале координат лицом вдоль +X; образец `scenes/sample.xml`
(игрок, пол, ящик, бочка, ангар) открывается через **File → Загрузить сцену…**
(Ctrl+O). Вне Simulation — режим свободной камеры рига игрока: WASD — движение,
Q/E — вниз/вверх, зажатая ПКМ — обзор; **Фокус** — поездка камеры к выделенному
объекту. **Space** запускает моделирование (Play из Edit, Resume из Pause), и
камера переходит к игроку: управление, виды и оружие — как раньше; **Esc** —
пауза (в Simulation Space занят бегом). Редактирование — **ЛКМ** по объекту
(выбор) или по рукояти gizmo (перетаскивание), клавиши **1–4** — инструменты
(выбор, перемещение, поворот, масштаб), **Del** — удалить, **Ctrl+D** —
дублировать, **Ctrl+S / Ctrl+Shift+S** — сохранить / сохранить как. В Simulation
редактирование и сохранение заблокированы (кнопки отключены с пояснением, как
в GUI ТЗ § 4); Stop и Load при несохранённых изменениях требуют подтверждения,
Play при несохранённых изменениях — Save или Cancel (молчаливого сохранения нет).
Строка статуса (режим · сцена · объекты по категориям) и ошибки операций —
в оверлее и внизу вкладки World.

Окно создаётся размером 1280×800 в единицах экрана и умножается на масштаб
DPI системы (при 125% это 1600×1000 пикселей); на тот же масштаб
умножаются шрифт, отступы и толщина линий сцены — при старте, один раз.
Окно можно изменять. Частота кадров — не выше 60 в секунду; вывод идёт в
синхронизации с развёрткой дисплея (если она недоступна — с задержкой кадра,
сообщение выводится в stderr). Свернутое окно кадры не рисует.

В сцене рисуются:

- **сетка** в плоскости y = 0: 20 ячеек на сторону с шагом 1, линии через
  центр темнее (в `scene3d_editor` — на высоте пола сцены, `floor_height`);
- **скелет**: кости — синие цилиндры, суставы — красные сферы, у каждого
  сустава — локальные оси кости (X — красная, Y — зелёная, Z — синяя);
- в `scene3d_editor` — **объекты мира** прокси по коллизионным фигурам
  (Character — бирюзовая капсула ростом человека, мёртвый — красная; Physical —
  оранжевый; Static — серый; Structural — сине-серый), выделенный объект —
  оранжевый каркас с подписью имени и gizmo (X — красная, Y — зелёная,
  Z — синяя рукоять, ось под мышью — жёлтая); игрок — **персонаж** с ружьём
  (параллелепипеды по пикселям скина); в первом виде тело скрыто и рисуется
  оружие от первого лица;
- в левом верхнем углу — **FPS** (зелёный от 30, оранжевый от 15, красный
  ниже) и подсказка управления.

Управление камерой: **ЛКМ** — вращение вокруг цели, **СКМ** —
панорамирование, **колесо** — масштаб. Стартовое положение камеры —
(4, 3, 5), взгляд в начало координат, угол обзора 45°; расстояние до цели
меняется от 1,5 до 30.

## Устройство сцены

### Главный цикл (`sceneRender.h`)

```cpp
// Цикл приложения без панели: drawCallback(renderer) рисует 3D-сцену после
// сетки. Возвращает false, если окно или контекст создать не удалось.
template <typename DrawCallback>
bool RunSceneDemo(DrawCallback&& drawCallback);

// То же с панелью: guiCallback.Draw() вызывается в начале каждого кадра,
// после BeginFrame(), — там размещаются виджеты ImGui и их действия.
template <typename DrawCallback, typename GuiCallback>
bool RunSceneDemo(DrawCallback&& drawCallback, GuiCallback&& guiCallback);

// Со стадией обновления: updateCallback(deltaTime) получает шаг кадра в
// секундах по монотонному таймеру SDL — после панели и до камеры; сюда
// передаётся физика. Без панели вместо guiCallback передаётся NoPanel{}.
template <typename DrawCallback, typename GuiCallback, typename UpdateCallback>
bool RunSceneDemo(DrawCallback&& drawCallback, GuiCallback&& guiCallback,
                  UpdateCallback&& updateCallback);
```

Кадр: опрос событий → начало кадра ImGui → `guiCallback.Draw()` →
`updateCallback(deltaTime)` → камера → отрисовка сцены (`drawCallback`) →
подписи, FPS и вывод ImGui → смена буферов. Пока мышь над окном ImGui, камера
не управляется. Свернутое окно кадры не рисует и стадию обновления не
вызывает: время свертки в следующий шаг кадра не входит.

Стадия обновления нужна подсистемам с фиксированным шагом — в приложении это
хост сцены `scene::Scene`, который передаёт шаг кадра плагину Ragdoll.

Отдельные части доступны и без `RunSceneDemo`:

- `scene::OrbitCamera` — положение задаётся целью, расстоянием и углами yaw
  (вокруг вертикали) и pitch (наклон); `Position()` и `View()` дают
  положение камеры и матрицу вида, `Update(allowMouseControl)` — управление.
- `scene::SceneApp` — окно SDL3 и контекст OpenGL 3.3 Core (глубина 24 бита,
  сглаживание MSAA ×4): `Init(config)`, `PollEvents()`, `BeginFrame()`,
  `RenderScene(camera, drawCallback)`, `Present()`, `Shutdown()`.
  `Config` задаёт заголовок, размер окна при масштабе 1 и флаг `hidden`
  (окно не показывается, кадры собираются как обычно).
- `app::EditorDock` (`editorDock.h`) — док-панель редактора, общая для обоих
  приложений: `EditorDock(host, dataDirectory)` создаёт и связывает панели
  Ragdoll и Animation с общим окном; `draw()` — фаза виджетов (подготовка
  панелей и сам док), `drawScene(renderer)` — скелет хоста и отладка Ragdoll по
  настройкам панели; `ragdoll()` — панель Ragdoll (снимок и настройки отладки).

Редактор WOS `scene3d_editor` собирает кадр из тех же частей `SceneApp` без
`RunSceneDemo` и без хоста сцены: `WorldPanel::draw` (GUI, режимы и подтверждения)
→ горячие клавиши → ввод (`PlayerInputReader`: свободная камера вне Simulation,
игровой ввод в нём) → `Player::update` (персонаж и камера) → `World::frame(dt)`
(контроллеры, `PlayerBinding` — Transform игрока из персонажа плагина, урон,
очередь) → `RenderScene` (сетка на `floor_height`, прокси объектов, модель
игрока, gizmo) → `Present()`. Клик в viewport (`io.WantCaptureMouse` выключен)
идёт в `WorldEditor::viewportPress` — рукоять gizmo или выбор объекта.

### Рендерер (`glScene.h`)

`glscene::Renderer` — тонкий слой над glad. `Init(lineWidth)` создаёт
шейдеры и буферы (нужен текущий контекст), `Begin(view, projection, width,
height)` начинает кадр, примитивы между `Begin()` и `End()` составляют сцену:

| Примитив | Что рисует |
|---|---|
| `DrawGrid(slices, spacing)` | сетка в плоскости y = 0 с центром в начале координат |
| `DrawLine(from, to, color, width = 0)` | отрезок; `width = 0` — толщина по умолчанию |
| `DrawSphere(center, radius, color)` | сфера |
| `DrawSphereWires(center, radius, slices, stacks, color)` | сфера проволокой: параллели и меридианы |
| `DrawCylinder(from, to, radius, color)` | цилиндр между двумя точками (кость) |
| `DrawLabel(worldPosition, text, color)` | подпись у точки сцены |

- Тела (сферы, цилиндры) выводятся сразу, с проверкой глубины, с простым
  освещением — свет сверху и чуть справа от камеры.
- Линии накапливаются и выводятся в `End()` поверх тел полосами постоянной
  толщины в пикселях: широкие линии `glLineWidth` в базовом профиле OpenGL не
  гарантированы. Глубина проверяется, но не записывается. Буфер — 4096
  линий; заполнившись, выводится и очищается.
- Подписи тоже накапливаются: это текст в экранных координатах, его
  выводит `SceneApp` в конце кадра средствами ImGui (`Labels()` даёт список
  подписей текущего кадра).
- Матрицы — `glscene::Mat4` (столбцовая запись): `Perspective(fovy, aspect,
  zNear, zFar)` и `LookAt(eye, center, up)`. Цвет — `glscene::Color{r, g, b, a}`
  и именованные (`glscene::Red`, `Green`, `Blue`, `Yellow`, `Orange`,
  `Purple`, `Pink`, `DarkGray`, …).
- Расчёты сцены ведутся в double (`osg::Vec3d`), в OpenGL уходят float.

### Отрисовка скелета (`drawSkeleton.h`)

```cpp
// Кости и суставы; по умолчанию — и локальные оси. Вызывать внутри кадра.
void DrawSkeleton(glscene::Renderer& renderer, const skel::Skeleton& sk,
                  const skeldraw::SkeletonDrawStyle& style = {});

// Локальные оси всех костей отдельно (оси фиксированной длины).
void DrawCoordinateSystem(glscene::Renderer& renderer, const skel::Skeleton& sk,
                          float axisLength = 0.18f);

// Подписи костей: имя кости у её сустава, поверх сцены.
void DrawBoneNames(glscene::Renderer& renderer, const skel::Skeleton& sk,
                   const glscene::Color& color = glscene::DarkGray);
```

Вид задаёт `skeldraw::SkeletonDrawStyle`:

| Поле | По умолчанию | Смысл |
|---|---|---|
| `boneColor`, `jointColor` | синий, красный | цвета костей и суставов |
| `boneDiameterRatio`, `maxBoneRadius` | 0.10, 0.025 | диаметр цилиндра — длина кости × ratio, но не шире `2 · maxBoneRadius` |
| `jointDiameterRatio`, `maxJointRadius` | 0.25, 0.03 | диаметр сферы — длина кости × ratio (не больше 0.25), но не шире `2 · maxJointRadius` |
| `drawAxes` | `true` | локальные оси в каждом суставе, длиной в два радиуса сферы |

Скелет рисуется от `sk.world_root_position`. Порядок преобразований тот же,
что в прямой кинематике: смещение кости поворачивается мировой ориентацией
родителя, мировая ориентация кости — её локальная ориентация, умноженная на
мировую ориентацию родителя.

`app::EditorDock::drawScene` (его вызывают оба приложения) рисует только
`DrawSkeleton` и отладку Ragdoll; подписи и отдельные оси можно добавить в
свой `drawCallback`.

## Скелет и прямая кинематика

`skeleton.xml` — 75 суставов; корень `RootNode` находится над `typeV`.
Мировая система: **Y — вверх**, персонаж обращён к **+X**, «за спиной» — −X,
левая рука — в −Z, правая — в +Z.

### Загрузка (`Skeleton::load`)

- Читается первый `<node>` первой `<visual_scene>`; дальше — рекурсивно
  дочерние узлы с `type="JOINT"`. У узла читаются атрибут `id` и первый
  элемент `<matrix>` — 16 чисел через пробел.
- Матрица узла в файле — построчно, в столбцово-векторной записи (трансляция
  — в 4-м столбце). Загрузчик транспонирует её в запись osgMath: смещение
  узла — последняя строка, строки блока поворота — оси кости в системе
  родителя. Из них получаются `length` и `orientation` кости.
- Масштаб блока поворота и отражение (такие блоки бывают у листьев `*Nub`) в
  ориентацию не входят — берётся ближайший поворот (`osg::quatFromMatrix`).
- Матрица, в которой меньше 16 чисел, — ошибка файла: `load` возвращает
  `false`, скелет остаётся пустым. То же — если файл не открылся или в нём
  нет `visual_scene` с узлами. При повторном вызове ранее загруженный
  скелет заменяется.

### Кости (`bone.h`)

`skel::Bone` — узел дерева; дочерние кости хранятся в нём по значению.
Кость нельзя копировать — только перемещать; `Skeleton` — ни копировать, ни
перемещать: его поле `bones` хранит указатели внутрь собственного дерева.

| Чтение | Запись |
|---|---|
| `get_id()` — имя кости | `set_id(id)` |
| `get_length()` — смещение сустава кости от сустава родителя, в системе родителя | `set_length(offset)` |
| `get_orientation()` — ориентация кости относительно родителя (кватернион) | `set_orientation(q)` |
| `get_child()` — дочерние кости (`ed::list<Bone>`) | |

`set_length()` и `set_orientation()` заодно обновляют матрицу узла кости.

### Скелет (`skeleton.h`)

- `Skeleton::skeleton` — корневая кость (всё дерево).
- `Skeleton::bones` — указатели на все кости в порядке обхода дерева в
  глубину; `Skeleton::bone_names` — имя → индекс в `bones`.
- `Skeleton::chains` — для каждой кости цепочка от неё к корню (индексы
  `bones`); `chains[i][0] == i`, последняя кость цепочки — корень (индекс 0).
- `Skeleton::world_root_position` — позиция корня скелета в мировых
  координатах: от него рисуется скелет.

### Прямая кинематика (`chainPosition.h`)

`skel::ChainFk` считает мировые преобразования костей одной цепочки и
кэширует их. Цепочка задаётся индексами `Skeleton::bones` от кости (индекс 0)
к корню — обычно это элемент `Skeleton::chains`.

```cpp
// Связывает цепочку с костями скелета и задаёт систему отсчёта её последней
// кости: rootPosition — мировой сустав этой кости, rootOrientation — мировая
// ориентация её родителя.
ChainFk(const ed::vector<Bone*>& bones, const osg::Vec3d& rootPosition,
        const osg::Quatd& rootOrientation = osg::Quatd());
void init(const ed::vector<Bone*>& bones, const osg::Vec3d& rootPosition = osg::Vec3d(),
          const osg::Quatd& rootOrientation = osg::Quatd());

// Подготавливает кэш цепочки длины size и заново задаёт систему отсчёта
// (по умолчанию — начало координат, тождественный поворот).
void reset(size_t size, const osg::Vec3d& rootPosition = osg::Vec3d(),
           const osg::Quatd& rootOrientation = osg::Quatd());

// Помечает устаревшими преобразования от позиции position к началу цепочки.
void invalidate(size_t position);

// Мировые ориентация и положение сустава кости в позиции index цепочки.
const osg::Quatd& world_orientation(const ed::vector<uint32_t>& chain, size_t index);
const osg::Vec3d& world_position(const ed::vector<uint32_t>& chain, size_t index);
const osg::Quatd& root_orientation() const;

// Локальные ориентация и смещение кости; запись ориентации (без сброса кэша).
osg::Quatd local_orientation(uint32_t index);
osg::Vec3d local_length(uint32_t index);
void set_local_orientation(uint32_t index, const osg::Quatd& orientation);
```

- Смещение кости поворачивается мировой ориентацией родителя: сустав кости =
  сустав родителя + ориентация родителя × `length`. Хвост корневой кости (от
  её сустава до места крепления детей) прибавляется без поворота — ориентация
  корня его не разворачивает.
- В osgMath произведение `a * b` означает «сначала a, потом b»: мировая
  ориентация кости = локальная × родительская.
- Кэш не отслеживает изменения костей сам: после `set_orientation()` нужно
  вызвать `reset()` (вся цепочка) или `invalidate()` (от заданной позиции к
  началу цепочки). Устаревшие преобразования пересчитываются при следующем
  обращении.

Пример:

```cpp
#include <numbers>
#include "skeleton.h"
#include "chainPosition.h"
#include "drawSkeleton.h"
#include "sceneRender.h"

skel::Skeleton sk;
if (!sk.load("skeleton.xml")) { /* файл не открылся или некорректен */ }

// Поза: ориентация кости относительно родителя — поворот на 90° вокруг Z.
const size_t hand = sk.bone_names.at(ed::string("typeV_L_Hand"));
sk.bones[hand]->set_orientation(osg::Quatd(std::numbers::pi / 2, osg::Vec3d(0, 0, 1)));

// Мировые положение и ориентация сустава кисти.
const ed::vector<uint32_t>& chain = sk.chains[hand];        // от кости к корню
skel::ChainFk fk(sk.bones, sk.world_root_position);
fk.reset(chain.size(), sk.world_root_position);
const osg::Vec3d& joint = fk.world_position(chain, 0);      // сустав кисти
const osg::Quatd& axes  = fk.world_orientation(chain, 0);   // оси кости в мире

// Сцена: камера управляется мышью, скелет рисуется в каждом кадре, ось X
// кости кисти в мире — зелёным отрезком длиной 0,1.
const bool ok = RunSceneDemo(
    [&](glscene::Renderer& renderer)
    {
        DrawSkeleton(renderer, sk);
        renderer.DrawLine(joint, joint + axes * osg::Vec3d(0.1, 0.0, 0.0), glscene::Green);
    });
```

### Дополнения к математике (`osgMath/osg/mathCompat.h`)

Функции в `namespace osg` поверх типов osgMath:

- `normalize(q)` — нормировать кватернион; `isValid(q)`, `isFinite(v)` —
  числовые проверки (NaN и бесконечность; у кватерниона ещё ненулевая длина);
- `fromToRotation(from, to, rotation, preferredAxis)` — минимальный поворот
  от одного направления к другому; для противоположных направлений ось
  берётся из `preferredAxis`;
- `quatFromMatrix(mat)` — кватернион из матрицы в записи osgMath (блок
  поворота может быть умножен на масштаб или содержать отражение),
  `matrixFromQuat(mat, q)` — обратно (трансляция матрицы сохраняется);
- `quatFromEuler(yaw, pitch, roll)` / `eulerFromQuat(q)` — углы Эйлера
  (вокруг Z, затем новой Y, затем новой X) и обратно;
- `positionFromMatrix(mat)`, `positionToMatrix(mat, point)` — трансляция
  матрицы (последняя строка);
- `matrixFromEuler(x, y, z, yaw, pitch, roll)` / `eulerFromMatrix(mat)` —
  поза проекта (X — вперёд, Y — вверх, Z — вправо) из положения и углов
  Эйлера в градусах и обратно; `eulerDegFromMatrixPrev(pose, previous)` —
  углы Эйлера с непрерывностью относительно предыдущей позы;
- `operator<<` — вывод `Vec3d` в поток.

## Система объектов мира (WOS)

Ядро — библиотека `wos_core` (`plugins/wos`), открытые заголовки `wos/`.
Только osgMath, tinyxml2 (через `scene3d_core`) и стандартная библиотека:
без SDL3, OpenGL, ImGui и Jolt Physics (Classes § 12.11). Физика подключается
через интерфейс `wos::IPhysicsStep`, Animation и Ragdoll — через слушатель
события смерти и компоненты-связи `AnimationBindingComponent` /
`RagdollBindingComponent`.

| Заголовок | Что там |
|---|---|
| `wosTypes.h` | `ObjectID` (устойчивый, не переиспользуется), `SceneMode`, категории, `Error` с контекстом, имена значений для XML и GUI |
| `Transform.h` | `Transform`: положение (м), поворот (единичный `osg::Quatd`), масштаб (> 0); `matrix()` — S → R → T |
| `Components.h` | `HealthComponent`, `DurabilityComponent`, `PhysicsComponent`, `CollisionShape`/`CollisionComponent`, `BehaviourComponent`, связи с плагинами |
| `Controller.h` | `IController` и его реализации: `PlayerController`, `ScriptController`, `HybridController`, `AIController` (обёртка над «мозгом»), `IdleController` |
| `WorldObject.h` | `WorldObject` → `Character`, `PhysicalAsset`, `StaticAsset`, `StructuralAsset` |
| `SceneState.h` | `ObjectState` / `SceneState` — описание объекта и снимок сцены (конфигурация + динамика) |
| `ObjectRegistry.h`, `ObjectFactory.h`, `ObjectLifecycle.h`, `DamageSystem.h` | реестр, фабрика с проверкой, очереди жизненного цикла, урон и событие смерти |
| `SceneFile.h` | XML Scene File: `loadSceneFile`, `saveSceneFile` (атомарно), `serializeSceneState` / `parseSceneState` |
| `World.h` | `wos::World` — фасад: режимы, кадр, объекты, снимки, Save/Load; `IPhysicsStep` |

### World

```cpp
#include "wos/World.h"

wos::World world;
world.setFloorHeight(0.0);                       // м; хранится в Scene File

// Редактор (Edit/Pause): описание объекта — его начальное состояние.
wos::ObjectState hero = wos::makeObjectState(wos::ObjectCategory::Character, "Hero", "characters/hero");
hero.character.controllerKind = wos::ControllerKind::Player;
const wos::ObjectID heroId = *world.create(hero);          // create — std::expected<ObjectID, Error>
wos::ObjectState crate = wos::makeObjectState(wos::ObjectCategory::PhysicalAsset, "Crate", "assets/crate");
crate.physical.collision = wos::CollisionShape::box(osg::Vec3d(0.3, 0.3, 0.3));
const wos::ObjectID crateId = *world.create(crate, 0.3);  // aboveFloor: y = floor_height + 0.3

world.save("scene.xml");                          // baseline = сохранённое состояние
world.play();                                     // Edit → Simulation
world.queueDamage(wos::DamageEvent{crateId, 1000.0, wos::ObjectID::invalid(),
                                   wos::DamageType::Kinetic});
world.frame(deltaTime);                           // фиксированные подшаги 1/60 с, ≤ 5 за кадр:
                                                 // контроллеры → физика → урон → очередь
world.pause();                                    // системы заморожены, редактирование разрешено
world.destroy(heroId);
world.stop();                                     // мир возвращается к последнему Save
```

- **Режимы** (Engine_Logic § 1–§ 2): `play` — из Edit, `pause` — из Simulation,
  `resume` — из Pause, `stop` — из Simulation/Pause; неверный переход —
  `ErrorCode::WrongMode`. В Simulation `create`/`destroy`/`rename`/`setTransform`/
  `setObjectState`/`notifyModified`/`save`/`restore` возвращают `WrongMode`;
  игровые системы пользуются `queueSpawn`/`queueDestroy`/`queueDamage` — они
  исполняются на границе подшага, удаление тел — в безопасной фазе.
- **Baseline**: `play` берёт его из последнего успешного Save/Load (пока сцена не
  сохранялась — из состояния на момент Play); `stop` приводит мир к нему: созданные
  после baseline объекты удаляются, удалённые воссоздаются с прежними `ObjectID`,
  состояния перезаписываются. `isDirty()` — правки после Save или отличие от
  baseline (результаты моделирования).
- **Урон** (Classes § 7): `DamageSystem` различает `HealthComponent` персонажа и
  `DurabilityComponent` Physical Asset; Static/Structural не повреждаются. Смерть
  формируется однократно (`DeathEvent` через `setDeathHandler`; политика `Ragdoll`/
  `Animation` выполняет слушатель), прочность на нуле — запрос удаления.
- **Физика**: `setPhysics(IPhysicsStep*)` — World не владеет шагом и вызывает
  `objectAdded` / `objectRemoving` / `objectModified` / `step` /
  `simulationStarted` / `simulationPaused` / `simulationStopped`. Пока реализации
  нет: `PhysicsComponent` и `CollisionComponent` хранят только описания.

### Scene File

XML (`format="1"`), tinyxml2. Постоянная конфигурация — в элементе категории,
динамика (скорости, время контроллера и анимации) — в `<motion>` и `<controller>`;
сохранение в Pause пишет и результаты моделирования (Engine_Logic § 7.2).

```xml
<?xml version="1.0"?>
<scene format="1" floor_height="0">
    <object id="1" name="Hero" type="Character" resource="characters/hero" ...>
        <transform position="0 0 0" rotation="0 0 0 1" scale="1 1 1"/>
        <character maxHealth="100" health="70" deathPolicy="Ragdoll" controller="Player">
            <controller heading="1.25" time="0"/>
            <animation clip="Walk_F_Loop" time="0.5" playing="true" active="true"/>
            <ragdoll profile="plugins/ragdoll/profiles/typeV_human.xml" active="false"/>
        </character>
    </object>
    <object id="2" name="Crate" type="PhysicalAsset" resource="assets/crate">
        <transform position="0 0.3 0" rotation="0 0 0 1" scale="1 1 1"/>
        <physical mass="20" friction="0.5" restitution="0" linearDamping="0.05" angularDamping="0.05"
                  maxDurability="50" durability="17.5">
            <collision shape="Box" halfExtents="0.3 0.3 0.3"/>
            <motion linear="1.5 -2.25 3.125" angular="0.1 0.2 -0.3"/>
        </physical>
    </object>
    <object id="3" name="Ground" type="StaticAsset" resource="assets/ground">
        <transform .../>
        <static collidable="true"><collision shape="Box" halfExtents="50 0.5 50" offset="0 -0.5 0"/></static>
    </object>
    <object id="4" name="Hangar" type="StructuralAsset" resource="assets/hangar">
        <transform .../>
        <structural><collision shape="Box" .../><collision shape="Sphere" radius="0.5"/></structural>
    </object>
</scene>
```

`<collision>`: `shape="Box" halfExtents="x y z"`, `shape="Sphere" radius="r"`,
`shape="Capsule" radius="r" halfHeight="h"` (ось — локальная Y); необязательные
`offset` и `rotation` — положение фигуры в осях объекта. Кватернион — `x y z w`.
Запись атомарна (Engine_Logic § 7.3): временный файл → проверка повторным чтением
→ замена; при ошибке прежний файл цел, `baseline` не меняется.

## Тесты

Google Test v1.18.0 (подключён через `FetchContent`). Запуск:

```bash
ctest --preset debug            # или release
build/scene3d_tests.exe ../animations/skeleton.xml  # из build/
build/scene3d_tests.exe --gtest_filter=Loader.*  # один набор
```

61 тест в 12 наборах (`scene3d_tests`):

| Набор | Тестов | Что проверяет |
|---|---|---|
| `Matrix`, `Quaternion`, `Vector` | 10, 9, 5 | соглашения osgMath: порядок произведений, хранение трансляции, матрица из кватерниона |
| `FromToRotation`, `QuatFromMatrix` | 8, 6 | минимальный поворот между направлениями; кватернион из матрицы в записи osgMath: масштаб и отражение блока поворота, обратный ход через матрицу, транспонированная матрица даёт обратный поворот |
| `Loader` | 5 | структура скелета, отсутствующие и некорректные файлы, повторная загрузка (поза файла, порядок обхода дерева), единичная длина ориентаций всех костей, матрица узла (смещение, поворот, масштаб блока поворота) |
| `BoxMesh`, `ToMat4`, `ModelInFrame`, `FirstPersonProjection` | 4, 1, 1, 1 | геометрия рендерера: меш параллелепипеда, матрица osgMath в записи OpenGL, проход от первого лица |
| `PlayerInput` | 8 | ввод игрока: поворот головы при зажатой RMB, колесо, клавиши вида и свободной камеры, WASD, походка и положения |
| `PlayerCamera` | 3 | препятствия для камеры игрока: зазор над полом меньше радиуса сферы коллизий рига; третий вид лёжа при взгляде вверх держит дистанцию, стоя не меняется |

Общие помощники — `tests/testUtils.h`: повороты вокруг осей, сравнение
ориентаций, загрузка скелета, мировая ориентация кости, снимок позы,
позиция сустава по прямой кинематике.

Остальные цели тестов (каждая — тот же Google Test и аргументы с путями к
скелету и профилю; собираются при включённых `SCENE3D_BUILD_TESTS` и опции
своей подсистемы):

| Цель | Тестов | Исходники и что проверяют |
|---|---|---|
| `ragdoll_tests` | 112 | `plugins/ragdoll/tests/` — плагин, менеджер, профили, адаптер скелета, преобразование поз, физическое ядро |
| `animation_tests` | 48 | `plugins/animation/tests/` — загрузка скелета, транспорт плеера и bind-поза, загрузчик клипов (реальные клипы `animations/` и синтетические assbin-файлы) и сканирование каталога, загрузчик бленд-спейсов (реальный `animations/bs_move_simple.lua` и синтетические Lua-файлы), наличие файлов-аргументов |
| `character_tests` | 183 | `plugins/character/tests/` — решатель камеры, персонаж, Locomotion, позы модели, оружие, игрок |
| `gui_tests` | 66 | `tests/gui/` — хост сцены, панели редактора и док приложений (`EditorDock`) с headless ImGui; редактор WOS (`testWorldPanel.cpp`: логика `WorldEditor` — сцены, объекты, режимы с подтверждениями, файлы, доступность команд; математика `worlddraw` — лучи, пересечения, gizmo; панель `WorldPanel` — строки дерева, щелчки мышью, заблокированные кнопки, модальные окна) |
| `wos_tests` | 63 | `plugins/wos/tests/` — ядро WOS: Transform, реестр и фабрика, контроллеры, DamageSystem, режимы сцены и baseline, фиксированный шаг, Scene File, новая сцена (`World::reset`) |

## Известные ограничения

- Скелет — только каркас: кости-цилиндры и сферы суставов, без меша и
  скиннинга.
- Приложение не меняет позу: скелет всегда стоит в позе файла. Ориентации
  костей меняет внешний код — через `Bone::set_orientation()`; чтобы
  увидеть изменение, `ChainFk` нужно перевести в новое состояние
  (`reset()` / `invalidate()`), отрисовка же каждый кадр обходит дерево
  заново и специальной подготовки не требует.
- Подписи костей выводятся поверх сцены и не учитывают перекрытия.
- Линии — полосы постоянной толщины в пикселях, сглаживание линий — только
  за счёт MSAA окна.
- Шрифт интерфейса содержит латиницу и кириллицу; текст в других алфавитах
  не отобразится.
- `ChainFk` не знает `Skeleton::world_root_position`: мировую позицию корня
  ему передают явно (`rootPosition`), иначе цепочка считается от начала
  координат.
- Редактор WOS: физики тел ассетов нет (объекты стоят, где их поставили;
  `IPhysicsStep` реализует только привязка игрока), меши моделей не
  загружаются — объекты рисуются прокси по коллизионным фигурам; Undo/Redo
  нет; ссылки на ресурсы (модель, скелет, клип, профиль) не проверяются;
  ссылка на ресурс не может быть пустой (фабрика отвергает описание).
  Вкладок плагинов Animation/Ragdoll в редакторе WOS нет.
