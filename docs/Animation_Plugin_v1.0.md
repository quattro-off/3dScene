# Техническая спецификация
# Animation Plugin v1.0

**Проект:** 3dScene
**Подсистема:** Animation — источник позы скелета
**Язык:** C++23
**Статус:** Шаблон; наполнение подсистемы не определено. Реализованы загрузка
скелета (`anim::loadSkeleton`, § 4.6), показ загруженного скелета на сцене,
загрузчик клипов на Assimp (`anim::loadAnimationClip`,
`anim::scanAnimationDirectory`, § 4.2; стадия А, § 8) и загрузчик
бленд-спейсов из Lua-файлов (`anim::loadBlendSpace`, § 3.4, § 4.7; стадия Б).
Остальные контракты (§ 4.3–4.5) — каркас с заглушками, помеченными «TODO
шаблона» (состав — § 2.4). Покрыто юнит-тестами `animation_tests` (загрузка
скелета, шаблон, загрузчик клипов, загрузчик бленд-спейсов) и GUI-тестами
`gui_tests` (хост сцены и панели редактора). Код:
`plugins/animation/` (ядро), `plugins/animation/tests/`,
`source/animationPanel.*`, `source/editorPanel.*` (приложение)
**Документ-пара:** Спецификация GUI «Ragdoll GUI» v1.0 (§ 11 «Вкладка Animation»),
спецификация «Ragdoll Plugin» v1.2 (§ 5.4, § 10, § 16)

Настоящий документ фиксирует архитектуру, модель данных и контракты классов и
функций подсистемы анимации: загрузка структуры скелета и анимаций, выбор
клипа, проигрывание и передача позы в скелет. Скелет читается ядром проекта из
COLLADA-файла (`skeleton.xml`), как и раньше; клипы анимаций — файлы `*.anim`
(бинарный дамп сцены Assimp), их читает библиотека Assimp (Open Asset Import
Library). Контракты записаны как каркас для будущего наполнения; что из них
реализовано — § 2.4, стадии — § 8.

GUI-интерфейс подсистемы (вкладка «Animation» док-панели) определён в
спецификации GUI v1.0 § 11; настоящий документ отвечает за то, из каких
классов и функций вкладка и физическая часть сцены собираются.

---

# 1. Назначение и область применения

## 1.1. Цель

Подсистема Animation является **источником позы** скелета в терминах
спецификации Ragdoll v1.2 § 16. В статусе шаблона она:

- загружает структуру скелета из файла для вкладки Animation (§ 4.6, § 5.3).
  Разбор файла делает ядро проекта, поэтому скелет не зависит от этой
  подсистемы: плагину Ragdoll нужен скелет, анимация необязательна;
- хранит bind-позу загруженного скелета и возвращает в неё (`resetToBind`);
- показывает загруженный скелет на сцене (отрисовка — приложение,
  `DrawSkeleton` в `source/scene3d.cpp`);
- читает файлы анимаций `*.anim` библиотекой Assimp в модель клипа
  (`anim::loadAnimationClip`, § 3.3, § 4.2) и сканирует каталог клипов
  (`anim::scanAnimationDirectory`); выбор клипа в GUI (GUI § 11.4) — заглушка;
- читает описания бленд-спейсов из Lua-файлов каталога клипов
  (`anim::loadBlendSpace`, § 3.4, § 4.7): оси, узлы и главное движение —
  как записано в файле; веса узлов и смешивание поз — вне объёма (§ 7).

Спроектированы и не реализованы (§ 2.4):

- проигрывание клипа: вычисление поз костей и запись их в `skel::Skeleton`;
- смешивание узлов бленд-спейса: веса по значениям осей, поза из клипов узлов;
- отсчёты позы адаптеру (`SkeletonAdapter::samplePose`), откуда подсистема
  Ragdoll берёт скорости при активации (§ 16.2);
- линейная скорость корневого тела в режиме анимации (§ 11.6 GUI).

## 1.2. Границы

- Подсистема не выполняет физических вычислений: Jolt Physics не подключается.
- Подсистема не владеет скелетом и адаптером: время жизни — как у
  `SkeletonAdapter` (инвалидируется при повторной загрузке скелета: срок
  жизни — спецификация Ragdoll v1.2 § 8.4, замена скелета — § 5.3).
- Подсистема не рисует: показ скелета на сцене делает приложение средствами
  `glscene::Renderer`.
- Подсистема не разбирает формат клипа сама: файл читает Assimp. Его типы не
  выходят за пределы `animationLoader.cpp` (§ 4.2); открытые заголовки
  остаются на osgMath и стандартной библиотеке.
- Подсистема не берёт скелет и bind-позу из файла анимации: дерево узлов в
  `.anim` — поза нулевого кадра (§ 3.3); bind-позой служит только
  `skeleton.xml`.
- Подсистема не выполняет ретаргетинг: клип применим к скелету, у которого
  id костей совпадают с именами каналов файла (§ 4.2).
- Панель GUI — код приложения (`source/animationPanel.*`, GUI § 11.7);
  ядро (`animation_core`) не зависит от ImGui, OpenGL и SDL3.

## 1.3. Место в системе

```
skeleton.xml ──> anim::loadSkeleton() ──> skel::Skeleton (хост) ──> DrawSkeleton
                                                    │
                                                    v createSkeletonAdapter
                                              SkeletonAdapter ──> RagdollManager
                                                    ^
                                          AnimationSource (bind-поза, resetToBind)
                                                    ^           │ владеет
                                            AnimationPanel      v
                                                    │     AnimationPlayer
                                                    │ setClip    ^
                                                    │            │
Crouch_Idle.anim ──> Assimp ──> anim::loadAnimationClip() ──> AnimationClip
```

Клип и скелет не ссылаются друг на друга: связь — по id костей
(`Skeleton::bone_names`). Скелет нужен загрузчику только для проверки (штрих
на схеме опущен), плееру — для прямой кинематики.

---

# 2. Сборка и каталоги

| Цель | Содержимое | Зависимости |
|---|---|---|
| `animation_core` | `plugins/animation/src/`: загрузка скелета, загрузчик клипов, загрузчик бленд-спейсов (`animationBlend.cpp`, читатель Lua-таблиц `luaTable.*` — внутренние), плеер, источник | `scene3d_core` (osgMath, skeleton.h); `assimp::assimp` — закрытая зависимость (§ 2.1) |
| `scene3d` (приложение) | `source/animationPanel.h/.cpp`: вкладка «Animation» | `animation_core`, `imgui` |
| `animation_tests` | `plugins/animation/tests/`: загрузка скелета, транспорт плеера и bind-поза, загрузчик клипов, загрузчик бленд-спейсов | `animation_core`, `assimp::assimp` (тест сборки импортёра), GTest |
| `gui_tests` | `tests/gui/`: хост сцены и панели редактора (headless ImGui) | исходники приложения, `animation_core`, `ragdoll_plugin`, `imgui`, GTest |

- Опция сборки `SCENE3D_BUILD_ANIMATION` (по умолчанию `ON`); при `OFF`
  вкладка «Animation» рисуется заглушкой (GUI § 1.2), ядро не собирается.
  `AnimationSource` работает через `SkeletonAdapter` плагина Ragdoll: при
  `SCENE3D_BUILD_RAGDOLL = OFF` хост не создаёт источник
  (`Scene::animationSource()` возвращает `nullptr`). Цель `gui_tests`
  собирается только при обеих опциях.
- Открытые заголовки — `plugins/animation/include/animation/`:
  `animationTypes.h`, `animationSkeleton.h`, `animationLoader.h`,
  `animationPlayer.h`, `animationSource.h`, `animationBlend.h`. Только osgMath
  и стандартная библиотека; заголовки Assimp в них не входят (§ 2.1).
- Каталог данных приложения — каталог над каталогом исполняемого файла
  (`build/`): в нём лежат `plugins/ragdoll/profiles/` и каталог данных
  анимации `animations/` — в нём `skeleton.xml`, клипы `*.anim` (GUI § 11.4)
  и бленд-спейсы `*.lua` (§ 3.4). Эталонные файлы тестов —
  `animations/Stand_Idle_Short.anim` (§ 6, п. 3) и `animations/bs_move_simple.lua`
  (§ 6, п. 9).

## 2.1. Зависимость Assimp

Assimp (Open Asset Import Library) читает файлы клипов; версия фиксируется в
CMake и скачивается при конфигурации, как Jolt Physics и Google Test. Цель
`assimp::assimp` подключается к `animation_core` как закрытая зависимость: она
нужна только `animationLoader.cpp` (§ 4.2) и не переходит в цели приложения.

```cmake
if(SCENE3D_BUILD_ANIMATION)
    include(FetchContent)

    # Значения по умолчанию Assimp проекту не подходят: он собирается
    # разделяемой библиотекой, со своим набором тестов и с /WX. Настройки
    # задаются до FetchContent_MakeAvailable.
    set(BUILD_SHARED_LIBS OFF)                      # статическая библиотека, как остальные зависимости
    set(USE_STATIC_CRT OFF)                         # динамический CRT, как у проекта (/MD, /MDd)
    set(ASSIMP_BUILD_TESTS OFF)                     # тесты Assimp не собираются
    set(ASSIMP_INSTALL OFF)                         # используется внутри проекта, без установки
    set(ASSIMP_WARNINGS_AS_ERRORS OFF)              # сторонний код: без /WX, как imgui и glad
    set(ASSIMP_INJECT_DEBUG_POSTFIX OFF)
    set(ASSIMP_NO_EXPORT ON)                        # экспорт не нужен, только чтение
    set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF)  # из импортёров нужен только assbin (§ 3.3)
    set(ASSIMP_BUILD_ASSBIN_IMPORTER ON)

    FetchContent_Declare(assimp
        URL https://github.com/assimp/assimp/archive/refs/tags/v6.0.6.zip
    )
    FetchContent_MakeAvailable(assimp)              # цель assimp::assimp
```

- Для цели: `target_link_libraries(animation_core PUBLIC scene3d_core PRIVATE
  assimp::assimp)` — так же, как Jolt подключён к `ragdoll_core`.
- Параметры проверены по CMake-скриптам Assimp v6.0.6 (`CMakeLists.txt`,
  `code/CMakeLists.txt`): `BUILD_SHARED_LIBS`, `ASSIMP_BUILD_TESTS`,
  `ASSIMP_INSTALL`, `ASSIMP_WARNINGS_AS_ERRORS`, `ASSIMP_INJECT_DEBUG_POSTFIX`
  по умолчанию включены; импортёр assbin включается опцией
  `ASSIMP_BUILD_ASSBIN_IMPORTER`, цель `assimp::assimp` — псевдоним, созданный
  в дереве исходников. Формат assbin 1.0 и его чтение (`AssbinLoader.cpp`) не
  менялись между линейками 5.4 и 6.0, поэтому для файлов проекта подходит и
  более ранняя версия — достаточно, чтобы она была зафиксирована одна.
- Тестам сборки служит `Assimp::Importer::IsExtensionSupported("assbin")`
  (§ 6, п. 3): `false` означает, что импортёр assbin выключен при конфигурации.
- `animation_tests` получает пути к скелету, эталонному клипу и бленд-спейсу
  аргументами: `animation_tests <animations/skeleton.xml>
  <animations/Stand_Idle_Short.anim> <animations/bs_move_simple.lua>`.

«Плагин» в названии — в том же смысле, что у Ragdoll: отдельная цель сборки,
включаемая опцией, с собственными открытыми заголовками. Интерфейса вида
`IRagdollPlugin` здесь нет: подсистеме не нужны колбэки сцены, хост вызывает
`anim::loadSkeleton` и подключает `AnimationSource` сам (см. § 5.3).

## 2.4. Статус шаблона

| Контракт | Состояние |
|---|---|
| `anim::loadSkeleton` (§ 4.6) | реализован |
| bind-поза и `AnimationSource::resetToBind` (§ 4.4) | реализован |
| транспорт плеера: `setClip`, `play/pause/stop`, `seek`, `setSpeed`, `setLoop`, `tick` (§ 4.3) | реализован |
| поза по трекам клипа (`AnimationPlayer::evaluate`) | заглушка: выдаётся bind-поза, прямая кинематика по дереву |
| запись поз в скелет и `samplePose` (`AnimationSource::update`, `applyAt`) | заглушка: ничего не пишет, `update` возвращает `false` |
| `loadAnimationClip`, `scanAnimationDirectory` (§ 4.2) | реализованы (стадия А): чтение через Assimp, проверки и тексты причин § 4.2 |
| модель данных клипа (§ 3) | реализована по § 3.1, § 3.2 (`animationTypes.h`): потоки ключей позиции и поворота каждой кости |
| зависимость Assimp (§ 2.1) | подключена: FetchContent v6.0.6, только импортёр assbin, закрытая зависимость `animation_core` |
| `loadBlendSpace` (§ 4.7), модель `BlendSpace` (§ 3.4) | реализованы (стадия Б): чтение описания из `*.lua`, проверки и тексты причин § 4.7; без интерпретатора Lua |
| смешивание узлов бленд-спейса (веса, поза) | не определено: вне объёма версии (§ 7) |
| вкладка «Animation» (§ 4.5) | секция «Скелет» работает; «Анимации» и «Проигрывание» — заглушки |

Заглушки помечены в коде «TODO шаблона» (или «TODO(анимация)»). Подключение
заглушек к кадру сохранено: панель вызывает `update()` источника до
физического шага (GUI § 11.7), как это будет делать наполнение.

Стадия А (§ 8) выполнена: блок CMake (§ 2.1), `animationTypes.h` (§ 4.1),
`animationLoader.cpp` (§ 4.2), тесты (§ 6, пп. 3–4). Стадия Б (§ 8) выполнена:
`animationBlend.h` (§ 4.7), `animationBlend.cpp`, читатель Lua-таблиц
`luaTable.*`, тесты (§ 6, п. 9). Следующая — стадия 1 (поза плеера по трекам).

---

# 3. Модель данных

Модель повторяет то, что библиотека Assimp отдаёт для одного канала анимации
(`aiNodeAnim`): у каждой кости — два независимых потока ключей, позиции и
поворота. Модель реализована в `animationTypes.h` (стадия А, § 4.1).

## 3.1. Ключи и треки

- **Ключ** — пара (время, значение); время — в секундах от начала клипа
  (в файле — в тиках, § 3.3).
- **Ключ позиции** — смещение сустава кости от сустава родителя в системе
  родителя, метры: то же, что `Bone::length` у скелета.
- **Ключ поворота** — ориентация кости относительно родителя, единичный
  кватернион: то же, что `Bone::orientation`.
- **Трек кости** — ключи позиции и ключи поворота одной кости. Время в каждом
  потоке строго возрастает (повторов нет). Потоки одного трека независимы:
  число ключей и их времена могут не совпадать, любой поток может быть пуст
  (в файлах набора времена трёх потоков канала совпадают, § 3.3).
- Ключи задают локальное преобразование кости **целиком**: при проигрывании
  значение ключа заменяет bind-значение из `skeleton.xml` (`set_length`,
  `set_orientation`), а не прибавляется к нему. Кость без трека в клипе
  (например, `RootNode`) остаётся в bind-позе.
- Интерполяция: slerp по кратчайшей дуге для поворотов (при отрицательном
  скалярном произведении соседних ключей знак одного из них меняется),
  линейная для позиций; вне диапазона потока — значение крайнего ключа.
- Единицы — метры и секунды, те же, что у скелета: смещения костей в ключах
  позиции совпадают с матрицами `skeleton.xml`, преобразование не нужно (§ 3.3).

## 3.2. Клип

`AnimationClip` — одна анимация (take) файла: имя, частота ключей,
длительность и треки. Клип независим от профиля Ragdoll: трек привязывается
к кости скелета по `id` (`Skeleton::bone_names`).

- `name` — имя файла без расширения: имя анимации в файле всегда «Take 001»
  и клипы не различает.
- `fps` — частота ключей: `mTicksPerSecond`, делённое на медиану интервалов
  между соседними ключами поворота по всем трекам, округлённое до целого; 0,
  если интервалов нет (в клипе меньше двух ключей). В наборе клипов выходит
  30 (879 файлов), 24 (33) или 38 (1).
- `duration` — длительность анимации файла в секундах:
  `mDuration / mTicksPerSecond`.
- `tracks` — треки только тех каналов, чьи имена совпали с id костей скелета,
  в порядке каналов файла (там они отсортированы по алфавиту, а не по дереву).
- `skippedChannels` — сколько каналов файла не попало в треки: имя не является
  костью скелета (служебные узлы `__conn_hand_L/R`, § 3.3) или кость уже
  занята другим каналом.

## 3.3. Формат файла (`*.anim`)

Клип — файл `*.anim`: бинарный дамп сцены Assimp (assbin, формат версии 1.0),
который выдаёт конвертер анимаций (`anim_converter`, сборка на Assimp;
`convert.bat` в каталоге клипов) из FBX-источника. Скелет из этого файла не
берётся — он читается из `skeleton.xml` (§ 4.6); в дампе нужны только анимации.
Ниже — состав формата и свойства **набора клипов** (913 файлов каталога
`animations/typeV/`, образец — `Crouch_Idle.anim`), на которые опирается
контракт § 4.2.

**Заголовок** — 512 байт, поля little-endian:

| Смещение | Размер, байт | Поле | В файлах набора |
|---|---|---|---|
| 0x000 | 44 | Сигнатура `ASSIMP.binary-dump.<дата>\0` | первые 19 байт — `ASSIMP.binary-dump.` |
| 0x02C | 4 | Версия формата, major | 1 |
| 0x030 | 4 | Версия формата, minor | 0 |
| 0x034 | 4 | Ревизия Assimp, записавшей файл | 0 |
| 0x038 | 4 | Флаги сборки Assimp (`aiGetCompileFlags`) | 0x11 (787 файлов), 0x15 (126) |
| 0x03C | 2 | `shortened` | 0 |
| 0x03E | 2 | `compressed` | 0 |
| 0x040 | 256 | Путь выходного файла, строка с `\0` | `.\Crouch_Idle.anim` |
| 0x140 | 128 | Командная строка | пусто |
| 0x1C0 | 64 | Резерв | 0xCD |

Флаги сборки: 0x1 `ASSIMP_CFLAGS_SHARED`, 0x4 `ASSIMP_CFLAGS_DEBUG`,
0x10 `ASSIMP_CFLAGS_SINGLETHREADED` — информационные поля, загрузчик их
не проверяет.

**Чанки** — с 0x200: `uint32` идентификатор, `uint32` длина полезных данных
(без 8 байт заголовка), затем данные; вложенные чанки лежат внутри данных
родителя. Строка — `uint32` длина и символы без завершающего нуля; `float` —
32-битный, время — `double`.

| Чанк | Идентификатор | Данные по порядку |
|---|---|---|
| `AISCENE` | 0x1239 | 7 × `uint32`: флаги сцены, число мешей, материалов, анимаций, текстур, источников света, камер; затем дерево узлов (`AINODE`), меши, материалы, анимации, текстуры, свет, камеры |
| `AINODE` | 0x123C | имя; матрица 4×4 (`float`); число потомков; число мешей; число свойств метаданных; индексы мешей; потомки (вложенные `AINODE`); метаданные |
| `AIANIMATION` | 0x123B | имя; `double mDuration` (тики); `double mTicksPerSecond`; `uint32` число каналов; каналы |
| `AINODEANIM` | 0x1238 | имя узла; `uint32` число ключей позиции, поворота, масштаба; `uint32 mPreState`, `mPostState`; ключи позиции, поворота, масштаба |
| ключ позиции, масштаба | — | `double` время; 3 × `float` (x, y, z) — 20 байт |
| ключ поворота | — | `double` время; 4 × `float` (w, x, y, z) — 24 байт |

Что загрузчик использует и что игнорирует:

- используются только чанки `AIANIMATION` и `AINODEANIM`;
- дерево узлов `AINODE` не используется: его матрицы — поза нулевого кадра
  (совпадает с первыми ключами поворота), а не bind-поза; bind-поза — только
  `skeleton.xml`;
- ключи масштаба не читаются: у скелета нет геометрии, а в файлах масштаб −1
  записан костям-листьям (`typeV_L_Toe0Nub`, `typeV_R_Finger*Nub`);
- `mPreState`/`mPostState` не читаются: во всех файлах 0
  (`aiAnimBehaviour_DEFAULT`), поведение вне диапазона задаёт § 3.1;
- меши, материалы, текстуры, свет, камеры и метаданные игнорируются.

Поведение Assimp при чтении без постобработки (`ScenePreprocessor`
выполняется всегда, флагами `aiProcess_*` не отключается; проверено по
v6.0.6, `code/Common/ScenePreprocessor.cpp`):

- `mDuration == -1` — «длительность не задана»: Assimp заменяет её разностью
  крайних времён ключей, до загрузчика значение −1 не доходит (прочие
  отрицательные и нечисловые значения доходят);
- у канала, где нет какого-либо из трёх потоков (позиции, поворота,
  масштаба), недостающий поток получает один ключ в нуле из матрицы узла —
  если узел канала есть в дереве сцены (`FindNode`). В файлах набора у всех
  каналов три потока; проверка «канал без ключей» (§ 4.2) срабатывает только
  когда узла в дереве нет.

Свойства набора клипов (913 файлов `animations/typeV/`), на которые
опирается контракт § 4.2:

- все файлы — assbin 1.0 без `shortened` и `compressed`, по одной анимации
  «Take 001» в файле; `mTicksPerSecond` 30 (912 файлов) или 24 (1);
  длительность 1…870 тиков;
- в дереве 75 узлов с теми же именами, что у костей `skeleton.xml`
  (`RootNode`, `typeV`, `typeV_Pelvis`, …); в 28 файлах добавлены служебные
  `__conn_hand_L/R` — в `skeleton.xml` они есть, но не `JOINT`, и скелет их
  пропускает; в 17 файлах — узлы камер (`persp1`, `side1`, `back`, …) и чанки
  камер;
- каналов в анимации от 1 до 76; у `RootNode` канала нет ни в одном файле;
  в 27 файлах есть каналы `__conn_hand_L/R` — не кости;
- в потоке канала от 2 (`Javelin_Aim_Point_Center.anim`) до 871 ключа
  (`W2_Stand_Relaxed_Idle_Long_03.anim`); времена трёх потоков канала
  совпадают, первый ключ — в нуле; встречаются почти совпадающие времена
  (интервал 0.005 тика);
- смещения костей в ключах позиции равны матрицам `skeleton.xml` с точностью
  `float` (например, `typeV_L_Calf` — 0.43872); ключи позиции меняются больше
  чем на 1 мм у `typeV_Pelvis` (752 файла), `typeV` (359), бёдер (по 55) —
  поэтому треки позиции нужны каждой кости, а не только корню;
- знаки кватернионов соседних ключей противоположны в 4215 местах (тот же
  поворот, но длинная дуга для slerp) — загрузчик выравнивает знаки (§ 4.2).

Пример — `Crouch_Idle.anim` (879 538 байт): 75 узлов, одна анимация
«Take 001», 74 канала, в каждом по 181 ключу позиции, поворота и масштаба на
целых тиках 0…180; `mDuration` 180, `mTicksPerSecond` 30 — 6.0 с при 30
ключах в секунду. Первый ключ позиции `typeV_Pelvis` — (0.002476, 0.38, 0)
против 0.915 в `skeleton.xml`: клип начинается с приседа.

## 3.4. Бленд-спейс: формат файла (`*.lua`)

Бленд-спейс — узлы в пространстве двух параметров со ссылками на клипы:
«направление × скорость → анимация». Описание записано Lua-таблицей — так
оформлены бленд-спейсы проекта LockOn (`blend_space/` каталога `typeV`:
65 файлов `bs_*.lua` и `offset_*.lua`). Читает его подсистема сама
(`anim::loadBlendSpace`, § 4.7) — без интерпретатора Lua, подмножеством языка
во внутренних `luaTable.*`; код файла не выполняется. В 3dScene файл лежит
рядом с клипами, в `animations/`. Смешивание узлов (веса, позы) — вне объёма
версии (§ 7).

Файл — оператор Lua `[local] blend_space = { ... };`, затем
`global_blend_space = blend_space;` и `return blend_space;` (остаток файла
после первой таблицы пропускается). Таблица: именованные поля и элементы
массива — узлы. Образец (`bs_move_simple.lua`, обрезан):

```lua
local blend_space =
{
    name = 'bs_move_simple',
    type = '2D',                                   -- '1D' | '2D' | 'gesture'
    loop = true,
    x_axis = {name = 'direction', default_value = 0},
    y_axis = {name = 'speed', default_value = 0},

	{x = 0,     y = 0, animation = 'Stand_Idle_Short'},   -- узел: значения осей и клип
	{x = 45,    y = 50, animation = 'Walk_FL_Loop'},

    principal_motion =                             -- необязательно
    {
        params = {'root_distance'},
        fun = function (param)
            return TranslationMatrix(param, 0, 0);
        end,
    },
};
```

| Поле | Куда | Правило |
|---|---|---|
| `name` | `BlendSpace::name` | непустая строка; может не совпадать с именем файла — в наборе в 11 файлах из 65 (опечатки копипаста: `bs_move_aim_manpad_w3.lua` → `'bs_move_aim_w3'`, `bs_crouch_arm_turn.lua` → `'bs_crouch_aim_turn'`, имя другого файла), поэтому бленд различают по `fileName` — стволу пути, как `preload.lua` набора |
| `type` | `BlendType` | `'1D'` → `OneD`, `'2D'` → `TwoD`, `'gesture'` → `Gesture`; прочее — ошибка |
| `loop` | `loop` | `true` / `false`; поле отсутствует — `false` (как в Lua) |
| `x_axis`, `y_axis` | `xAxis`, `yAxis` | таблицы `{name, default_value}`; `default_value` отсутствует — 0; пустое `name` — ось не используется (`y_axis` у 1D-файлов, `x_axis` у `bs_over_arm_*`); хотя бы одна ось с именем |
| элементы массива | `samples` | таблицы `{x, y, animation}`: числа конечны, `animation` — непустая строка, имя файла клипа без расширения (`AnimationClip::name`); в порядке файла; хотя бы один узел |
| `principal_motion` | `hasPrincipalMotion`, `principalMotion` | необязательная таблица: `params` — ровно один непустый строковый элемент, `fun` — функция `function (p) return TranslationMatrix(a, b, c); end`, где ровно один аргумент — формальный параметр `p`, остальные — числа (возможен унарный минус): `direction` — ось сдвига, `offset` — постоянные слагаемые; иная функция — ошибка: её смысл загрузчику неизвестен |

Свойства набора (65 файлов), на которые опирается контракт § 4.7:

- `type`: `'2D'` — 28, `'1D'` — 18, `'gesture'` — 19; `loop = true` в 29;
- оси: `direction` (градусы, −180…180) × `speed` (узлы на 0, 50, 100, 150 —
  стояние, ходьба, бег), `turn_angle`, `turn_loop` (−1…1), `vertical` ×
  `horizontal` (градусы; жесты прицела `offset_*`: по комментарию файлов
  базовая анимация — первый узел), `stand_mode`, `stand_talk`,
  `stand_arm_mode`; границы параметров записаны в `bs_params.lua` набора и
  не читаются;
- узлов в файле от 2 до 38; координаты целые, кроме углов жестов (`88.43`,
  `-45.42`); повторов координат внутри файла нет;
- `principal_motion` есть в 51 файле и всегда одинаков: `params =
  {'root_distance'}`, `fun` — `TranslationMatrix(param, 0, 0)`;
- синтаксис: строки в одинарных кавычках, комментарии `--` и `--[[ ... ]]`,
  табуляция с пробелами вперемешку, `{x =-45` без пробела, разделители `,`;
  файлы в ASCII с CRLF.

---

# 4. Классы и функции (контракты)

Объявления ниже — каркас; что реализовано — § 2.4. Листинги § 4 — дословно
из заголовков кода. Ядро — в
`plugins/animation/src/`, панель GUI (§ 4.5) — в `source/animationPanel.*`.
Единицы: метры, секунды; углы в кватернионах.

## 4.1. `animationTypes.h`

```cpp
#pragma once

// Модель данных анимации: ключи, треки, клипы (спецификация Animation v1.0 § 3).
// Только osgMath и стандартная библиотека.
//
// Клип — результат чтения файла *.anim (бинарный дамп сцены Assimp, § 3.3):
// трек повторяет канал aiNodeAnim — два независимых потока ключей одной
// кости. Ключи масштаба в модель не переносятся.
//
// Единицы: метры, секунды; ориентации — кватернионы.

#include <cstddef>
#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

namespace anim
{
    // Ключ позиции: время и смещение сустава кости от сустава родителя
    // (в системе родителя — то же, что Bone::length).
    struct PositionKey
    {
        double time = 0.0;          // с, от начала клипа
        osg::Vec3d translation{};
    };

    // Ключ поворота: время и ориентация кости относительно родителя
    // (единичный кватернион — то же, что Bone::orientation).
    struct RotationKey
    {
        double time = 0.0;          // с, от начала клипа
        osg::Quatd rotation{};
    };

    // Трек кости: два независимых потока ключей одной кости; время в каждом
    // строго возрастает, поток может быть пуст.
    struct BoneTrack
    {
        std::string boneId;                 // id кости в Skeleton::bone_names
        std::vector<PositionKey> position;  // пуст — смещение кости не анимировано
        std::vector<RotationKey> rotation;  // пуст — ориентация кости не анимирована
    };

    // Клип — одна анимация файла *.anim (§ 3.2).
    struct AnimationClip
    {
        static constexpr size_t npos = static_cast<size_t>(-1);

        std::string name;                    // имя файла без расширения
        int fps = 0;                         // частота ключей, с^-1; 0 — меньше двух ключей
        double duration = 0.0;               // с; длительность анимации файла
        std::vector<BoneTrack> tracks;       // в порядке каналов файла; только кости скелета
        unsigned int skippedChannels = 0;    // каналы файла, не попавшие в треки (не кость или повтор)
    };
} // namespace anim
```

## 4.2. `animationLoader.h`

```cpp
#pragma once

// Загрузка клипов из файлов *.anim (бинарный дамп сцены Assimp, спецификация
// Animation v1.0 § 3.3) библиотекой Assimp и сканирование каталога клипов.
// Скелет нужен для проверки id костей; валидация данных — здесь.

#include <string>
#include <vector>

#include "animationTypes.h"

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает клип из path. false — файл не прочитан или данные
    // некорректны, текст в error; clip не меняется. Проверки: одна анимация
    // в файле, частота тиков, времена и значения ключей; каналы с именами,
    // которых нет среди костей skeleton, пропускаются (§ 3.2).
    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error);

    // Полные пути файлов *.anim в каталоге dir, отсортированные по имени.
    // false — каталог не открылся, текст в error; files не меняется.
    bool scanAnimationDirectory(const std::string& dir,
                                std::vector<std::string>& files,
                                std::string& error);
} // namespace anim
```

Реализация (`plugins/animation/src/animationLoader.cpp`) — единственная
единица трансляции проекта, где подключаются заголовки Assimp
(`<assimp/Importer.hpp>`, `<assimp/scene.h>`, `<assimp/anim.h>`). Сцена Assimp
живёт только внутри вызова: `Assimp::Importer` — локальная переменная, в
`AnimationClip` копируются значения в типах osgMath и `double`.

**Чтение файла.**

```cpp
Assimp::Importer importer;                 // владеет aiScene до конца вызова
const aiScene* scene = importer.ReadFile(path, 0);
```

- `ReadFile(path, 0)` — без постобработки. Шаги `aiProcess_*` не нужны:
  `aiProcess_ConvertToLeftHanded`, `aiProcess_OptimizeGraph`,
  `aiProcess_PreTransformVertices` переписывают дерево узлов и ключи, а
  `aiProcess_ValidateDataStructure` не включается: целостность чанков
  обеспечивает сам assbin-ридер (неверный идентификатор чанка, длина или
  версия формата — ошибка чтения), содержательные проверки делает загрузчик
  (ниже).
- Расширение `.anim` библиотеке не известно, поэтому импортёр выбирается по
  сигнатуре: `Importer::ReadFile` не находит импортёра по расширению и
  перебирает все по содержимому файла, а `AssbinLoader::CanRead` сравнивает
  первые 19 байт с `ASSIMP.binary-dump.`. Явный выбор — прочитать файл в
  память и вызвать `ReadFileFromMemory(bytes, size, 0, "assbin")`; результат
  тот же.
- Ошибки чтения не бросают исключений: Assimp перехватывает их сам и
  возвращает `nullptr` с текстом `GetErrorString()`. Исключения стандартной
  библиотеки (нехватка памяти) не перехватываются, как у загрузчика скелета.
- `ScenePreprocessor` выполняется всегда, независимо от флагов постобработки
  (§ 3.3): длительность −1 заменяется длительностью по ключам, недостающий
  поток ключей канала — фиктивным ключом из матрицы узла.

**Перенос в `AnimationClip`** — по полям `aiAnimation` и его каналов
`aiNodeAnim`; клип собирается в локальный объект и перемещается в `clip`
только при успехе:

| Поле Assimp | Куда | Правило |
|---|---|---|
| `mTicksPerSecond` | пересчёт времён | конечное и > 0; время ключа — `mTime / mTicksPerSecond` |
| `mDuration` | `duration` | `mDuration / mTicksPerSecond`; конечное и >= 0 |
| `mNodeName` | `BoneTrack::boneId` | имя (`aiString::data`, `length`) ищется в `Skeleton::bone_names`; не найдено или кость уже занята другим каналом — канал пропускается, `skippedChannels` + 1 |
| `mPositionKeys` | `BoneTrack::position` | `translation(mValue.x, mValue.y, mValue.z)` |
| `mRotationKeys` | `BoneTrack::rotation` | `rotation(x, y, z, w)` — у `aiQuaternion` порядок членов `w, x, y, z`, копировать память нельзя; кватернион нормируется; знак выбирается так, чтобы скалярное произведение с предыдущим ключом было >= 0 |
| `mScalingKeys`, `mPreState`, `mPostState` | — | не читаются (§ 3.3) |

`fps` вычисляется по § 3.2 из тех же данных. Значения `ai_real` (по
умолчанию `float`) приводятся к `double` явным преобразованием.

Тексты причин (`false`, `clip` не меняется):

- `не задан путь к файлу анимации` — пустой `path`;
- `скелет не загружен` — `skeleton.bones` пуст;
- `не удалось загрузить анимацию: <path> (<текст GetErrorString()>)` —
  `ReadFile` вернул `nullptr`: файл не открылся, не assbin, чанки повреждены,
  версия формата не 1.0;
- `файл не содержит анимаций: <path>` — `scene->mNumAnimations == 0`;
- `файл содержит несколько анимаций (N), ожидается одна: <path>` —
  `scene->mNumAnimations > 1`;
- `анимация некорректна: <path> (<причина>)` — данные `mAnimations[0]`:

  | `<причина>` | Условие |
  |---|---|
  | `частота тиков некорректна` | `mTicksPerSecond` не конечное или <= 0 |
  | `длительность некорректна` | `mDuration` не конечное или < 0 (значение −1 Assimp заменяет заранее, § 3.3) |
  | `нет каналов` | `mNumChannels == 0` |
  | `канал <имя> без ключей` | в канале нет ни ключей позиции, ни ключей поворота (доходит до загрузчика, только когда узла нет в дереве сцены, § 3.3) |
  | `канал <имя>: время ключей не возрастает` | время не конечное или не больше предыдущего в любом из двух потоков |
  | `канал <имя>: нечисловое значение` | неконечные компоненты смещения; нулевая длина или неконечные компоненты кватерниона |
  | `нет каналов для костей скелета` | после пропуска чужих имён не осталось ни одного трека |

При успехе `error` очищается. Проверки каналов выполняются до пропуска
чужих имён: некорректные данные — ошибка и для служебного узла.

`scanAnimationDirectory` — `std::filesystem::directory_iterator` с
`std::error_code`: регулярные файлы с расширением `.anim` без учёта регистра,
полный путь `dir / имя`, сортировка по имени. `false` — каталог не открылся
(`не удалось открыть каталог анимаций: <dir> (<текст ошибки>)`), `files` не
меняется; при успехе `error` очищается.

## 4.3. `animationPlayer.h`

```cpp
#pragma once

// Проигрывание клипа: время, скорость, зацикливание и вычисление поз
// (спецификация Animation v1.0 § 4.3; GUI v1.0 § 11.5). Плеер не пишет
// в скелет — это делает AnimationSource (§ 4.4).
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено. Работают транспорт (клип, время, скорость, зацикливание) и
// выдача bind-позы скелета; поза по трекам клипа --- TODO.
//
// База корня (rootBase_) и bind-ориентации захватываются при построении:
// хост перезаписывает world_root_position и ориентации костей (запись позы
// Ragdoll), поэтому живое чтение skeleton_.world_root_position не годится.

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "animationTypes.h"

namespace skel { class Skeleton; class Bone; }

namespace anim
{
    // Мировая поза кости на момент времени: положение сустава, мировая
    // ориентация и локальная ориентация относительно родителя.
    struct BonePose
    {
        osg::Vec3d position;          // мировой
        osg::Quatd worldOrientation;  // мировая
        osg::Quatd localOrientation;  // относительно родителя
    };

    class AnimationPlayer
    {
    public:
        // skeleton должен жить дольше плеера (инвалидируется Skeleton::load(),
        // как SkeletonAdapter).
        explicit AnimationPlayer(const skel::Skeleton& skeleton);

        // nullptr — снять клип: время 0, playing false. При смене клипа
        // время и проигрывание сбрасываются.
        void setClip(const AnimationClip* clip);
        const AnimationClip* clip() const { return clip_; }

        void play();                          // playing = true
        void pause();                         // playing = false
        void stop();                          // pause + time = 0
        void seek(double time);               // зажим в [0, duration]
        void setSpeed(double speed);          // > 0; по умолчанию 1.0
        void setLoop(bool loop);              // по умолчанию false

        // Сдвигает время на speed * deltaTime: при loop — по кругу, иначе
        // зажим на duration (playing сохраняется). Без клипа не меняет время.
        void tick(double deltaTime);

        double time() const { return time_; }
        double duration() const { return clip_ != nullptr ? clip_->duration : 0.0; }
        bool playing() const { return playing_; }

        // Поза костей в порядке Skeleton::bones: прямая кинематика по bind-ориентациям,
        // корень --- в rootBase_. out очищается и дополняется boneCount() записями.
        // TODO(анимация): поза на момент time по трекам клипа.
        void evaluate(double time, std::vector<BonePose>& out) const;

        // Индекс корневой кости в Skeleton::bones (для записи позиции корня).
        size_t rootBoneIndex() const { return rootIndex_; }

    private:
        // Рекурсивная прямая кинематика: позиции и ориентации потомков кости index.
        void evaluateBone(const skel::Bone& bone, size_t index, std::vector<BonePose>& out) const;

        const skel::Skeleton& skeleton_;
        const AnimationClip* clip_ = nullptr;
        double time_ = 0.0;
        double speed_ = 1.0;
        bool playing_ = false;
        bool loop_ = false;

        // Захвачено при построении.
        osg::Vec3d rootBase_{};
        size_t rootIndex_ = 0;
        std::unordered_map<std::string, size_t> boneIndexById_;
        std::vector<osg::Quatd> bindOrientations_;
    };
} // namespace anim
```

Мировая ориентация кости в `evaluate`: локальная затем родительская —
`world = local * parentWorld` (запись osgMath, как в `ChainFk` и адаптере);
сустав кости — `parentJoint + parentWorld * length`.

Поза по трекам (стадия 1): кость с треком получает на момент `time` смещение и
ориентацию из ключей (§ 3.1), кость без трека — bind-позу; `rootBase_` — база
корня скелета. У `RootNode` в клипах набора канала нет, корневое движение
записано ключами позиции `typeV_Pelvis` и `typeV` (§ 3.3).

## 4.4. `animationSource.h`

```cpp
#pragma once

// Источник позы сцены (спецификация Animation v1.0 § 4.4; спецификация
// Ragdoll v1.2 § 16): владеет плеером и хранит bind-позу скелета.
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено. Работают захват bind-позы и возврат в неё (resetToBind) ---
// это часть загрузки скелета; запись поз клипов в Skeleton и отсчёты
// адаптера для readMotion() --- TODO.
//
// Время жизни: skeleton и adapter живут дольше источника и инвалидируются
// Skeleton::load(); хост пересоздаёт источник при перезагрузке скелета
// (GUI v1.0 § 11.3.2).

#include <cstddef>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "animationPlayer.h"

namespace ragdoll { class SkeletonAdapter; }
namespace skel { class Skeleton; }

namespace anim
{
    class AnimationSource
    {
    public:
        AnimationSource(skel::Skeleton& skeleton, ragdoll::SkeletonAdapter& adapter);

        AnimationSource(const AnimationSource&) = delete;
        AnimationSource& operator=(const AnimationSource&) = delete;

        AnimationPlayer& player() { return player_; }
        const AnimationPlayer& player() const { return player_; }

        // Кадр приложения: в шаблоне ничего не делает. false --- поза не изменена.
        // TODO(анимация): tick плеера, запись поз и samplePose адаптера.
        bool update(double deltaTime);

        // Принудительное применение позы на момент time (прокрутка, стоп): в шаблоне
        // ничего не делает. TODO(анимация): поза клипа на момент time.
        void applyAt(double time);

        // Bind-поза скелета: локальные ориентации и позиция корня,
        // захваченные при создании источника; плеер останавливается, отсчёты
        // адаптера сбрасываются (скачок позы не попадает в скорости).
        void resetToBind();

        const std::vector<osg::Quatd>& bindOrientations() const { return bindOrientations_; }
        const osg::Vec3d& bindRootPosition() const { return bindRoot_; }

    private:
        skel::Skeleton& skeleton_;
        ragdoll::SkeletonAdapter& adapter_;
        AnimationPlayer player_;

        std::vector<osg::Quatd> bindOrientations_;  // по порядку Skeleton::bones
        osg::Vec3d bindRoot_{};
    };
} // namespace anim
```

Bind-поза — состояние скелета сразу после загрузки файла: `resetToBind()`
записывает ориентации всех костей через `Bone::set_orientation()` и
`world_root_position`, останавливает плеер (`stop()`) и вызывает
`adapter_.invalidatePoseCache()` — скачок позы не должен попасть в скорости
`readMotion()`.

## 4.5. Панель GUI (приложение, GUI § 11.7)

```cpp
// source/animationPanel.h — вкладка приложения (шаблон).

namespace app
{
    class AnimationPanel
    {
    public:
        // dataDirectory — каталог данных приложения: список файлов скелета,
        // пока скелет не загружен; дальше — каталог текущего файла (GUI § 11.3.1).
        explicit AnimationPanel(scene::Scene& host, const std::string& dataDirectory = {});

        // Возможная привязка панели Ragdoll (профиль для кнопки «Запустить
        // Ragdoll» и снимок отладки для скорости в режиме Ragdoll, GUI § 11.6);
        // ставится при собранном плагине.
        void attachRagdollPanel(RagdollPanel& panel);

        // Фаза кадра: проверка поколения скелета (GUI § 11.3.3), тик источника
        // до физического шага (GUI § 11.7) и обновление скорости (GUI § 11.6).
        void prepare(scene::Scene& host);

        // Виджеты вкладки (GUI § 11.2–11.6).
        void drawSections(scene::Scene& host);

    private:
        void drawSkeletonSection(scene::Scene& host);   // § 11.3 — работает
        void drawClipsSection();                        // § 11.4 — заглушка
        void drawPlaybackSection(scene::Scene& host);   // § 11.5 — заглушка; «Запустить Ragdoll» работает
        void drawPoseSection(scene::Scene& host);       // § 11.6 — индикатор; скорость в режиме Ragdoll

        // Загрузка файла через хост (GUI § 11.3.2); false — текст причины в строке статуса.
        bool loadSkeletonFile(scene::Scene& host, const std::string& path);
    };
}
```

Панель получает скелет, адаптер и плагин через хост (`scene::Scene`): ссылка
на хост передаётся конструктору и хранится в панели; хост живёт дольше панели
и дольше `AnimationSource` (§ 4.4). Панель Ragdoll привязывается через
`attachRagdollPanel` при собранном плагине. Док-панель с вкладками —
`source/editorPanel.h/.cpp` (GUI § 3, § 13).

Кнопка «Загрузить скелет...» — единственная точка загрузки скелета в
приложении: `Scene::loadSkeleton(path, error)` → `anim::loadSkeleton` (§ 5.3).

## 4.6. `animationSkeleton.h`

```cpp
#pragma once

// Загрузка скелета подсистемой анимации (спецификация Animation v1.0 § 2.4,
// § 4.6). Скелет, загруженный здесь, приложение показывает на сцене
// (DrawSkeleton) и передаёт плагину Ragdoll (адаптер хоста).
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено; работают загрузка скелета и загрузчик клипов. Другого способа
// загрузить скелет в приложении нет.

#include <string>

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает скелет из COLLADA-файла (skeleton.xml) в новый пустой объект
    // skeleton. false --- файл не прочитан, его структура некорректна или
    // в скелете есть нечисловые данные: текст причины в error, skeleton
    // следует отбросить.
    bool loadSkeleton(const std::string& path, skel::Skeleton& skeleton, std::string& error);
} // namespace anim
```

Реализация (`plugins/animation/src/animationSkeleton.cpp`) — обёртка над
`skel::loadSkeletonFile()` ядра проекта (`core/skeleton.h`). Ядро:
`skel::Skeleton::load()` (разбор COLLADA — `core/skeleton.cpp`) и проверяет
результат: есть кости, положение корня и длины/ориентации всех костей конечны
(`osg::isFinite`, `osg::isValid` из `core/mathCompat.h`). Тексты причин:

- `не задан путь к файлу скелета` — пустой `path`;
- `не удалось загрузить скелет: <path> (файл не прочитан или не является
  COLLADA-сценой с костями)` — `Skeleton::load()` вернул `false`
  (объект остаётся пустым);
- `скелет некорректен: <path> (нет костей или встречаются нечисловые данные)`.

При успехе `error` очищается.

## 4.7. `animationBlend.h`

```cpp
#pragma once

// Бленд-спейс: узлы в пространстве двух параметров (спецификация Animation
// v1.0 § 3.4). Описание читается из Lua-файла каталога клипов — так записаны
// бленд-спейсы проекта LockOn (blend_space/bs_move_simple.lua и подобные).
// Здесь только чтение описания: веса узлов и позы по ним вычисляются вне этого
// заголовка (блендинг — вне объёма версии, § 7). Только osgMath и стандартная
// библиотека.
//
// Единицы — как в файле: direction, vertical, horizontal — градусы; speed —
// единицы набора (ходьба 50, бег 150); прочие оси — безразмерные индексы.

#include <string>
#include <vector>

#include <osg/Vec3d>

namespace anim
{
    // Тип бленд-спейса (поле type файла).
    enum class BlendType
    {
        OneD,       // '1D': узлы вдоль оси x
        TwoD,       // '2D': узлы в плоскости x, y
        Gesture     // 'gesture': смещения поверх базовой анимации — первый узел
    };

    // Запись типа в файле: '1D', '2D', 'gesture'.
    constexpr const char* blendTypeName(BlendType type)
    {
        return type == BlendType::OneD ? "1D" : type == BlendType::TwoD ? "2D" : "gesture";
    }

    // Ось бленд-спейса: имя параметра и значение по умолчанию. Пустое имя —
    // ось не используется (y_axis у файлов 1D и gesture с одной осью).
    struct BlendAxis
    {
        std::string name;
        double defaultValue = 0.0;
    };

    // Узел бленд-спейса: значения параметров осей и анимация — имя файла
    // *.anim без расширения, то же, что AnimationClip::name.
    struct BlendSample
    {
        double x = 0.0;
        double y = 0.0;
        std::string animation;
    };

    // Главное движение бленд-спейса (principal_motion): функция fun файла
    // возвращает матрицу сдвига на value * direction + offset, где value —
    // значение параметра params[1]. В файлах набора это
    // «function (param) return TranslationMatrix(param, 0, 0); end» — сдвиг по X.
    struct PrincipalMotion
    {
        std::string parameter;      // params[1]
        osg::Vec3d direction{};     // слагаемое сдвига, умножаемое на параметр
        osg::Vec3d offset{};        // постоянный сдвиг
    };

    // Бленд-спейс — содержимое одного Lua-файла.
    struct BlendSpace
    {
        std::string name;           // поле name файла; может не совпадать с именем файла
        std::string fileName;       // имя файла без расширения
        BlendType type = BlendType::OneD;
        bool loop = false;
        BlendAxis xAxis;
        BlendAxis yAxis;
        std::vector<BlendSample> samples;   // в порядке файла; у gesture первый — базовая анимация
        bool hasPrincipalMotion = false;
        PrincipalMotion principalMotion;

        // Число используемых осей — с непустым именем: 1 или 2.
        int axisCount() const
        {
            return (xAxis.name.empty() ? 0 : 1) + (yAxis.name.empty() ? 0 : 1);
        }
    };

    // Загружает бленд-спейс из Lua-файла path. false — файл не прочитан или
    // его содержимое некорректно, текст причины в error; blend не меняется.
    // Проверки: таблица читается, name, type, обе оси и хотя бы один узел на
    // месте, числа конечны, principal_motion (если есть) — сдвиг по одному
    // параметру. Отсутствующие loop и default_value читаются как false и 0
    // (как в Lua); неизвестные поля пропускаются.
    bool loadBlendSpace(const std::string& path, BlendSpace& blend, std::string& error);
} // namespace anim
```

Загрузка бленд-спейса из Lua-файла (спецификация § 3.4; стадия Б, § 8).
Реализация (`plugins/animation/src/animationBlend.cpp`) читает файл целиком,
разбирает Lua-таблицу внутренним читателем `luaTable.*` (подмножество языка:
конструктор таблицы, строки в одинарных и двойных кавычках с escape-последовательностями,
числа — десятичные, с показателем, шестнадцатеричные, унарный минус,
`true`/`false`/`nil`, вложенные таблицы, функции как исходный текст; номера
строк для ошибок) и переносит поля по таблице § 3.4. `blend` собирается в
локальный объект и перемещается в `blend` только при успехе.

Тексты причин (`false`, `blend` не меняется):

- `не задан путь к файлу бленд-спейса` — пустой `path`;
- `не удалось прочитать файл бленд-спейса: <path> (<причина>)` — файл не
  найден, не открылся, не прочитан;
- `бленд-спейс некорректен: <path> (<причина>)`, причина — `строка N: <текст>`:

  | `<текст>` | Условие |
  |---|---|
  | `ожидалось «имя = { ... }»`, `ожидался «=» после имени`, `ожидалась таблица «{ ... }»` | файл не начинается с присваивания таблицы |
  | `незакрытая строка`, `неожиданный конец файла: …`, `ожидался «,» или «}» после поля таблицы, получено «…»`, `ожидалось значение, получено «…»`, `поле с ключом в квадратных скобках не поддерживается`, `функция без «end»` | синтаксис таблицы |
  | `нет поля name`, `поле name: ожидалась непустая строка` | `name` |
  | `нет поля type`, `поле type: ожидалась строка '1D', '2D' или 'gesture'`, `поле type: неизвестное значение '<…>', ожидалось '1D', '2D' или 'gesture'` | `type` |
  | `поле loop: ожидалось true или false` | `loop` не логическое |
  | `нет поля x_axis` / `нет поля y_axis`, `поле <ось>: ожидалась таблица {name = ..., default_value = ...}`, `поле <ось>.name: ожидалась строка`, `поле <ось>.default_value: ожидалось число`, `нет ни одной оси с именем (x_axis и y_axis пусты)` | оси |
  | `нет узлов {x = ..., y = ..., animation = ...}`, `узел: ожидалась таблица {…}`, `узел: поле x: ожидалось число`, `узел: поле y: ожидалось число`, `узел: поле animation: ожидалась непустая строка` | узлы |
  | `поле principal_motion: ожидалась таблица {params = {...}, fun = function ... end}`, `поле principal_motion.params: ожидался один параметр {'имя'}`, `поле principal_motion.fun: ожидалась функция`, `поле principal_motion.fun: функция <имя> не поддерживается, ожидалась TranslationMatrix`, `поле principal_motion.fun: ожидалось «function (param) return TranslationMatrix(...) end»`, `поле principal_motion.fun: аргумент N TranslationMatrix: ожидался <p> или число`, `поле principal_motion.fun: параметр <p> должен входить в сдвиг ровно один раз` | главное движение |

При успехе `error` очищается.

---

# 5. Взаимодействие с подсистемой Ragdoll

## 5.1. Анимация → Ragdoll

Кнопка «Запустить Ragdoll» (GUI § 11.5): `player.pause()` →
`manager.create(profile, adapter)` → `manager.activate(handle, nullptr)`.
Тела создаются по текущей позе скелета; скорости — из двух последних отсчётов
`readMotion()` (спецификация Ragdoll § 10.2, § 16.2). В шаблоне источник не
отдаёт отсчётов (§ 2.4), поэтому `readMotion()` их не имеет и скорости
считаются нулевыми (контракт `readMotion`).

Если для скелета уже есть экземпляр, `create()` возвращает недействительный
handle (спецификация Ragdoll § 6.2: один скелет — один экземпляр), и строка
статуса получает текст `lastError()`.

## 5.2. Ragdoll → анимация

Кнопка «Переход в анимацию» (GUI § 7.2 Ragdoll-вкладки): позы активных тел
из свежего снимка `collectDebugData()` записываются в скелет
(`SkeletonAdapter::writePose()`; профиль — экземпляра), экземпляры удаляются.
Скелет остаётся в финальной позе физики; кнопка «Bind pose» (§ 4.4) возвращает
его в позу загруженного файла. Выравнивание времени плеера по позе физики
в шаблоне не возникает — вне объёма (§ 7).

## 5.3. Загрузка и замена скелета

Скелет в приложение загружает оператор, через `anim::loadSkeleton` этой
подсистемы (§ 4.6): автоматической загрузки при старте и аргумента командной
строки больше нет —
сцена приложения пуста, пока оператор не нажмёт «Загрузить скелет...»
(GUI § 11.3). Разбор файла и проверку выполняет ядро проекта
(`skel::loadSkeletonFile`), поэтому загрузка не зависит от подсистемы анимации:
без неё секция «Скелет» появляется на вкладке Ragdoll.

`Skeleton::load()` инвалидирует адаптеры и экземпляры Ragdoll (спецификация
Ragdoll § 5.3, § 8.4). Замену выполняет хост — `Scene::loadSkeleton(path, error)`
(интерфейс и порядок операций — GUI v1.0 § 11.3.2, реализация — спецификация
Ragdoll § 5.4): `anim::loadSkeleton` в отдельный объект (при ошибке старый
скелет, адаптер и источник сохраняются, текст причины — в `error`), затем
`destroyAllFor()` для старого адаптера, подмена в порядке источник → адаптер →
скелет (каждый прежний объект уничтожается, пока скелет, на который он
ссылается, ещё существует), инкремент `skeletonGeneration()`. Панель
приводит состояние к новому скелету по изменению поколения (GUI § 11.3.3);
ядро и панель не хранят ссылок на скелет дольше источника.

## 5.4. Взаимоисключение управления

Пока есть экземпляр в состоянии `Active`, `AnimationSource::update()` не
вызывается (кнопки проигрывания выключены — GUI § 11.5): поза принадлежит
Ragdoll (спецификация Ragdoll § 16.4). Решение принимает панель, не ядро:
`update()` пишет позу, когда это будет реализовано наполнением.

---

# 6. Критерии приёмки

1. Заголовки `animationTypes.h`, `animationSkeleton.h`, `animationLoader.h`,
   `animationPlayer.h`, `animationSource.h` компилируются самостоятельно
   (только osgMath и стандартная библиотека) и при `SCENE3D_BUILD_ANIMATION=OFF`
   не подключаются.
2. `anim::loadSkeleton`: `skeleton.xml` загружается (75 костей, дерево и карта
   имён согласованы, данные конечны); минимальный COLLADA-документ с двумя
   узлами загружается; пустой путь, отсутствующий файл, чужой XML и матрица с
   неполным числом значений отклоняются с текстом причины; повторная загрузка
   в тот же объект заменяет скелет.
3. `loadAnimationClip` (критерии сняты с файлов набора § 3.3; путь к
   эталонному клипу — второй аргумент `animation_tests`; пропавший файл
   аргумента фиксирует тест `TestInputs.FilesFromArgumentsExist`, п. 10):
   - `Stand_Idle_Short.anim` каталога данных со скелетом `skeleton.xml`:
     `name` «Stand_Idle_Short», `fps` 30, `duration` 1.3 с, 74 трека (нет только
     `RootNode`), `skippedChannels` 0; в каждом треке 40 ключей позиции и 40
     ключей поворота, времена 0…1.3 с с шагом 1/30 с; первый ключ позиции
     `typeV_Pelvis` — (0.002465, 0.922058, 0.000222) с точностью 1e-6 (стоячее
     положение сустава); все кватернионы единичные с точностью 1e-9; порядок
     треков — порядок каналов файла (по алфавиту);
   - синтетический файл с двумя чужими каналами (`__conn_hand_L`, `NotABone`)
     между каналами костей — треки только костей, в порядке каналов файла,
     `skippedChannels` 2; синтетический файл с двумя ключами — `duration` 1/30 с,
     `fps` 30, с одним ключом — `fps` 0; каналы с интервалом 1.25 тика при 30
     тиках/с — `fps` 24;
   - алфавитный порядок каналов в файле не влияет на результат: трек
     находится по `boneId` независимо от его позиции в `tracks`;
   - пустой путь, пустой скелет, отсутствующий файл, не-assbin-файл
     (`skeleton.xml`), файл без анимаций и файл с некорректными данными
     (синтетические assbin-файлы, собранные тестом — `tests/assbinWriter.h`:
     `mTicksPerSecond` 0, не возрастающее время ключа, кватернион нулевой
     длины; также несколько анимаций, повреждённые чанки, некорректная
     длительность, нет каналов, канал без ключей, нечисловое смещение, нет
     каналов костей) отклоняются с текстами § 4.2; `clip` не меняется;
   - `Assimp::Importer().IsExtensionSupported("assbin")` — `true`: импортёр
     assbin собран (§ 2.1).
4. `scanAnimationDirectory`: в каталоге с `a.anim`, `b.ANIM`, `c.xml` и
   подкаталогом — два полных пути (`a.anim`, `b.ANIM`), по имени;
   отсутствующий каталог — `false` с текстом, `files` не меняется.
5. `AnimationPlayer`: без клипа время не меняется; транспорт с клипом — `tick`
   идёт со скоростью проигрывания, без loop зажимается на duration, при loop
   идёт по кругу; `seek` зажимает в диапазон; `stop` обнуляет время;
   `evaluate` без треков даёт bind-позу — прямую кинематику по дереву.
6. `AnimationSource`: bind-поза захвачена при создании; `update` и `applyAt`
   ничего не пишут; `resetToBind` восстанавливает ориентации и корень,
   останавливает плеер и сбрасывает отсчёты адаптера.
7. Юнит-тесты `animation_tests` (CTest) покрывают пункты 2–6 и 9 — реализованы
   `testAnimationSkeleton.cpp`, `testAnimationTemplate.cpp` (пункты 2, 5, 6),
   `testAnimationLoader.cpp` (пункты 3–4: реальные клипы каталога
   `animations/` и синтетические assbin-файлы), `testAnimationBlend.cpp`
   (пункт 9), `testMain.cpp` (пункт 10); каталог —
   `plugins/animation/tests/`.
8. GUI-тесты `gui_tests` (CTest) покрывают поведение хоста (§ 5.3) и вкладки
   (GUI v1.0 § 11.3, § 11.6) — реализованы: `tests/gui/`.
9. `loadBlendSpace` (стадия Б; путь к `bs_move_simple.lua` — третий аргумент
   `animation_tests`):
   - `bs_move_simple.lua` каталога данных читается: `fileName` — ствол пути,
     `name`, `type`, `loop`, оси, узлы и главное движение — как в файле; узлы
     с конечными координатами и непустыми именами анимаций;
   - каждый узел — существующий рядом файл `*.anim`, читаемый
     `loadAnimationClip` (при наличии клипов в каталоге);
   - синтетические файлы: 2D с главным движением, 1D без него, gesture с двумя
     осями и нецелыми углами; синтаксис Lua — BOM, разделители `;`, двойные
     кавычки и escape-последовательности, показатель, шестнадцатеричные числа,
     длинный комментарий, повторное поле (последнее), лишние поля,
     отсутствующие `loop` и `default_value`; варианты `TranslationMatrix` —
     ось сдвига, постоянные слагаемые, унарный минус, любое имя формального
     параметра;
   - отклоняются с текстами § 4.7, `blend` не меняется: пустой путь,
     отсутствующий файл, каталог вместо файла, синтаксические ошибки (с номером
     строки), отсутствующие и некорректные поля, неподдерживаемое
     `principal_motion` (иная функция, тело сложнее `return`, параметр не
     входит в сдвиг или входит дважды, `params` не один параметр).
10. Файлы, переданные `animation_tests` аргументами (CTest), проверяются на
    месте (`TestInputs.FilesFromArgumentsExist`): исчезнувший эталонный файл —
    ошибка набора тестов, а не пропущенные тесты. Запуск без аргументов —
    с путями по умолчанию (`../animations/...`), без этой проверки.

---

# 7. Вне объёма версии 1.0

- Наполнение шаблона: поза по трекам, запись поз и отсчёты адаптера, GUI
  секций «Анимации» и «Проигрывание» (§ 2.4) — стадии 1–4 (§ 8).
- Формат клипов: несколько анимаций в одном файле, ключи масштаба, состояния
  `aiAnimBehaviour` вне диапазона ключей, интерполяция кроме линейной и slerp,
  файлы с `compressed` (конвертер их не создаёт; shortened-файлы Assimp не
  читает), скелет и bind-поза из файла анимации.
- Блендинг и аддитивные анимации, маски костей; вычисление весов и позы по
  узлам бленд-спейса (чтение его описания — § 3.4, § 4.7), интерпретатор
  Lua и выполнение кода файла.
- IK, ретаргетинг на другой скелет, редактор ключевых кадров.
- Выравнивание времени плеера по позе Ragdoll после передачи управления
  (§ 5.2), сжатие клипов, загрузка по сети.
- Автоматическая запись позы в клип (захват с скелета).

---

# 8. Стадии реализации

| Стадия | Содержание | Критерии | Состояние |
|---|---|---|---|
| 0 | Каркас заголовков и целей CMake (`animation_core`, опция сборки) | § 6, п. 1 | выполнено |
| Т | Загрузка скелета (`anim::loadSkeleton`), показ на сцене, секция «Скелет» вкладки, bind-поза | § 6, пп. 2, 6; GUI § 11.3, § 11.8 | выполнено (шаблон) |
| А | Загрузчик клипов на Assimp: зависимость в CMake (§ 2.1), `animationTypes.h` (§ 4.1), `loadAnimationClip`, `scanAnimationDirectory` (§ 4.2), `testAnimationLoader.cpp` | § 6, пп. 1, 3–4, 7 | выполнено (v6.0.6; эталонный клип — `animations/Stand_Idle_Short.anim`) |
| Б | Загрузчик бленд-спейсов из `*.lua`: `animationBlend.h` (§ 4.7), `loadBlendSpace`, внутренний читатель Lua-таблиц `luaTable.*`, `testAnimationBlend.cpp` | § 6, пп. 9–10 | выполнено (без интерпретатора Lua; смешивание узлов — вне объёма) |
| 1 | Поза плеера по трекам: ключи позиции и поворота каждой кости (§ 3.1) | § 6, п. 5 (заменяется критериями наполнения) | отложено — следующая; заглушка с TODO |
| 2 | Запись поз `AnimationSource` и интеграция с хостом | § 6, п. 6 (то же) | отложено: каркас |
| 3 | Панель GUI: секции «Анимации», «Проигрывание» | GUI § 11.8 | отложено: заглушки |
| 4 | Вектор скорости в режиме анимации; `linearVelocities` в `RagdollDebugData` | GUI § 11.6, § 11.8 | отложено; скорость в режиме Ragdoll — конечная разность снимков |

---

# 9. Перечень изменений

| Версия | Изменения |
|---|---|
| 0.1 | Каркас: модель данных, формат файла, объявления классов и функций, связи с Ragdoll и GUI (GUI v1.0 § 11) |
| 0.1, после реализации | Стадии 0–4 выполнены: `animation_core` собран, `Scene::loadSkeleton/skeletonGeneration/animationSource`, вкладка Animation и док `EditorPanel`; уточнены база корня плеера (захват при построении), `resetToBind()`, порядок `loadSkeleton` (сначала загрузка, потом инвалидация) и PRIVATE include ragdoll-заголовков в `animation_core` |
| 1.0 | Релиз: стадии 0–4 реализованы — `animation_core` (загрузчик, плеер, источник), интеграция с хостом (`Scene::loadSkeleton/skeletonGeneration/animationSource`), вкладка Animation и док `EditorPanel`; юнит-тесты `animation_tests` (§ 6, пп. 2–5) и GUI-тесты `gui_tests`; объявления § 4 приведены в соответствие с кодом; исправлены: `scanAnimationDirectory` не изменяет `files` при ошибке (§ 4.2), сборка мировой ориентации в `AnimationPlayer::evaluate` — локальная затем родительская (запись osgMath, как в `ChainFk`); переименование из v0.1 |
| 1.0, согласование редакций | Правки по сверке со спецификацией Ragdoll v1.2, GUI v1.0 и кодом: таблица § 8 приведена к четырём колонкам, ссылки на пункты § 6 записаны как «§ 6, п. N»; каталог клипов — `animations/` (§ 1.3); зависимость от `SCENE3D_BUILD_RAGDOLL` и условие сборки `gui_tests` (§ 2); листинги § 4.1–4.4 — дословно из заголовков кода; уточнены срок жизни (§ 1.2), ссылка на инвалидацию (§ 5.3), отказ `create()` для второго экземпляра (§ 5.1) и формулировки § 4.5 |
| 1.0, шаблон | Подсистема переведена в шаблон: наполнение не определено, реализованы `anim::loadSkeleton` (новый § 4.6, заголовок `animationSkeleton.h`) и показ скелета на сцене; загрузчик клипов, поза по трекам и запись поз — заглушки с TODO (новый § 2.4); загрузка скелета по умолчанию (`../skeleton.xml`) и из `argv[1]` удалена — сцена на старте пуста, скелет загружается в редакторе (§ 5.3); демо-клип `animations/walk_demo.xml` и тесты загрузчика/плеера/источника по клипам удалены, добавлены `testAnimationSkeleton.cpp` и `testAnimationTemplate.cpp`; листинги § 4 приведены к коду; переписаны § 1, § 3, § 6, § 7, § 8 |
| 1.0, загрузка через Assimp | Загрузка клипов спроектирована: файлы `*.anim` — бинарный дамп сцены Assimp (новый § 3.3: заголовок, чанки, используемые данные, свойства набора из 913 файлов); XML-формат клипов и его правила валидации удалены; модель клипа приведена к структуре `aiNodeAnim` (§ 3.1–3.2, § 4.1: у каждой кости потоки позиции и поворота вместо единственного трека корня; `fps` — частота ключей, `skippedChannels`); Assimp — закрытая зависимость `animation_core` (новый § 2.1: FetchContent, опции сборки, `assimp::assimp`); контракт `loadAnimationClip`/`scanAnimationDirectory` (§ 4.2: чтение без постобработки, выбор импортёра по сигнатуре, пересчёт тиков в секунды, пропуск каналов служебных узлов, нормирование и выравнивание знаков кватернионов, тексты причин); критерии § 6 пп. 3–4, 7 и стадия А (§ 8); статус § 2.4; уточнены § 1.1–1.3, § 2, § 4.3, § 7 |
| 1.0, стадия А | Загрузчик клипов реализован: Assimp v6.0.6 через FetchContent (только импортёр assbin, без экспорта, статическая библиотека), `animationTypes.h` — модель § 3, `animationLoader.cpp` — `loadAnimationClip` и `scanAnimationDirectory` по § 4.2; тесты `testAnimationLoader.cpp` (24 теста: три реальных клипа `animations/` — `Crouch_Idle`, `Crouch_Turning_Aim_L_15`, `Javelin_Aim_Point_Center` — и синтетические assbin-файлы `tests/assbinWriter.h`), второй аргумент `animation_tests`; в § 3.3 и § 4.2 записано поведение `ScenePreprocessor` (длительность −1 вычисляется по ключам, недостающий поток ключей канала заменяется фиктивным ключом); статус § 2.4, § 8; листинги § 4.1, § 4.2, § 4.6 — дословно из заголовков |
| 1.0, стадия Б | Загрузчик бленд-спейсов реализован: `anim::loadBlendSpace` читает Lua-файлы `blend_space/*.lua` набора LockOn (новый § 3.4: формат, поля, свойства набора из 65 файлов — типы `1D`/`2D`/`gesture`, оси, `principal_motion`; новый § 4.7 `animationBlend.h`: модель `BlendSpace`, тексты причин); без интерпретатора Lua — внутренний читатель `luaTable.*`; модель хранит и `name`, и `fileName` (в наборе имена файлов и поля `name` расходятся в 11 файлах); `fun` распознаётся как `TranslationMatrix` с одним параметром; тесты `testAnimationBlend.cpp` (13 тестов: реальный `animations/bs_move_simple.lua` с проверкой его клипов и синтетические файлы), третий аргумент `animation_tests`; добавлен тест `TestInputs.FilesFromArgumentsExist` — переданные аргументами файлы проверяются на месте; критерии § 6 пп. 9–10; статус § 2.4, стадия Б в § 8 |
| 1.0, каталог анимации | `animations/` — каталог данных анимации (решение заказчика): в нём `skeleton.xml`, клипы `*.anim` и бленд-спейсы `*.lua`; пути всех целей CTest — `animations/skeleton.xml` (§ 2); эталонный клип тестов — `animations/Stand_Idle_Short.anim` (§ 6, п. 3: 1.3 с, 74 трека по 40 ключей; критерии с `Crouch_Idle` и двух клипов набора сняты — их нет в каталоге); список скелетов вкладки Animation до первой загрузки — `animations/` (`AnimationPanel(scene::Scene&, animationDirectory)`, `source/dataDirectories.h`), профиль Ragdoll остаётся в `plugins/ragdoll/profiles/`; критерий § 6, п. 10 |
