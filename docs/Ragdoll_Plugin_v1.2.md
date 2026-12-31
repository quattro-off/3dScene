# Техническая спецификация
# Ragdoll Plugin v1.2

**Проект:** 3dScene  
**Подсистема:** Ragdoll Physics  
**Язык:** C++23  
**Графический API приложения:** OpenGL 3.3 Core  
**Вычисления физики:** CPU  
**Физический движок:** Jolt Physics v5.7.0 (режим двойной точности, собирается как часть проекта)  
**Статус:** Архитектурная спецификация  
**Документ-пара:** Техническое задание «Ragdoll System» v0.3 (Ragdoll_TZ_v0.3.md)  
**Связанные документы:** Спецификация интерфейса «Ragdoll GUI» v1.0 (Ragdoll_GUI_Spec_v1.0.md), спецификация «Animation Plugin» v1.0 (Animation_Plugin_v1.0.md) — источник позы скелета

Спецификация определяет архитектуру, интерфейсы и детали реализации.
Функциональные требования и критерии приёмки определены в ТЗ-паре и
обязательны для настоящей спецификации. Система настроена на целевую
модель персонажа typeV; конечное состояние экземпляра Ragdoll ---
`Stable`; пробуждение (`Wake`) не предусмотрено.

Версия 1.2 приводит спецификацию в соответствие с фактическим
состоянием проекта 3dScene (§ 2.4) и с интерфейсом Jolt Physics v5.7.0.
Перечень изменений --- в конце документа (§ 28); правки редакции 1.2, внесённые при согласовании документов и кода, --- в § 29.

---

# 1. Назначение

## 1.1. Цель разработки

Разработать независимую подключаемую подсистему Ragdoll для проекта 3dScene.

Подсистема должна обеспечивать физически корректное поведение целевой модели персонажа typeV на основе существующей иерархии Skeleton, поддерживать множество одновременно активных физических моделей и интегрироваться со сценой через формализованный интерфейс.

Ragdoll должен быть реализован как самостоятельный программный модуль, не зависящий от графического API и внутренней реализации рендерера.

Поддержка моделей персонажей, отличных от typeV, не входит в объём первой версии (см. ТЗ § 11).

## 1.2. Основные задачи

1. Создание и управление физическими моделями Ragdoll.
2. Преобразование позы скелета в физическое состояние.
3. Передача управления скелетом от источника позы физике.
4. Расчёт динамики физических тел средствами движка Jolt Physics.
5. Обработка соединений и ограничений суставов.
6. Обнаружение и разрешение столкновений.
7. Поддержка множества одновременно существующих Ragdoll.
8. Управление состояниями Active и Stable (стабилизация и остановка динамического расчёта).
9. Передача рассчитанной позы обратно в Skeleton.
10. Предоставление интерфейса отладочной визуализации.

## 1.3. Принципиальное архитектурное решение

Ragdoll реализуется как подключаемый модуль сцены.

На первом этапе используется статическое подключение через CMake.

Архитектура должна допускать последующий переход к динамической загрузке библиотеки без изменения физического ядра и алгоритмов преобразования поз.

---

# 2. Исходная программная среда

Разработка осуществляется с учётом существующей архитектуры проекта 3dScene.

| Компонент | Технология |
|---|---|
| Язык | C++23 |
| Оконная система | SDL3 3.4.22 |
| Графический API | OpenGL 3.3 Core |
| Загрузка OpenGL | glad |
| GUI | Dear ImGui |
| Математика | osgMath (`osg::Vec3d`, `osg::Quatd`, `osg::Matrixd`) |
| XML | tinyxml2 |
| Физический движок | Jolt Physics v5.7.0 |
| Сборка | CMake (генератор Visual Studio 18 2026, x64) |
| Тестирование | Google Test |

Jolt Physics собирается как часть проекта в режиме двойной точности. Режим включается параметром сборки `DOUBLE_PRECISION` (§ 20); макрос препроцессора `JPH_DOUBLE_PRECISION` при этом добавляет сам Jolt. Параметры сборки Jolt задаются в CMake-конфигурации проекта до подключения Jolt.

## 2.1. Существующие компоненты

Подсистема должна интегрироваться с существующими классами:

- `skel::Skeleton`;
- `skel::Bone`;
- `skel::ChainFk`.

Их фактические свойства, на которые опирается настоящая спецификация:

- `Skeleton` владеет деревом костей (`Skeleton::skeleton`), вектором указателей на кости (`Skeleton::bones`), таблицей имён (`bone_names`) и цепочками от каждой кости к корню (`chains`). Мировая позиция корня --- открытое поле `world_root_position`; мирового поворота корня у класса нет.
- `Skeleton` нельзя ни копировать, ни перемещать. Повторный вызов `Skeleton::load()` пересоздаёт дерево, и прежние указатели на кости становятся недействительными.
- `Bone` хранит смещение сустава от сустава родителя (`length`) и ориентацию относительно родителя (`orientation`); запись --- только через `set_length()` и `set_orientation()`.
- `ChainFk` --- заголовочный класс. Его экземпляры создаются по месту (в том числе внутри закрытого `Skeleton::getWorldPos()`); самому `Skeleton` он не принадлежит. Постоянного кэша мировых преобразований в `Skeleton` нет: кэш есть только у конкретного экземпляра `ChainFk` и сбрасывается его методами `reset()` и `invalidate()`.
- Отрисовка (`drawSkeleton.h`) каждый кадр обходит дерево костей и вычисляет прямую кинематику заново.

Запрещается создавать альтернативную копию системы Skeleton только ради Ragdoll.

Физическая подсистема должна использовать адаптер для чтения и записи поз существующего скелета. Внутренняя структура `Skeleton` и дерева `Bone` не меняется.

## 2.2. Сохранение существующей математики

Соглашения osgMath подтверждены тестами проекта (`tests/testMath.cpp`):

- точка преобразуется умножением на матрицу справа: `v * M`; трансляция хранится в последней строке матрицы;
- произведение `a * b` означает «сначала a, потом b» и для матриц, и для кватернионов: `(a * b) * v == b * (a * v)`;
- `q * v` --- обычный активный поворот вектора единичным кватернионом; компоненты кватерниона хранятся в порядке (x, y, z, w);
- система координат правая, Y --- вверх; в bind pose персонаж обращён к +X, его левая сторона --- −Z.

Правила переноса в Jolt Physics (столбцовые векторы, произведение кватернионов в порядке Гамильтона: `a * b` --- «сначала b, потом a»):

| Величина | osgMath | Jolt Physics |
|---|---|---|
| Ориентация | `osg::Quatd` | `JPH::Quat` --- те же компоненты (x, y, z, w) |
| Композиция поворотов | `a * b` | `b * a` |
| Матрица поворота | строки --- образы осей | транспонированная матрица: столбцы --- образы осей |
| Однородная матрица | `osg::Matrixd`, трансляция в последней строке | `JPH::RMat44`, трансляция в четвёртом столбце; равна транспонированной `Matrixd` |
| Вектор (скорость, сила, угловая скорость) | `osg::Vec3d` | `JPH::DVec3` или `JPH::Vec3` --- те же компоненты |
| Тензор инерции | симметричная матрица | та же матрица |

Нельзя предполагать, что порядок умножения преобразований в osgMath совпадает с порядком, используемым во внутренних типах Jolt Physics.

Все преобразования между типами osgMath и Jolt Physics выполняются только математическим адаптером `physics/joltMath.h` (функции `toJolt` и `fromJolt`). В остальном коде плагина типы Jolt не используются.

## 2.3. Единицы измерения

Единая система физических единиц (см. также ТЗ § 14):

- расстояние — метры;
- масса — килограммы;
- время — секунды;
- скорость — м/с;
- ускорение — м/с²;
- угловая скорость — рад/с;
- инерция — кг·м².

Координаты `skeleton.xml` считаются фактическими координатами в метрах.

Метаданные COLLADA, включая `<unit meter="...">`, игнорируются. В файле `skeleton.xml` тег `<unit>` объявляет сантиметры (`meter="0.01"`), тогда как измерение bind pose даёт метры: сустав таза --- на высоте 0,915 м, верхняя точка головы --- 1,734 м, бедро --- 0,439 м. Метаданным доверять нельзя.

Масштабирование координат по COLLADA unit запрещено. Загрузчик профиля проверяет правдоподобие размеров скелета (рост от 1 до 2,5 м) и отклоняет профиль при нарушении.

## 2.4. Что есть в проекте и чего в нём нет

Спецификация опирается только на перечисленное ниже.

В проекте есть:

- загрузка скелета typeV из `skeleton.xml` (75 суставов) и прямая кинематика (`core/skeleton.h`, `core/chainPosition.h`);
- окно SDL3, орбитальная камера, рендерер `glscene::Renderer` (сетка, линии, сферы, цилиндры, подписи) и отрисовка скелета;
- библиотека `scene3d_core` (скелет и tinyxml2 из `core/`, без GUI) и цель `scene3d_tests`;
- хост сцены `scene::Scene` (`source/scene/Scene.*`): владеет скелетами и плагином, стадия `update(deltaTime)` в главном цикле (§ 5.4, этап 0).
- подсистема анимации --- шаблон (спецификация `Animation_Plugin_v1.0.md`, § 2.4): наполнение не определено. Реализованы загрузка скелета (`anim::loadSkeleton` --- обёртка над `skel::loadSkeletonFile` ядра проекта) и bind-поза и возврат в неё (`AnimationSource::resetToBind`); запись поз по клипу и отсчёты позы адаптеру (`samplePose()`, § 8.2) --- заглушки. Скелет в приложении не загружается автоматически: на старте сцена пуста, скелет стоит в bind pose либо в позе, которую записал Ragdoll;
- док-панель редактора с вкладками Animation и Ragdoll (спецификация `Ragdoll_GUI_Spec_v1.0.md`): `source/editorPanel.*`, `source/animationPanel.*`, `source/ragdollPanel.*` и отладочная отрисовка `source/ragdollDebugDraw.h`.

В первой версии не появляется:

- **собственной анимации внутри плагина.** Плагин не проигрывает и не создаёт анимации: источником позы служит приложение --- в проекте это подсистема анимации (шаблон, см. выше) либо внешний код, меняющий ориентации костей напрямую. Плагин читает позу и отсчёты через адаптер; скорости сегментов источник позы передаёт явно (`RagdollInitialMotion`), либо они вычисляются по отсчётам позы (§ 8.2, § 10.2);
- **мешей и данных геометрии.** Статическое окружение задаётся примитивами: плоскость, коробка, сфера, капсула. `MeshShape` в первой версии не используется;
- **данных для калибровки коллайдеров по мешу.** Размеры коллайдеров выводятся из bind pose и антропометрических коэффициентов (приложение A).

---

# 3. Архитектура подсистемы

## 3.1. Общая схема

Архитектура разделяется на следующие уровни:

1. Scene Application (хост сцены, § 5.4).
2. Scene Integration Interface (`IRagdollPlugin`, `IRagdollScene`).
3. Ragdoll Plugin.
4. Ragdoll Core (интеграционный слой поверх Jolt).
5. Skeleton Adapter.
6. Existing Skeleton System.

Интеграционный слой не должен зависеть от SDL3, OpenGL, ImGui и оконной системы.

## 3.2. Логическая схема

```text
Scene Application (хост сцены)
       |
       |  initialize, update(deltaTime), shutdown
       v
Ragdoll Plugin
       |
       v
Ragdoll Manager ----------------------------+
       |                                   |
       | create, activate, destroy          | SkeletonAdapter
       v                                   v
Ragdoll Instances                    Skeleton Adapter
       |                                   |
       |  активация: поза и скорости       v
       |<------------------------------ Skeleton Mapping
       v
Jolt Physics Backend
       |
       +----------------------+
       |                      |
       v                      v
Jolt PhysicsSystem      Stabilization Manager
 (bodies, joints,
  collision)
       |
       v
Physics Results
       |
       v
Pose Converter (Ragdoll -> Skeleton)
       |
       v
Skeleton Adapter
       |
       v
Skeleton  -->  Scene Renderer
```

## 3.3. Разделение ответственности

### Scene Application

Отвечает за:

- создание сцены;
- управление объектами;
- передачу шага кадра в `IRagdollPlugin::update(deltaTime)`;
- управление жизненным циклом плагинов;
- вызов обновления подсистем;
- передачу данных окружения (статическая геометрия --- через менеджер, § 6.2).

### Ragdoll Plugin

Отвечает за:

- регистрацию в сцене;
- создание RagdollManager;
- инициализацию физических ресурсов;
- подключение интерфейсов;
- завершение работы подсистемы.

### Ragdoll Core

Отвечает за интеграцию с Jolt Physics, управление физическими телами и преобразование поз.

Не имеет доступа к OpenGL, SDL3 и ImGui.

### Skeleton Adapter

Отвечает за связь физической подсистемы с существующей системой скелета.

### Debug Renderer

Отвечает за отображение физических тел, суставов, коллайдеров и контактных точек.

Не является частью физического ядра.

---

# 4. Структура каталогов

Целевая структура. Файлы скелета лежат в `core/`; имена новых файлов --- в стиле проекта (`skeleton.h`, `glScene.h`, `testMath.cpp`).

```text
3dScene/
│
├── source/
│   ├── scene3d.cpp              — main(): хост сцены, плагин, цикл приложения
│   ├── glScene.h
│   ├── sceneRender.h            — добавлена стадия update(deltaTime)
│   ├── drawSkeleton.h
│   ├── ragdollDebugDraw.h       — Debug Renderer приложения (через glScene.h)
│   ├── ragdollPanel.h / ragdollPanel.cpp     — панель вкладки Ragdoll (спецификация GUI v1.0)
│   ├── animationPanel.h / animationPanel.cpp — вкладка Animation (спецификация GUI v1.0 § 11)
│   ├── editorPanel.h / editorPanel.cpp       — док-панель редактора с вкладками
│   └── scene/
│       ├── Scene.h              — хост сцены: скелеты, статика, владение плагином
│       └── Scene.cpp            — реализует IRagdollScene
│
├── core/                        — скелет и его математика (цель scene3d_core)
│   ├── skeleton.h / skeleton.cpp
│   ├── bone.h
│   ├── chainPosition.h
│   ├── mathCompat.h
│   └── tinyxml2.h / tinyxml2.cpp
│
├── plugins/
│   ├── ragdoll/
│       ├── include/
│       │   └── ragdoll/
│       │       ├── iRagdollPlugin.h
│       │       ├── iRagdollScene.h
│       │       ├── ragdollManager.h
│       │       ├── ragdollInstance.h
│       │       ├── ragdollProfile.h
│       │       ├── skeletonAdapter.h
│       │       ├── skeletonMapping.h
│       │       ├── poseConverter.h
│       │       └── ragdollTypes.h
│       │
│       ├── src/
│       │   ├── ragdollPlugin.cpp        — цель ragdoll_plugin
│       │   │
│       │   ├── ragdollManager.cpp       — цель ragdoll_core
│       │   ├── ragdollInstance.cpp
│       │   ├── skeletonAdapter.cpp
│       │   ├── skeletonMapping.cpp
│       │   ├── poseConverter.cpp
│       │   │
│       │   ├── physics/
│       │   │   ├── joltMath.h               — математический адаптер osgMath <-> Jolt
│       │   │   ├── joltMath.cpp
│       │   │   ├── joltPhysicsBackend.h     — внутренний заголовок; типы JPH — только во внутренних заголовках и в *.cpp
│       │   │   ├── joltPhysicsBackend.cpp
│       │   │   ├── joltWorldBuilder.cpp
│       │   │   ├── joltConstraintFactory.cpp
│       │   │   └── stabilizationManager.cpp
│       │   │
│       │   └── configuration/
│       │       └── ragdollProfileLoader.cpp
│       │
│       ├── profiles/
│       │   └── typeV_human.xml
│       │
│       └── tests/                    — цель ragdoll_tests (112 тестов); testLoad.cpp и processMemory.cpp — цель ragdoll_load_tests
│           ├── testMain.cpp
│           ├── testUtils.h
│           ├── testRagdoll.cpp
│           ├── testRagdollManager.cpp
│           ├── testPoseConverter.cpp
│           ├── testProfileLoader.cpp
│           ├── testSkeletonMapping.cpp
│           ├── testSkeletonAdapter.cpp
│           ├── testPhysicsBackend.cpp
│           ├── testConstraintFactory.cpp    — функциональные тесты суставов и состояний ТЗ (§ 21.3)
│           ├── testLoad.cpp                 — нагрузочные тесты 1…500 экземпляров (§ 21.4)
│           └── processMemory.cpp            — потребление памяти процесса (Windows)
│   └── animation/               — подсистема анимации, цель animation_core (структура — Animation_Plugin_v1.0.md, § 2)
│
├── tests/                           — существующая цель scene3d_tests
│   └── gui/                         — цель gui_tests (панели редактора; собирается при обеих подсистемах)
└── CMakeLists.txt
```

Не все файлы должны создаваться одновременно.

Пространство имён плагина --- `ragdoll`. В открытых заголовках (`include/ragdoll`) используются типы osgMath и контейнеры стандартной библиотеки; типы Jolt Physics в них не появляются.

---

# 5. Интерфейсы подключения к сцене

## 5.1. IRagdollPlugin

Главный интерфейс плагина.

```cpp
namespace ragdoll
{
    class IRagdollPlugin
    {
    public:
        virtual ~IRagdollPlugin() = default;

        // Вызывается один раз после создания; повторный вызов без shutdown() запрещён.
        // false --- инициализация не удалась.
        virtual bool initialize(IRagdollScene& scene) = 0;

        // Шаг кадра приложения в секундах. Внутри --- аккумулятор времени,
        // фиксированные шаги физики, стабилизация и запись поз.
        virtual void update(double deltaTime) = 0;

        // Останавливает физику, уничтожает все экземпляры и статические тела.
        virtual void shutdown() = 0;

        virtual RagdollManager& manager() = 0;
    };

    // Единственная точка входа плагина при статическом подключении.
    IRagdollPlugin* createRagdollPlugin();
    void destroyRagdollPlugin(IRagdollPlugin* plugin);
}
```

Плагин должен иметь строго определённые стадии:

- создание;
- инициализация;
- активная работа;
- остановка;
- освобождение ресурсов.

Повторная инициализация уже работающего экземпляра без предварительного завершения запрещена.

`update()` вызывается только хостом сцены (§ 5.4) и только между `initialize()` и `shutdown()`.

## 5.2. IRagdollScene

Интерфейс доступа плагина к данным сцены. Реализуется хостом сцены (§ 5.4).

```cpp
namespace ragdoll
{
    class IRagdollScene
    {
    public:
        virtual ~IRagdollScene() = default;

        // Число скелетов, которыми владеет сцена.
        virtual size_t skeletonCount() const = 0;

        // Адаптер скелета по индексу; nullptr --- индекс вне диапазона.
        virtual SkeletonAdapter* skeletonAdapter(size_t index) = 0;
    };
}
```

Адаптер есть у каждого скелета: экземпляр Ragdoll создаётся для одного скелета (§ 6.2).

Плагин не должен получать прямой доступ к внутренним контейнерам сцены.

Статическая геометрия передаётся в обратном направлении: приложение регистрирует её в менеджере плагина (§ 6.2). Сетка пола в `sceneRender.h` --- только изображение; для физики пол регистрируется отдельной плоскостью.

## 5.3. Правила взаимодействия

1. Сцена владеет плагином.
2. Плагин владеет RagdollManager.
3. Manager владеет экземплярами RagdollInstance.
4. Instance использует профиль, но не владеет им.
5. Skeleton Adapter не владеет Skeleton.
6. Физические тела принадлежат соответствующему Instance (создаются и уничтожаются через JoltPhysicsBackend по его команде).
7. Физическая система Jolt принадлежит JoltPhysicsBackend.
8. Адаптер и скелет существуют дольше всех экземпляров, связанных с ними. Перед удалением или повторной загрузкой скелета приложение вызывает `RagdollManager::destroyAllFor(adapter)`.
9. Хост вызывает `shutdown()` плагина до уничтожения скелетов.

Все ссылки на объекты сцены должны иметь явно определённый срок жизни.

## 5.4. Хост сцены (этап 0)

До этапа 0 в проекте не было класса сцены и стадии обновления в цикле приложения. Для работы плагина добавлен минимальный хост.

`source/scene/Scene.h` --- хост сцены (`scene::Scene`), реализует `IRagdollScene`:

- владеет скелетами; на старте скелета нет (загрузка по умолчанию `../skeleton.xml` и аргумент командной строки отменены). `loadSkeleton(path, error)` заменяет скелет и не зависит от подсистемы анимации: плагин Ragdoll работает при наличии скелета, анимация необязательна. Скелет загружает ядро проекта (`skel::loadSkeletonFile`, `core/skeleton.h`) в отдельный объект (при ошибке сцена остаётся прежней), затем хост вызывает `destroyAllFor()` для старого адаптера (§ 5.3, § 8.4) и подменяет источник позы, адаптер и скелет в этом порядке --- каждый прежний объект уничтожается, пока скелет, на который он ссылается, ещё существует; `skeletonGeneration()` растёт при каждой успешной загрузке (0 --- скелет не загружен; порядок операций --- спецификация GUI v1.0, § 11.3.2). Метода `addSkeleton` больше нет; скелеты живут до разрушения хоста;
- владеет плагином: создаёт (`createRagdollPlugin()`), инициализирует (`initialize(*this)`), обновляет (`update(deltaTime)` вызывает `plugin.update(deltaTime)`), останавливает (`shutdown()`) до уничтожения скелетов;
- регистрирует статическое окружение плагина через менеджер (§ 6.2);
- `update(deltaTime)` --- единственная точка, из которой вызывается физика. Вне её позы скелетов меняет только источник позы.
- при собранной подсистеме анимации создаёт для скелета `anim::AnimationSource` (доступ --- `animationSource()`) --- источник позы по умолчанию; тик источника выполняется в фазе панели GUI, до `update(deltaTime)` (спецификация GUI v1.0, § 11.7). Пока подсистема анимации --- шаблон, источник хранит bind-позу и тик ничего не пишет.

Цикл приложения (`sceneRender.h`) получает стадию обновления:

```text
PollEvents -> BeginFrame -> панель ImGui -> update(deltaTime) -> камера -> RenderScene -> Present
```

Шаг кадра измеряется монотонным таймером SDL и передаётся как `deltaTime` (секунды, `double`). Существующие перегрузки `RunSceneDemo` сохраняются; обновление добавляется новой перегрузкой с `updateCallback(deltaTime)`. Пока окно свёрнуто, кадры не считаются и физика не обновляется.

---

# 6. RagdollManager

## 6.1. Назначение

RagdollManager управляет всеми экземплярами Ragdoll в рамках одной сцены.

Основные обязанности:

- создание экземпляров;
- удаление экземпляров;
- хранение экземпляров;
- обновление физических состояний;
- применение внешних сил и импульсов;
- передача данных Skeleton Adapter;
- регистрация статического окружения;
- сбор статистики.

## 6.2. Интерфейс

Типы `RagdollHandle`, `RagdollBodyId`, `StaticBodyHandle`, `RagdollInitialMotion`, `RagdollStatistics` определены в `ragdollTypes.h` (§ 6.4).

```cpp
namespace ragdoll
{
    class JoltPhysicsBackend;

    class RagdollManager
    {
    public:
        RagdollManager();
        ~RagdollManager();

        RagdollManager(const RagdollManager&) = delete;
        RagdollManager& operator=(const RagdollManager&) = delete;

        // Экземпляр в состоянии Inactive для скелета адаптера. Профиль проверяется
        // на соответствие скелету; при ошибке --- недействительный handle и текст в lastError().
        // Один скелет --- один экземпляр (§ 16.4): пока экземпляр не уничтожен, создать
        // для того же адаптера другой нельзя.
        RagdollHandle create(const RagdollProfile& profile, SkeletonAdapter& skeleton);

        // Помечает экземпляр PendingRemoval и освобождает его тела.
        // Вызов изнутри update() завершается в конце этого update().
        void destroy(RagdollHandle handle);

        // Уничтожает все экземпляры, связанные с адаптером.
        void destroyAllFor(SkeletonAdapter& skeleton);

        // nullptr --- недействительный или устаревший handle.
        RagdollInstance* get(RagdollHandle handle);

        // Физика: аккумулятор времени, фиксированные шаги, стабилизация, запись поз
        // (§ 14.1, § 14.2). Шаг и подшаги --- из профиля первого активного экземпляра:
        // физический шаг один для всей сцены. Отрицательное или нечисловое deltaTime
        // приравнивается к нулю; за кадр выполняется не более maxStepsPerFrame шагов.
        void update(double deltaTime);

        // Inactive -> Active. Тела создаются по текущей позе скелета.
        // motion == nullptr --- скорости берутся у адаптера (readMotion), а при их
        // отсутствии считаются нулевыми. false --- экземпляр не в состоянии Inactive.
        bool activate(RagdollHandle handle, const RagdollInitialMotion* motion = nullptr);

        // Внешние воздействия: только для Active, иначе false. body --- индекс тела в профиле.
        // Сила и момент действуют один шаг физики; импульс меняет скорость сразу.
        bool applyForce(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force);
        bool applyForceAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force,
                          const osg::Vec3d& worldPoint);
        bool applyTorque(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& torque);
        bool applyImpulse(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse);
        bool applyImpulseAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse,
                            const osg::Vec3d& worldPoint);
        bool applyAngularImpulse(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse);

        // Статическое окружение, общее для всех экземпляров.
        // rotation --- ориентация фигуры; ось капсулы --- локальная ось Y.
        StaticBodyHandle addStaticPlane(const osg::Vec3d& normal, const osg::Vec3d& point);
        StaticBodyHandle addStaticBox(const osg::Vec3d& center, const osg::Quatd& rotation,
                                      const osg::Vec3d& halfExtents);
        StaticBodyHandle addStaticSphere(const osg::Vec3d& center, double radius);
        StaticBodyHandle addStaticCapsule(const osg::Vec3d& center, const osg::Quatd& rotation,
                                          double halfHeight, double radius);
        void removeStaticBody(StaticBodyHandle handle);

        size_t inactiveCount() const;
        size_t activeCount() const;
        size_t stableCount() const;
        const RagdollStatistics& statistics() const;
        const std::string& lastError() const;

        // Снимок состояния для отладочной визуализации (§ 17).
        void collectDebugData(RagdollDebugData& data) const;

        // Уничтожает все экземпляры и статические тела; вызывается при shutdown()
        // плагина, пока скелеты сцены ещё существуют.
        void clear();
    };
}
```

`RagdollHandle` должен быть устойчивым идентификатором экземпляра. Не следует использовать индекс элемента динамического массива как постоянный идентификатор.

Рекомендуется handle с индексом и поколением, чтобы исключить обращение к уже удалённому экземпляру.

Физический мир один на менеджер, и параметры мира из профилей (§ 11.2) общие для всех экземпляров: гравитация берётся из профиля первого созданного экземпляра, шаг, число подшагов и предел шагов за кадр --- из профиля первого активного экземпляра кадра. Проектная конфигурация --- один профиль на сцену (`typeV_human.xml`), поэтому расхождение параметров возможно только при смешении профилей.

Для одного скелета (адаптера) создаётся не более одного экземпляра: пока экземпляр адаптера не уничтожен, `create()` для того же адаптера возвращает недействительный handle и текст в `lastError()`. Причина --- взаимоисключение управления (§ 16.4): позу одного `Skeleton` пишет либо источник позы, либо ровно один экземпляр Ragdoll. Множество экземпляров (§ 6.3) означает множество скелетов.

`applyForce`, `applyForceAt`, `applyTorque`, `applyImpulse`, `applyImpulseAt` и `applyAngularImpulse` применимы только к экземплярам в состоянии `Active` (см. ТЗ § 6.1). Вызовы для экземпляров в других состояниях игнорируются и возвращают `false`: повторная активация не предусмотрена.

Стабилизированный экземпляр (`Stable`) остаётся для активных экземпляров твёрдым неподвижным препятствием: тела разных экземпляров сталкиваются средствами движка (§ 13.5).

## 6.3. Масштабирование

Manager должен поддерживать множество экземпляров с общей конфигурацией профилей (см. ТЗ § 12, критерий 14) --- по одному экземпляру на скелет (§ 6.2).

Целевые тестовые значения:

- 1;
- 10;
- 50;
- 100;
- 250;
- 500 экземпляров.

Эти значения являются нагрузочными сценариями. Предварительная цель по времени шага физики --- в § 22; она уточняется по первым измерениям.

## 6.4. Вспомогательные типы

`ragdollTypes.h`:

```cpp
namespace ragdoll
{
    // Устойчивый идентификатор: индекс слота и поколение.
    struct RagdollHandle
    {
        uint32_t index = 0xFFFFFFFFu;
        uint32_t generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static RagdollHandle invalid() { return {}; }

        bool operator==(const RagdollHandle&) const = default;
    };

    // Индекс тела в профиле (0..15).
    using RagdollBodyId = uint8_t;

    // Состояние экземпляра (§ 7.2).
    enum class InstanceState : uint8_t
    {
        Inactive,
        Active,
        Stable,
        PendingRemoval
    };

    struct StaticBodyHandle
    {
        uint32_t index = 0xFFFFFFFFu;
        uint32_t generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static StaticBodyHandle invalid() { return {}; }

        bool operator==(const StaticBodyHandle&) const = default;
    };

    // Мировое преобразование: положение и ориентация.
    struct BodyTransform
    {
        osg::Vec3d position;
        osg::Quatd orientation;
    };

    // Скорости по телам профиля: linear --- центров масс (м/с), angular --- мировые (рад/с).
    struct RagdollInitialMotion
    {
        std::vector<osg::Vec3d> linear;
        std::vector<osg::Vec3d> angular;
    };

    using SkeletonPose = std::vector<BodyTransform>;     // мировые преобразования тел
    using SkeletonMotion = RagdollInitialMotion;

    struct RagdollStatistics
    {
        size_t stepCount = 0;             // шаги физики
        double lastStepSeconds = 0.0;     // время последнего шага физики
        size_t stableForcedCount = 0;     // принудительные переходы в Stable
        size_t contactAdded = 0;          // события контактов за последний шаг
        size_t contactRemoved = 0;
    };

    // Снимок состояния для Debug Renderer (§ 17).
    struct DebugBody
    {
        RagdollHandle instance;
        RagdollBodyId body = 0;
        InstanceState state = InstanceState::Inactive;
        BodyTransform transform;            // текущее, не интерполированное
    };

    struct RagdollDebugData
    {
        std::vector<DebugBody> bodies;
        std::vector<BodyTransform> joints;  // суставные точки и оси ограничений
        std::vector<osg::Vec3d> contactPoints;
        std::vector<osg::Vec3d> contactNormals;
    };
}
```

---

# 7. RagdollInstance

## 7.1. Назначение

RagdollInstance представляет одну физическую модель персонажа.

Хранит:

- физические тела;
- суставные ограничения;
- преобразования тел на предыдущем и текущем шагах физики (для интерполяции);
- контактные данные;
- состояние экземпляра;
- ссылки на профиль и Skeleton Adapter.

## 7.2. Состояния

Поддерживаются:

- `Inactive`;
- `Active`;
- `Stable`;
- `PendingRemoval`.

`Inactive` означает, что экземпляр создан и профиль проверен на соответствие скелету, но физика ещё не включена. Физических тел в этом состоянии нет.

`Active` означает выполнение физической симуляции. Тела и ограничения создаются при `activate()`.

`Stable` означает конечное состояние (см. ТЗ § 2.3): динамический расчёт прекращён, тела переведены в неподвижные (§ 15.3), итоговая поза записана в Skeleton и далее не изменяется. Скелет остаётся неподвижным до удаления экземпляра.

`PendingRemoval` означает подготовку к безопасному удалению: экземпляр помечен вызовом `destroy()`, его тела уже освобождены, исключение из массива выполняется в конце текущего `update()`.

Переходы:

- `Inactive` → `Active` --- `activate()`;
- `Active` → `Stable` --- по критериям стабилизации или принудительно (§ 15);
- любое состояние → `PendingRemoval` --- `destroy()`;
- `PendingRemoval` → удалён --- конец `update()`.

Переход `Stable` → `Active` не предусмотрен в первой версии. Повторный `activate()` для экземпляра не в состоянии `Inactive` возвращает `false`.

## 7.3. Владение данными

Instance владеет динамическим состоянием физических тел.

Профиль является общим ресурсом и может использоваться несколькими экземплярами.

Модификация общего профиля во время симуляции должна выполняться контролируемо: изменение конфигурации не должно неожиданно менять уже существующие экземпляры.

---

# 8. SkeletonAdapter

## 8.1. Назначение

SkeletonAdapter является единственной точкой взаимодействия Ragdoll с существующим Skeleton.

Он должен обеспечивать:

- фиксацию bind pose в момент создания;
- чтение текущей позы (мировые преобразования тел);
- отсчёты позы и вычисление скоростей по ним;
- запись рассчитанной позы;
- доступ к костям: число костей, индекс по идентификатору, мировые преобразования в текущей позе и в bind pose;
- привязку к профилю (`setProfile`) с проверкой соответствия SkeletonMapping скелету; до привязки `readPose()`, `readMotion()` и `writePose()` с телами профиля не работают.

Адаптер создаётся для одного `skel::Skeleton` сразу после его загрузки и не владеет им.

## 8.2. Основные операции

```cpp
namespace skel
{
    class Skeleton;
}

namespace ragdoll
{
    struct RagdollProfile;

    class SkeletonAdapter
    {
    public:
        virtual ~SkeletonAdapter() = default;

        // Скелет, к которому привязан адаптер.
        virtual const skel::Skeleton& skeleton() const = 0;

        // --- Доступ к костям (профиль не нужен) -----------------------------------
        // Индекс кости --- её индекс в Skeleton::bones.

        // Число костей скелета.
        virtual size_t boneCount() const = 0;

        // Мировое преобразование кости в текущей позе: положение --- её сустав,
        // ориентация --- мировая ориентация. false --- индекс вне диапазона.
        virtual bool boneTransform(uint32_t boneIndex, BodyTransform& transform) const = 0;

        // То же в bind pose --- позе скелета в момент создания адаптера (§ 8.1).
        virtual bool bindBoneTransform(uint32_t boneIndex, BodyTransform& transform) const = 0;

        // Индекс кости по её идентификатору; SkeletonMapping::noBone --- кости нет.
        virtual uint32_t boneIndex(const char* id) const = 0;

        // --- Тела профиля ----------------------------------------------------------
        // Связывает адаптер с телами профиля: строит SkeletonMapping (§ 9), после чего
        // readPose(), readMotion() и writePose() работают с телами профиля.
        // false --- профиль не соответствует скелету, текст --- в error; привязка не меняется.
        virtual bool setProfile(const RagdollProfile& profile, std::string& error) = 0;

        // Мировые преобразования тел (§ 10.4) в текущей позе: положение --- сустав
        // управляющей кости, ориентация --- рамка тела. Пусто, пока профиль не привязан.
        virtual SkeletonPose readPose() const = 0;

        // Источник позы вызывает после каждого изменения позы скелета.
        // time --- монотонное время источника, секунды. Хранятся два последних отсчёта;
        // отсчёт с временем не больше предыдущего игнорируется.
        virtual void samplePose(double time) = 0;

        // Скорости тел по двум последним отсчётам (§ 10.2): линейные --- центров масс,
        // угловые --- мировые. false --- профиля нет, отсчётов меньше двух или интервал
        // между ними нулевой; motion не меняется.
        virtual bool readMotion(SkeletonMotion& motion) const = 0;

        // Записывает позу тел в Skeleton (§ 10.3, § 10.5). Число преобразований должно
        // совпадать с числом тел профиля, иначе запись не выполняется.
        virtual void writePose(const SkeletonPose& pose) = 0;

        // Сбрасывает собственный кэш адаптера --- отсчёты позы. Мировые преобразования
        // костей адаптер перевычисляет при каждом чтении, поэтому другой кэш не нужен.
        virtual void invalidatePoseCache() = 0;
    };

    // Адаптер над прямой кинематикой проекта (skel::ChainFk) для загруженного скелета.
    std::unique_ptr<SkeletonAdapter> createSkeletonAdapter(skel::Skeleton& skeleton);
}
```

Типы `SkeletonPose` и `SkeletonMotion` определены в `ragdollTypes.h` через osgMath.

## 8.3. Ограничения

Ragdoll Core не должен:

- самостоятельно изменять дерево Bone;
- создавать дополнительные кости в Skeleton;
- менять порядок костей;
- менять поля `length` костей.

Запись позы выполняется только через `Bone::set_orientation()` управляющих костей и корневой кости и через поле `Skeleton::world_root_position` (§ 10.5).

После записи физической позы (`writePose()`) адаптер сбрасывает отсчёты позы: отсчёты, сделанные источником позы до активации, не должны попасть в скорости следующего экземпляра. То же делает менеджер при удалении экземпляра.

Постоянного кэша `ChainFk` внутри `Skeleton` в проекте нет (§ 2.1); адаптер тоже не хранит мировых преобразований --- он вычисляет их заново при каждом чтении по формулам прямой кинематики (`ChainFk`). Поэтому `invalidatePoseCache()` относится только к отсчётам позы самого адаптера.

## 8.4. Срок жизни

Адаптер держит указатель на `Skeleton`. `Skeleton` нельзя копировать и перемещать, а повторный `load()` делает прежние указатели на кости недействительными, поэтому:

- адаптер привязывается к скелету на всё время жизни скелета;
- перед повторной загрузкой или удалением скелета приложение уничтожает связанные экземпляры (`destroyAllFor`) и создаёт адаптер заново.

---

# 9. SkeletonMapping

## 9.1. Назначение

SkeletonMapping связывает кости существующего персонажа с физическими телами Ragdoll.

Настоящая версия настроена только на модель typeV (см. ТЗ § 1, § 12). Таблицы ниже являются эталонными для профиля `typeV_human.xml`.

Для текущего `skeleton.xml` используется модель из 75 костей и 16 физических тел. Ещё два узла файла, `__conn_hand_L` и `__conn_hand_R`, не имеют тип `JOINT` и загрузчиком пропускаются.

Понятия:

- **управляющая кость** --- кость, чьё мировое преобразование задаёт преобразование тела;
- **жёстко привязанные кости** --- остальные кости тела: их локальные преобразования остаются такими, как в bind pose, и Ragdoll их не меняет.

## 9.2. Физические тела

| ID | Физическое тело | Управляющая кость | Жёстко привязанные кости |
|---:|---|---|---|
| 0 | Pelvis | typeV_Pelvis | RootNode, typeV |
| 1 | LowerSpine | typeV_Spine | — |
| 2 | Chest | typeV_Spine1 | typeV_Spine2, typeV_Neck, typeV_L_Clavicle, typeV_R_Clavicle |
| 3 | Head | typeV_Head | typeV_HeadNub |
| 4 | UpperArm_L | typeV_L_UpperArm | typeV_LUpArmTwist, typeV_LUpArmTwist1 |
| 5 | Forearm_L | typeV_L_Forearm | typeV_L_ForeTwist, typeV_L_ForeTwist1 |
| 6 | Hand_L | typeV_L_Hand | 20 костей пальцев: typeV_L_Finger{0..4}, typeV_L_Finger{0..4}1, typeV_L_Finger{0..4}2, typeV_L_Finger{0..4}Nub |
| 7 | UpperArm_R | typeV_R_UpperArm | typeV_RUpArmTwist, typeV_RUpArmTwist1 |
| 8 | Forearm_R | typeV_R_Forearm | typeV_R_ForeTwist, typeV_R_ForeTwist1 |
| 9 | Hand_R | typeV_R_Hand | 20 костей пальцев: typeV_R_Finger{0..4}, typeV_R_Finger{0..4}1, typeV_R_Finger{0..4}2, typeV_R_Finger{0..4}Nub |
| 10 | Thigh_L | typeV_L_Thigh | — |
| 11 | Calf_L | typeV_L_Calf | — |
| 12 | Foot_L | typeV_L_Foot | typeV_L_Toe0, typeV_L_Toe0Nub |
| 13 | Thigh_R | typeV_R_Thigh | — |
| 14 | Calf_R | typeV_R_Calf | — |
| 15 | Foot_R | typeV_R_Foot | typeV_R_Toe0, typeV_R_Toe0Nub |

Всего 75 костей: 16 управляющих и 59 жёстко привязанных.

## 9.3. Соединения

Предусматривается 15 суставных соединений. Суставная точка каждого соединения --- сустав управляющей кости дочернего тела.

| № | Родительское тело | Дочернее тело | Суставная точка | Тип (ТЗ § 4.2) |
|---:|---|---|---|---|
| 1 | Pelvis | LowerSpine | typeV_Spine | Ограниченное 3D-вращение |
| 2 | LowerSpine | Chest | typeV_Spine1 | Ограниченное 3D-вращение |
| 3 | Chest | Head | typeV_Head | Ограниченное 3D-вращение |
| 4 | Chest | UpperArm_L | typeV_L_UpperArm | Swing-Twist |
| 5 | UpperArm_L | Forearm_L | typeV_L_Forearm | Hinge |
| 6 | Forearm_L | Hand_L | typeV_L_Hand | Ограниченное 3D-вращение |
| 7 | Chest | UpperArm_R | typeV_R_UpperArm | Swing-Twist |
| 8 | UpperArm_R | Forearm_R | typeV_R_Forearm | Hinge |
| 9 | Forearm_R | Hand_R | typeV_R_Hand | Ограниченное 3D-вращение |
| 10 | Pelvis | Thigh_L | typeV_L_Thigh | Ограниченное 3D-вращение (пределы отведения зеркальны) |
| 11 | Thigh_L | Calf_L | typeV_L_Calf | Hinge |
| 12 | Calf_L | Foot_L | typeV_L_Foot | Ограниченное 3D-вращение |
| 13 | Pelvis | Thigh_R | typeV_R_Thigh | Ограниченное 3D-вращение (пределы отведения зеркальны) |
| 14 | Thigh_R | Calf_R | typeV_R_Calf | Hinge |
| 15 | Calf_R | Foot_R | typeV_R_Foot | Ограниченное 3D-вращение |

Ключицы жёстко связаны с Chest, поэтому вращение плеча целиком приходится на локальную ориентацию `typeV_L_UpperArm` / `typeV_R_UpperArm`. Кость Neck жёстко связана с Chest, поэтому голова вращается в суставе `typeV_Head`.

Точные локальные координаты суставных точек вычисляются из bind pose и проверяются тестами.

## 9.4. Вспомогательные кости

Вспомогательные кости не должны автоматически превращаться в отдельные физические тела.

К ним относятся:

- корневые узлы RootNode и typeV;
- ключицы;
- twist-кости;
- пальцы;
- пальцы ног;
- концевые узлы (`*Nub`).

При записи физической позы их локальные преобразования не изменяются: они остаются такими, как в bind pose, и следуют за управляющей костью своего тела. Единственное исключение --- ориентация `RootNode`: через неё записывается мировой поворот таза (§ 10.5). Полный перечень --- в таблице § 9.2.

---

# 10. PoseConverter

## 10.1. Назначение

PoseConverter выполняет преобразование:

- Skeleton Pose → Ragdoll State;
- Ragdoll State → Skeleton Pose.

## 10.2. Источник позы → Ragdoll

При активации физики:

1. Считывается текущая мировая поза Skeleton (`SkeletonAdapter::readPose()`).
2. По SkeletonMapping вычисляются преобразования физических тел (§ 10.4).
3. Определяются скорости тел: сначала заданные явно (`RagdollInitialMotion`), затем вычисленные адаптером (`readMotion()`); если их нет --- нулевые.
4. Создаются физические тела и ограничения; тела получают начальные скорости.
5. Приложение отключает источник позы: скелет более не меняется извне.

Переход не должен сопровождаться скачком позы или скорости.

Линейная скорость тела --- скорость его центра масс. При вычислении по отсчётам позы (ТЗ § 5.2):

`v_i = ( c_i(t) - c_i(t - dt) ) / dt`

где `c_i(t)` --- мировое положение центра масс тела в отсчёте позы. Центр масс вычисляется по преобразованию тела и смещению центра масс из профиля.

Угловая скорость (ТЗ § 5.3). Относительный поворот, переводящий прежнюю ориентацию тела в текущую, в записи osgMath:

`q = inverse( q_i(t - dt) ) * q_i(t)`

Его ось `n` и угол `theta` дают

`omega_i = n * theta / dt`

в мировых координатах. Угол берётся от 0 до 180°; если поворот между двумя отсчётами больше 180°, результат не определён, и такие отсчёты считаются некорректными.

## 10.3. Ragdoll → Skeleton

После физического шага:

1. Получаются преобразования тел на предыдущем и текущем шагах физики.
2. Для отображения преобразования интерполируются (§ 10.6).
3. Вычисляются мировые преобразования управляющих костей: `T_world_bone = T_world_body * inverse(T_bone_body)`.
4. Вычисляются локальные ориентации управляющих костей относительно мировых ориентаций их костей-родителей.
5. Мировой поворот таза записывается в корневую кость, `world_root_position` пересчитывается (§ 10.5).
6. Жёстко привязанные кости не изменяются.
7. Результат записывается через SkeletonAdapter.
8. Адаптер сбрасывает свой кэш.

После перехода экземпляра в `Stable` итоговая поза записывается однократно, без интерполяции; последующие шаги записи для этого экземпляра не выполняются (см. § 15.3).

## 10.4. Геометрические преобразования

Для суставной точки:

`p_local_joint = inverse(T_world_body) * p_world_joint`

Для тела относительно управляющей кости:

`T_world_body = T_world_bone * T_bone_body`

Это математическая запись в абстрактной системе преобразований. При реализации порядок операций адаптируется к соглашениям osgMath (§ 2.2).

**Рамка тела.** `T_bone_body` --- фиксированное преобразование от системы координат управляющей кости к системе координат тела. Оно вычисляется при загрузке профиля по bind pose и хранится в профиле. Начало рамки тела --- сустав управляющей кости.

| Рамка (`frame` в профиле) | Оси | Применение |
|---|---|---|
| `segment` (по умолчанию) | Y --- вдоль сегмента, от сустава к дистальному суставу (`tip`); Z --- ось сгибания (§ 10.7); X = Y × Z | капсулы и сферы конечностей и головы |
| `bindWorld` | оси bind pose: X --- вперёд, Y --- вверх, Z --- вправо | коробки: таз, нижняя часть позвоночника, грудь, стопы |

Для костей, направленных вдоль своей оси X (позвоночник, руки и ноги, кроме кисти и стопы --- приложение A.1), рамка `segment` --- это поворот на −90° вокруг оси Z кости: Y тела = X кости, X тела = −Y кости, Z тела = Z кости. У остальных костей рамка строится прямо по определению из таблицы.

Центр масс тела определяет движок по коллайдеру: для капсулы, вытянутой вдоль сегмента, он находится в середине сегмента. Смещение коллайдера в профиле задаётся в рамке тела.

Скорости задаются в центре масс: `v_com = v_joint + omega x (c - p)`, где `c` --- центр масс, `p` --- сустав.

## 10.5. Запись позы в Skeleton

У `Skeleton` нет мировой ориентации корня, а смещение корневой кости в прямой кинематике прибавляется без поворота (`core/chainPosition.h`). Поэтому:

- мировой поворот таза задаётся через ориентацию корневой кости `RootNode` (`Bone::set_orientation()`): `q_RootNode = inverse(q_bind_pelvis) * q_world_pelvis`, где `q_world_pelvis` --- мировая ориентация таза, полученная от физического тела, а `q_bind_pelvis` --- мировая ориентация `typeV_Pelvis` в bind pose (равна её локальной ориентации, так как `RootNode` и `typeV` в bind pose единичны); ориентации `typeV` и `typeV_Pelvis` остаются из bind pose;
- `Skeleton::world_root_position` равен мировому суставу таза минус смещение от корня до таза, вычисленное прямой кинематикой (`ChainFk`) при ориентации корня `q_RootNode`: смещение складывается из смещения корневой кости (оно прибавляется без поворота) и смещений `typeV` и `typeV_Pelvis`, повёрнутых мировыми ориентациями их родителей. Так как смещение `RootNode` нулевое, а ориентация `typeV` единична, это `q_RootNode`, применённый к сумме смещений bind pose костей `typeV` и `typeV_Pelvis`.

В bind pose ориентация `RootNode` единична, её смещение нулевое. После активации `world_root_position` --- точка, связанная с тазом; она не обязана лежать на полу.

Локальная ориентация управляющей кости в записи osgMath:

`q_local = inverse(q_world_parent) * q_world_bone`

где `q_world_parent` --- мировая ориентация кости-родителя в дереве `Skeleton` (для `typeV_Spine1` это `typeV_Spine`, для `typeV_L_UpperArm` --- `typeV_L_Clavicle`).

## 10.6. Интерполяция для отображения

Экземпляр хранит преобразования тел на предыдущем (`t0`) и текущем (`t1`) шагах физики. В кадре приложения после `update()` отображаемая поза --- интерполяция:

`alpha = accumulator / fixedTimestep`

положение интерполируется линейно, ориентация --- сферически (`slerp`).

Интерполированная поза записывается только в Skeleton; физическое состояние остаётся на `t1`.

При активации `t0 = t1` (начальное состояние). При переходе в `Stable` в Skeleton записывается состояние `t1` без интерполяции: расхождение с предыдущим кадром не превышает перемещения за один шаг при скоростях ниже порога стабилизации.

## 10.7. Анатомические оси сустава

Угловые пределы отсчитываются от bind pose и задаются в анатомических осях. Оси вычисляются по bind pose:

- `s` --- единичный вектор вдоль дочернего сегмента: от его сустава к дистальному суставу (`tip`);
- `f` --- ось «вперёд» персонажа в bind pose (в профиле: `forward`), `up` --- ось «вверх»; ось «влево» `l = up x f`;
- **сгибание (flexion)** --- поворот вокруг `s x f`: при положительном угле дистальный конец сегмента уходит вперёд;
- **отведение (lateral)** --- поворот вокруг `s x l`: при положительном угле дистальный конец сегмента уходит влево;
- **скручивание (twist)** --- поворот вокруг `s` по правилу правой руки.

Для типа `sixDof` задаются пределы по всем трём осям. Для типа `swingTwist` --- половина угла конуса качания вокруг любого направления, перпендикулярного `s`, и пределы скручивания.

Для типа `hinge` задаётся направление сгибания (`bend`) и пределы поворота вокруг одной оси. Ось строится по направлению **родительского** сегмента `s_p`: `bend="forward"` --- ось `s_p x f` (при положительном угле дистальный конец дочернего сегмента уходит вперёд), `bend="backward"` --- ось `f x s_p` (уходит назад).

Обозначения осей проверяются функциональными тестами (§ 21.3): например, сгибание локтя переводит кисть к плечу, сгибание колена --- пятку к ягодице.

---

# 11. RagdollProfile

## 11.1. Назначение

RagdollProfile содержит конфигурацию физической модели.

Профиль является отдельным ресурсом, независимым от текущего состояния физической симуляции.

В первой версии используется единственный профиль: `typeV_human.xml`.

Профиль загружается против скелета в bind pose: из bind pose берутся суставные точки, длины сегментов и рамки тел (§ 10.4). Поэтому профиль и адаптер создаются для только что загруженного скелета.

## 11.2. Состав профиля

Блок параметров мира (`<world>`):

- общая масса персонажа (контрольная сумма масс сегментов);
- вектор гравитации;
- фиксированный шаг симуляции (начальное значение 1/60 секунды);
- количество подшагов;
- максимальное число шагов физики за кадр;
- пороги стабилизации (линейная скорость, угловая скорость, перемещение, изменение ориентации);
- время подтверждения стабилизации;
- предельное время активного состояния и нижняя граница объёма сцены (принудительная стабилизация);
- ограничение отношения масс соединённых сегментов.

Для каждого физического тела определяются:

- идентификатор;
- управляющая кость (`driver`);
- дистальный сустав сегмента (`tip`);
- масса;
- рамка тела (`frame`), по умолчанию `segment`;
- форма коллайдера, размеры и смещение коллайдера в рамке тела;
- тензор инерции (необязательное переопределение);
- коэффициент трения;
- коэффициент восстановления;
- параметры демпфирования (линейное и угловое);
- максимальные линейная и угловая скорости.

Для каждого соединения:

- ID родительского тела;
- ID дочернего тела;
- тип ограничения;
- угловые пределы от bind pose (§ 10.7);
- параметры решателя Jolt для данного ограничения.

Для self-collision определяется список пар тел, столкновения между которыми отключены (`disableCollision`).

## 11.3. Источник и проверка параметров

Параметры физических тел формируются на основе bind pose скелета и антропометрических коэффициентов. Меша в проекте нет, поэтому калибровка по мешу не применяется.

Запрещается выдавать предварительные оценки массы, размеров или инерции за измеренные значения.

До калибровки на целевой модели параметры имеют статус provisional: атрибут `status="provisional"` в корневом элементе профиля. Предварительные значения и их источник --- в приложении A.

При загрузке профиль проверяется. При нарушении профиль отклоняется:

- сумма масс тел равна `totalMass` (допуск 0,1 %);
- все `driver` и `tip` существуют в скелете; соединения образуют дерево из 16 тел и 15 соединений;
- рост скелета от 1 до 2,5 м (§ 2.3);
- массы положительны; инерция, вычисленная движком по коллайдеру, положительна;
- пределы каждого шарнира содержат нуль (§ 12.3).

Если отношение масс непосредственно соединённых тел превышает `maxMassRatio` (по умолчанию 10 : 1), загрузчик по умолчанию повышает массу более лёгкого тела до `heavy / maxMassRatio` и сообщает о коррекции; суммарная масса после коррекции приводится в отчёте загрузки. Проверка суммы из этого раздела выполняется до коррекции. Ту же задачу для собственных ragdoll-моделей решает `JPH::RagdollSettings::Stabilize()`. Коррекция отключается атрибутом `massStabilization enabled="false"`.

## 11.4. Формат хранения

Основной формат профиля --- XML.

Профиль должен содержать версию формата для обеспечения совместимости.

Углы в профиле --- градусы, размеры --- метры, массы --- килограммы.

Пример структуры (значения предварительные, приложение A):

```xml
<ragdollProfile version="2" status="provisional" totalMass="80">

    <skeleton source="skeleton.xml" forward="1 0 0" up="0 1 0"/>

    <world>
        <gravity>0 -9.81 0</gravity>
        <fixedTimestep>0.0166667</fixedTimestep>
        <substeps>2</substeps>
        <maxStepsPerFrame>5</maxStepsPerFrame>
        <stabilization>
            <linearSpeedThreshold>0.05</linearSpeedThreshold>
            <angularSpeedThreshold>0.15</angularSpeedThreshold>
            <positionDeltaThreshold>0.005</positionDeltaThreshold>
            <rotationDeltaThreshold>0.0087</rotationDeltaThreshold>
            <confirmationTime>0.5</confirmationTime>
            <maxActiveTime>30</maxActiveTime>
            <killHeight>-100</killHeight>
        </stabilization>
        <massStabilization maxRatio="10" enabled="true"/>
    </world>

    <bodies>
        <!-- капсула вдоль сегмента; длина берётся из bind pose по tip -->
        <body id="Thigh_L" driver="typeV_L_Thigh" tip="typeV_L_Calf">
            <mass>8.0</mass>
            <collider type="capsule" radius="0.075"/>
            <friction>0.5</friction>
            <restitution>0.0</restitution>
            <damping linear="0.02" angular="0.3"/>
            <maxLinearVelocity>30</maxLinearVelocity>
            <maxAngularVelocity>30</maxAngularVelocity>
        </body>

        <!-- коробка в осях bind pose -->
        <body id="Pelvis" driver="typeV_Pelvis" tip="typeV_Spine" frame="bindWorld">
            <mass>9.01</mass>
            <collider type="box" halfExtents="0.11 0.08 0.16" position="0 0.03 0"/>
        </body>

        <!-- сфера -->
        <body id="Head" driver="typeV_Head" tip="typeV_HeadNub">
            <mass>6.48</mass>
            <collider type="sphere" radius="0.10" position="0 0.10 0"/>
        </body>
    </bodies>

    <constraints>
        <joint parent="Pelvis" child="Thigh_L" type="sixDof">
            <limits flexionMin="-15" flexionMax="110" lateralMin="-20" lateralMax="40"
                    twistMin="-30" twistMax="30"/>
        </joint>
        <joint parent="Thigh_L" child="Calf_L" type="hinge" bend="backward">
            <limits min="-15" max="140"/>
        </joint>
        <joint parent="Chest" child="UpperArm_L" type="swingTwist">
            <limits swingHalfAngle="130" twistMin="-90" twistMax="90"/>
        </joint>
    </constraints>

</ragdollProfile>
```

Тип ограничения (`type`) указывается в терминах ТЗ (§ 4.2 ТЗ) и является логическим описанием соединения; его отображение на ограничения Jolt --- § 12.3.

Для `capsule` длина сегмента вычисляется по bind pose от сустава `driver` до сустава `tip`; полувысота цилиндрической части равна половине длины минус радиус. Если длина меньше двух радиусов, профиль отклоняется.

Для `sixDof` пределы `flexion`, `lateral` и `twist` соответствуют осям § 10.7. Для `hinge` атрибут `bend` задаёт направление сгибания: `forward` или `backward`.

Пары тел с отключёнными столкновениями задаются элементом `<selfCollision>` с дочерними элементами вида `<disableCollision a="Hand_L" b="Forearm_L"/>` (§ 13.3).

---

# 12. Физическое ядро

## 12.1. Общие требования

Физика полностью выполняется на CPU.

Использование GPU Compute Shader, Vulkan Compute и GPU Physics запрещено.

Ragdoll Core не должен зависеть от OpenGL.

Динамические вычисления выполняются физическим движком Jolt Physics. Собственный решатель ограничений в подсистеме не разрабатывается.

## 12.2. Jolt Physics Backend

JoltPhysicsBackend является единственной точкой взаимодействия подсистемы с Jolt Physics.

Backend должен обеспечивать:

- инициализацию Jolt при создании первого backend в процессе и завершение после уничтожения последнего (функции глобальны для процесса). Порядок в Jolt 5.7 обязателен: `RegisterDefaultAllocator()`, затем обработчики `Trace` и `AssertFailed`, затем `Factory::sInstance = new Factory()`, затем `RegisterTypes()`; завершение --- `UnregisterTypes()` и удаление фабрики. Нарушение порядка в Debug-сборке останавливает процесс утверждением Jolt;
- создание и владение PhysicsSystem;
- создание физических тел из профиля;
- создание суставных ограничений из профиля;
- регистрацию статических примитивов;
- применение внешних сил и импульсов;
- шаг симуляции;
- чтение текущих и предыдущих преобразований тел;
- перевод тел экземпляра в неподвижное состояние (`BodyInterface::SetMotionType`, `EMotionType::Static`) при переходе в `Stable`;
- корректное освобождение ресурсов.

Утверждения Jolt включены в Debug-сборке (`JPH_DEBUG` включает `JPH_ENABLE_ASSERTS`), а обработчики сообщений по умолчанию --- заглушки. Поэтому backend до `RegisterTypes()` подставляет свои `Trace` и `AssertFailed`, пишущие в stderr: иначе нарушение протокола выглядит как молчаливое падение. `RegisterTypes()` сверяет идентификатор конфигурации Jolt (`JPH_VERSION_ID`: версия, `JPH_DOUBLE_PRECISION` и остальные макроопределения) и вызывает `abort()` при несовпадении, значит backend обязан компилироваться с теми же определениями, что и библиотека, --- их передаёт цель `Jolt` (§ 20.3). Заголовок `<Jolt/Jolt.h>` подключает только ядро и математику; `PhysicsSystem`, `JobSystem`, `TempAllocator`, `BodyID` и `Constraint` требуют явных заголовков.

Решатель ограничений, контактный решатель и широкая фаза Jolt используются как есть; подсистема не модифицирует и не дублирует их.

В первой версии используется однопоточный JobSystem (`JobSystemSingleThreaded`); допускается переход на `JobSystemThreadPool` без изменения интерфейса backend (см. § 18).

Временный аллокатор (`TempAllocator`) и JobSystem принадлежат backend и переиспользуются между шагами.

Физический шаг задаётся фиксированным значением из профиля и передаётся в `PhysicsSystem::Update` через аккумулятор времени (см. § 14.1). Jolt принимает шаг как `float`; приведение выполняется в backend. Число подшагов профиля (`substeps`) передаётся в `Update` как число шагов столкновений (`collisionSteps`).

Ёмкости мира и настройки решателя задаются backend при создании `PhysicsSystem` (`WorldParameters` в `physics/joltPhysicsBackend.h`, применяются в `joltWorldBuilder.cpp`; недопустимые значения --- ошибка создания мира) и не зависят от профиля:

| Параметр | Значение | Умолчание Jolt | Назначение |
|---|---|---|---|
| `maxRigidBodies` | 8192 | --- | 500 экземпляров по 16 тел (ТЗ § 12, п. 14) |
| `maxBodyPairs` | 262144 | 65536 | пары тел широкой фазы за шаг (около 200 на лежащий экземпляр); тем же числом задаётся ёмкость кэша контактных многообразий (`ContactConstraintManager::Init`) |
| `maxContactConstraints` | 20480 | 10240 | контактные точки за подшаг (около 40 на лежащий экземпляр); им же задаётся временная память шага --- `maxContactConstraints * cMaxConstraintSize` |
| `mNumVelocitySteps` | 15 | 10 | итерации решателя скоростей за подшаг |
| `mNumPositionSteps` | 8 | 2 | итерации решателя положений за подшаг |
| `mBaumgarte` | 0.2 | 0.2 | не менялся: повышение не уменьшает превышение пределов в момент удара, а увеличивает его |

Вместе с числом подшагов профиля (`substeps = 8` в `typeV_human.xml`) настройки дают: расхождение суставных точек до 4 мм, превышение пределов суставов до 4° в момент удара, тело успокаивается за 3–8 с (измерения, границы применимости и цена --- § 22). При умолчаниях Jolt и двух подшагах в покое на полу сохраняются расхождение до 1,5 см, превышение до 11° и вращение кистей около 1,4 рад/с.

Временный аллокатор --- `TempAllocatorImplWithMallocFallback` на 16 МиБ: `TempAllocatorImpl` при исчерпании буфера останавливает процесс, поэтому при нехватке шаг берёт память у `malloc`. Повышение `maxContactConstraints` до 32768 при 500 экземплярах исчерпывало буфер --- поэтому значение ограничено 20480.

## 12.3. Типы суставов

Логические типы ТЗ (§ 4.2 ТЗ) отображаются на ограничения Jolt:

| Тип (ТЗ § 4.2) | Ограничение Jolt |
|---|---|
| Ограниченное 3D-вращение | SixDOFConstraint: поступательные степени закреплены, вращательные ограничены |
| Hinge | HingeConstraint |
| Swing-Twist | SwingTwistConstraint (симметричный конус качания --- `ESwingType::Cone`, и предел скручивания); несимметричный предел --- `ESwingType::Pyramid` того же ограничения либо SixDOFConstraint с независимыми пределами по двум осям качания и пределом скручивания |
| Cone | SwingTwistConstraint; SixDOFConstraint с конусными пределами (`ESwingType::Cone`) |

Рамка ограничения строится фабрикой в суставной точке по осям § 10.7: ось скручивания --- `s`; повороты вокруг остальных двух осей рамки --- сгибание и отведение. Знаки осей подбираются так, чтобы положительное вращение совпадало по направлению с § 10.7; если тройка осей получается левой, одна ось инвертируется вместе со знаком её пределов.

Углы передаются в Jolt в радианах.

Пределы шарнира должны содержать нуль: в `HingeConstraintSettings` минимум лежит в [−π, 0], максимум --- в [0, π]. Так как пределы задаются относительно bind pose, это условие для суставов приложения A выполняется автоматически; загрузчик профиля проверяет его и отклоняет профиль при нарушении.

Каждый тип ограничения должен создаваться фабрикой (JoltConstraintFactory) на основе параметров профиля; угловые пределы и оси задаются конфигурацией, а не кодом.

## 12.4. Физические тела

Состояние тела (позиция, ориентация, линейная и угловая скорость, масса, инерционный тензор, режим активности) хранится и обновляется движком Jolt. RagdollInstance кэширует считанные преобразования для PoseConverter.

Тела Ragdoll создаются с отключённым автоматическим сном (`BodyCreationSettings::mAllowSleeping = false`): момент остановки определяет StabilizationManager (§ 15), а не движок.

Точность. Jolt собирается с включённой двойной точностью (`DOUBLE_PRECISION`). В этом режиме положения тел (`RVec3`, `RMat44`) хранятся и вычисляются в double. Ориентации (`JPH::Quat`), скорости (`JPH::Vec3`), массы и инерция внутри Jolt остаются одинарной точности --- это устройство движка. Backend обязан использовать типы `RVec3`, `RMat44` и `Real` для всего, что относится к положениям, чтобы режим точности переключался одним параметром сборки.

Масса и инерция задаются при создании тела: масса --- из профиля, тензор инерции вычисляется Jolt по коллайдеру и масштабируется к заданной массе (`EOverrideMassProperties::CalculateInertia`). Явный тензор из профиля используется только если он задан (`EOverrideMassProperties::MassAndInertiaProvided`).

## 12.5. Фиксированный шаг

Физический расчёт не должен напрямую зависеть от частоты рендеринга. Используется аккумулятор времени и фиксированный шаг симуляции; количество подшагов задаётся профилем.

Начальное значение шага --- 1/60 секунды (см. ТЗ § 9); значение является параметром конфигурации, а не жёстким архитектурным ограничением.

---

# 13. Collision System

## 13.1. Поддерживаемые типы

Система столкновений должна поддерживать:

- Plane;
- Box;
- Sphere;
- Capsule;
- self-collision.

Все перечисленные типы обеспечиваются средствами Jolt.

Статические меши (`MeshShape` с BVH) в первой версии не используются: в проекте нет данных мешей (§ 2.4). Когда в сцене появятся меши, в интерфейс добавляется регистрация статического меша с тем же контрактом, что у примитивов (§ 6.2).

## 13.2. Архитектура

Обнаружение и разрешение столкновений (широкая фаза, узкая фаза, контактный решатель) выполняются внутри PhysicsSystem движка Jolt.

Интеграционный слой не дублирует эти подсистемы и не реализует собственные широкую и узкую фазы.

Для отладки и статистики используется ContactListener Jolt (счётчик контактов, точки контактов). Его события добавления и удаления контактов использует также критерий стабильности контактов (§ 15.2).

## 13.3. Self-collision

Необходимо исключить столкновения:

- непосредственно соединённых сегментов;
- сегментов, для которых контакт заведомо не имеет физического смысла;
- пар, явно исключённых фильтром профиля.

Фильтрация реализуется средствами Jolt: `GroupFilterTable`, подгруппы --- тела профиля. Первые два пункта строятся при загрузке профиля: пары «родитель --- ребёнок» отключаются по соединениям, остальные --- по проверке пересечения коллайдеров в bind pose (в позе файла перекрываются, например, плечо и грудь, бедро и таз). Третий пункт задаётся элементом `disableCollision` профиля. Аналогичную настройку выполняет `JPH::RagdollSettings::DisableParentChildCollisions()`.

Фильтрация не должна допускать прохождения частей тела сквозь друг друга: пары, не перечисленные выше, сталкиваются.

## 13.4. Статическое окружение

Статическое окружение регистрируется приложением в менеджере (§ 6.2) и создаётся в PhysicsSystem как неподвижные тела из примитивов. Удаление --- `removeStaticBody`.

Ragdoll не должен самостоятельно загружать и управлять геометрией сцены.

## 13.5. Столкновения между экземплярами

Тела разных экземпляров сталкиваются между собой на общих основаниях.

Экземпляры в состоянии `Stable` --- неподвижные препятствия: активное тело отталкивается от них, они сами не меняются (§ 15.3).

Отдельная система взаимодействия персонажей (толчки, захват, переноска тел) в первой версии не разрабатывается.

---

# 14. Физический цикл

## 14.1. Фиксированный шаг

Физический расчёт не должен напрямую зависеть от частоты рендеринга.

Используется аккумулятор времени и фиксированный шаг симуляции; подшаги передаются в `PhysicsSystem::Update`.

Начальное значение шага --- 1/60 секунды (см. ТЗ § 9).

Аккумулятор в `update(deltaTime)`:

```text
accumulator += deltaTime
steps = 0
пока accumulator >= fixedTimestep и steps < maxStepsPerFrame:
    выполнить шаг физики (fixedTimestep, substeps)
    accumulator -= fixedTimestep
    steps += 1
если accumulator >= fixedTimestep:     # шаги исчерпаны, а время осталось
    accumulator = 0                      # остаток отбрасывается, а не навёрстывается
```

Остаток аккумулятора (меньше шага) задаёт коэффициент интерполяции (§ 10.6). Отрицательный или нечисловой `deltaTime` приравнивается к нулю.

## 14.2. Последовательность обновления

```text
Scene Update (хост сцены)
    |
    v
IRagdollPlugin::update(deltaTime)
    |
    v
Аккумулятор: не более maxStepsPerFrame фиксированных шагов
    |
    v  для каждого шага:
Collect Active Instances
    |
    v
Apply External Forces / Impulses (Active only; силы действуют один шаг)
    |
    v
Jolt PhysicsSystem::Update (fixed step, substeps)
    |
    v
Stabilization Evaluation
    |
    v
Transition to Stable (тела -> Static, финальная поза без интерполяции)
    |
    v
Сохранение преобразований тел (previous <- current)
    |
    v
Завершение отложенных удалений (PendingRemoval)
    |
    v
Write Skeleton Poses (интерполяция, alpha = accumulator / fixedTimestep)
    |
    v
Scene Rendering
```

## 14.3. Разделение физики и рендеринга

Физика выполняется с фиксированным шагом.

Рендеринг может выполняться с переменным шагом.

Для отображения между физическими состояниями используется интерполяция позиций и ориентаций (§ 10.6). Отображаемый скелет в проекте --- тот же `Skeleton`, поэтому интерполированная поза записывается в него.

Интерполированные значения не должны записываться обратно в физическое состояние.

---

# 15. Стабилизация

## 15.1. Назначение

Система предназначена для определения конечного состояния (`Stable`, см. ТЗ § 2.3) и сокращения вычислительной нагрузки при большом количестве Ragdoll.

## 15.2. Переход в Stable

Ragdoll может перейти в `Stable`, если в течение времени подтверждения (`confirmationTime`) непрерывно выполняются условия:

- линейные скорости всех тел ниже `linearSpeedThreshold`;
- угловые скорости всех тел ниже `angularSpeedThreshold`;
- перемещение любого тела за время подтверждения меньше `positionDeltaThreshold`;
- изменение ориентации любого тела за время подтверждения меньше `rotationDeltaThreshold`;
- контакты стабильны: за время подтверждения для тел экземпляра не было событий добавления и удаления контактов.

Пороги и время подтверждения задаются блоком `<stabilization>` профиля.

## 15.3. Завершение динамики

При переходе в `Stable`:

1. Динамический расчёт экземпляра прекращается.
2. Все тела экземпляра переводятся в неподвижное состояние (`EMotionType::Static`) средствами Jolt --- вся связанная модель целиком, а не отдельные сегменты. Для активных экземпляров они остаются твёрдыми препятствиями.
3. Итоговая поза (последнее состояние физики, без интерполяции) записывается в Skeleton через SkeletonAdapter однократно, после чего кэш адаптера сбрасывается.
4. После записи поза не изменяется; скелет остаётся неподвижным до удаления экземпляра.

Пробуждение (`Wake`) не предусмотрено: неподвижные тела не реагируют на внешние воздействия, столкновения с активными телами и перемещение геометрии. Внешние силы и импульсы для `Stable`-экземпляров не принимаются (§ 6.2).

Сон движка (автоматическое усыпление медленных тел) для тел Ragdoll отключён (§ 12.4). Иначе движок мог бы остановить тело раньше, чем выполнены критерии стабилизации, и зафиксировать неестественную позу. Кроме того, спящее тело движок будит при столкновении с активным, поэтому сон сам по себе не даёт режима «не просыпается».

## 15.4. Принудительная стабилизация

Экземпляр переводится в `Stable` принудительно (см. ТЗ § 7.3), если:

- он находится в состоянии `Active` дольше `maxActiveTime`;
- центр масс любого тела опустился ниже `killHeight`.

Действия те же, что в § 15.3, с двумя отличиями: поза фиксируется какой есть, а переход учитывается в статистике (`stableForcedCount`).

---

# 16. Передача управления между источником позы и Ragdoll

## 16.1. Основной режим

Для первой версии используется пассивная Ragdoll.

Active Ragdoll не входит в обязательный функционал.

## 16.2. Источник позы → Ragdoll

При активации Ragdoll:

- сохраняется текущая поза;
- сохраняются линейные скорости;
- сохраняются угловые скорости;
- вычисляется начальное состояние всех физических тел;
- активируется физическая симуляция.

Переход должен быть непрерывным по позе и скорости.

## 16.3. Ragdoll → источник позы

Обратный переход не входит в обязательный объём первой версии.

Архитектура PoseConverter должна допускать его последующее добавление.

После перехода экземпляра в `Stable` повторное включение источника позы не предусмотрено: персонаж остаётся в финальной позе до удаления экземпляра.

## 16.4. Взаимоисключение управления

В один момент времени позой персонажа управляет только одна система:

- источник позы (в игре --- Animation);
- Ragdoll.

Одновременная запись обеих систем в Skeleton запрещена. Переключение выполняет приложение: после `activate()` оно прекращает менять позу скелета.

Одному скелету соответствует не более одного экземпляра (§ 6.2): два экземпляра писали бы позу одного и того же `Skeleton`.

---

# 17. Отладочная визуализация

## 17.1. Debug Renderer

Debug Renderer является отдельным компонентом приложения (`source/ragdollDebugDraw.h`).

Он получает снимок состояния физической системы (`RagdollManager::collectDebugData()`) и отображает:

- физические тела;
- коллайдеры;
- суставные точки;
- оси локальных систем;
- центры масс;
- контактные точки;
- нормали контактов;
- состояние экземпляра (Active/Stable).

Формы коллайдеров, длины сегментов и центры масс берутся из профиля каждого тела: панель редактора передаёт отрисовке массив, параллельный `RagdollDebugData::bodies`, --- геометрию тела (`debugdraw::BodyGeometry`: копия коллайдера, длины сегмента и центра масс из профиля экземпляра, которому принадлежит тело; `RagdollPanel::bodyGeometry()`, спецификация GUI v1.0 § 13.2). Копия, а не ссылка на профиль: экземпляр удаляется в той же фазе виджетов, где собран снимок, а кадр рисует приложение после. После правки файла текущий профиль панели отличается от профиля работающих экземпляров; тело без геометрии рисуется упрощённо. Центр и размеры коллайдеров на отладочной отрисовке --- как у физических (`createCollider`, § 12.4): капсула --- от сустава вдоль сегмента, полной длиной с полусферами.

## 17.2. Графические зависимости

Debug Renderer может использовать OpenGL 3.3 и существующую инфраструктуру рендеринга (`glscene::Renderer`: сферы, цилиндры, линии).

Физическое ядро не должно содержать OpenGL-код.

Существующие шейдеры основного рендерера сохраняются. Запрет на GPU-вычисления Ragdoll не означает запрета на использование шейдеров существующим рендерером.

---

# 18. Многопоточность

## 18.1. Первая версия

В первой версии используется однопоточный JobSystem Jolt (`JobSystemSingleThreaded`). Весь плагин, включая `update()`, вызывается из одного потока приложения.

## 18.2. Требования

- независимые экземпляры должны иметь раздельное состояние;
- физические вычисления выполняются движком Jolt через его JobSystem; конкурентная запись в состояние тел вне Jolt не допускается;
- изменение Skeleton должно происходить в контролируемой фазе;
- нельзя допускать конкурентной записи в один Skeleton.

## 18.3. Будущее расширение

Предусмотреть возможность перехода на `JobSystemThreadPool` и параллельную обработку:

- независимых RagdollInstance;
- физического шага движка.

---

# 19. Управление памятью

1. Физические тела принадлежат RagdollInstance; создаются при `activate()` и уничтожаются через JoltPhysicsBackend при `destroy()` и `shutdown()`.
2. Конфигурации принадлежат реестру профилей.
3. Профили могут совместно использоваться несколькими экземплярами.
4. SkeletonAdapter не владеет Skeleton.
5. JoltPhysicsBackend не изменяет физические тела Ragdoll вне команд соответствующего Instance.
6. Временный аллокатор Jolt (TempAllocator) должен переиспользоваться между шагами.
7. Удаление экземпляров должно быть безопасным относительно текущего шага симуляции: экземпляр, помеченный `destroy()` во время `update()`, исключается из обработки до начала следующего шага.
8. Объекты Jolt создаются и хранятся только внутри backend; в открытых заголовках плагина (`include/ragdoll`) типы Jolt не используются.

Для идентификации экземпляров используются устойчивые handle с защитой от повторного использования устаревших идентификаторов.

Отсутствие динамических выделений требуется только внутри шага физики; создание и удаление экземпляров и статических тел выполняются вне шага.

---

# 20. CMake и сборка

## 20.1. Целевые библиотеки

Предусматриваются:

- `scene3d_core`;
- `ragdoll_core`;
- `ragdoll_plugin`;
- `scene3d`;
- `ragdoll_tests` (регистрируется в CTest);
- `ragdoll_load_tests` (нагрузочные тесты § 21.4; в CTest --- только опцией `SCENE3D_CTEST_LOAD_TESTS`, по умолчанию `OFF`).

Цели подсистемы анимации (`animation_core`, `animation_tests`) и GUI-тестов (`gui_tests`) описаны в Animation_Plugin_v1.0.md, § 2.

## 20.2. Зависимости

`ragdoll_core` зависит от математических компонентов проекта (`scene3d_core`) и от Jolt Physics.

`ragdoll_core` не зависит от:

- SDL3;
- OpenGL;
- glad;
- ImGui.

`ragdoll_plugin` зависит от `ragdoll_core` и интерфейсов сцены.

`scene3d` подключает плагин и реализует хост сцены.

Плагин включается опцией `SCENE3D_BUILD_RAGDOLL` (по умолчанию `ON`); при `OFF` проект собирается как раньше.

## 20.3. Подключение Jolt Physics

В репозитории Jolt Physics v5.7.0 нет `CMakeLists.txt` в корне; точка входа --- `Build/CMakeLists.txt`. Jolt подключается так же, как Google Test в этом проекте: скачивается при первой конфигурации и кэшируется в `build/_deps`.

Настройки Jolt задаются обычными переменными **до** `FetchContent_MakeAvailable`:

| Переменная | Значение | Зачем |
|---|---|---|
| `DOUBLE_PRECISION` | `ON` | положения тел в double; макрос `JPH_DOUBLE_PRECISION` добавит сам Jolt |
| `USE_STATIC_MSVC_RUNTIME_LIBRARY` | `OFF` | у Jolt по умолчанию статический CRT; проект и Google Test собраны с динамическим (/MD, /MDd) |
| `ENABLE_ALL_WARNINGS` | `OFF` | у Jolt по умолчанию `/Wall /WX`; сторонний код проекта собирается без предупреждений-ошибок, как `imgui` и `glad` |
| `JPH_USE_DX12`, `JPH_USE_VK`, `JPH_USE_MTL` | `OFF` | физика только на CPU (ТЗ § 14.3); с настройками по умолчанию Jolt на Windows линковал бы d3d12 и компилировал вычислительные шейдеры |

Остальные параметры Jolt остаются по умолчанию: свои примеры, юнит-тесты и просмотрщик он добавляет только тогда, когда является корневым проектом, поэтому в решении проекта появляется одна цель `Jolt`.

```cmake
option(SCENE3D_BUILD_RAGDOLL "Build the ragdoll plugin targets (ragdoll_core, ragdoll_plugin, ragdoll_tests)" ON)

if(SCENE3D_BUILD_RAGDOLL)
    include(FetchContent)

    # Настройки Jolt --- до FetchContent_MakeAvailable.
    set(DOUBLE_PRECISION ON)                      # положения тел в double
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)      # динамический CRT, как у проекта
    set(ENABLE_ALL_WARNINGS OFF)                  # сторонний код: без /Wall /WX
    set(JPH_USE_DX12 OFF)                         # физика только на CPU
    set(JPH_USE_VK OFF)
    set(JPH_USE_MTL OFF)

    FetchContent_Declare(JoltPhysics
        URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.zip
        SOURCE_SUBDIR Build                      # точка входа CMake у Jolt --- Build/CMakeLists.txt
    )
    FetchContent_MakeAvailable(JoltPhysics)      # создаёт цель Jolt

    add_library(ragdoll_core STATIC
        plugins/ragdoll/src/ragdollManager.cpp
        plugins/ragdoll/src/ragdollInstance.cpp
        plugins/ragdoll/src/skeletonAdapter.cpp
        plugins/ragdoll/src/skeletonMapping.cpp
        plugins/ragdoll/src/poseConverter.cpp
        plugins/ragdoll/src/physics/joltMath.cpp
        plugins/ragdoll/src/physics/joltPhysicsBackend.cpp
        plugins/ragdoll/src/physics/joltWorldBuilder.cpp
        plugins/ragdoll/src/physics/joltConstraintFactory.cpp
        plugins/ragdoll/src/physics/stabilizationManager.cpp
        plugins/ragdoll/src/configuration/ragdollProfileLoader.cpp
    )

    target_include_directories(ragdoll_core
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/include"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/src"
    )

    target_link_libraries(ragdoll_core
        PUBLIC scene3d_core
        PRIVATE Jolt
    )

    add_library(ragdoll_plugin STATIC
        plugins/ragdoll/src/ragdollPlugin.cpp
    )

    target_link_libraries(ragdoll_plugin
        PUBLIC ragdoll_core
    )
endif()
```

Требования к сборке:

- Jolt собирается отдельной целью, как `imgui` и `glad`: его собственные флаги (без RTTI и без исключений, `/fp:fast`) не должны попадать в цели проекта. Определения `JPH_*` и `/arch:AVX2` Jolt передаёт только целям, подключённым к нему напрямую; для `ragdoll_core` это допустимо и необходимо. Проверено на v5.7.0: собственные флаги Jolt задаются на уровне его каталога и наружу не выходят; определения `JPH_*` (в Debug также `JPH_DEBUG`, `JPH_FLOATING_POINT_EXCEPTIONS_ENABLED`, `JPH_PROFILE_ENABLED`, `JPH_DEBUG_RENDERER`) и `/arch:AVX2` приходят в `ragdoll_core`, а также в `ragdoll_tests` и `gui_tests` --- они подключают Jolt напрямую, потому что часть их тестов компилирует внутренний заголовок физического ядра. Остальные цели проекта (`scene3d_core`, `scene3d`, `scene3d_tests`, `ragdoll_plugin`, `animation_core`, `animation_tests`) их не получают.
- `ragdoll_core` и `ragdoll_plugin` собираются с `/W4 /permissive- /utf-8` и с подавлением предупреждений osgMath, как остальные цели проекта.
- Требование AVX2 к процессору записывается в README.
- Код backend не применяет `dynamic_cast` и исключения к типам Jolt: сам Jolt собирается без RTTI и без исключений.
- При `SCENE3D_BUILD_TESTS=ON` добавляется цель `ragdoll_tests` с исходниками из `plugins/ragdoll/tests`; в CTest она регистрируется по образцу `scene3d_tests`, ей передаются пути к `skeleton.xml` и к `plugins/ragdoll/profiles/typeV_human.xml`. Тесты физического ядра подключают внутренний заголовок `physics/joltPhysicsBackend.h`, поэтому цель линкуется с Jolt напрямую.
- Там же добавляется цель `ragdoll_load_tests` (`testLoad.cpp`, `processMemory.cpp`): нагрузочные тесты § 21.4 на 1, 10, 50, 100, 250 и 500 экземпляров, около минуты в Release. В обязательный прогон CTest не входит; регистрируется опцией `SCENE3D_CTEST_LOAD_TESTS` (по умолчанию `OFF`) и запускается вручную: `ragdoll_load_tests <skeleton.xml> <typeV_human.xml>`.

Фрагмент подключения Jolt и целей `ragdoll_core` и `ragdoll_plugin` совпадает с `CMakeLists.txt` (без комментариев).

## 20.4. Динамическая загрузка

Динамическая загрузка не входит в первую версию.

Однако интерфейсы плагина не должны зависеть от статического владения конкретными классами приложения. Точка входа статического подключения --- единственная функция `createRagdollPlugin()` (§ 5.1).

При переходе к динамической загрузке необходимо отдельно определить ABI, экспортируемую точку входа, правила владения памятью и версионирование интерфейсов.

---

# 21. Тестирование

Тесты плагина --- цель `ragdoll_tests` (Google Test). Ей передаются пути к `skeleton.xml` и к `plugins/ragdoll/profiles/typeV_human.xml`.

## 21.1. Unit Tests

Обязательные группы:

- SkeletonMapping (все 75 костей из § 9.2 найдены в скелете, каждая ровно один раз);
- SkeletonAdapter (чтение позы, отсчёты, скорости, запись через корневую кость);
- PoseConverter;
- RagdollProfileLoader (сумма масс, отношение масс, рамки тел, отклонение неверного профиля);
- JoltPhysicsBackend (создание тел и ограничений из профиля, статические примитивы);
- JoltConstraintFactory (пределы и оси);
- Stabilization;
- RagdollInstance;
- RagdollManager (handle с поколением, отложенное удаление).

Тесты внутреннего решателя Jolt в объём проекта не входят: тестируется интеграционный слой.

## 21.2. Интеграционные тесты

Необходимо проверить:

1. Подключение плагина к пустой сцене (нуль скелетов).
2. Создание одного Ragdoll.
3. Преобразование позы источника.
4. Сохранение начальной позы (допуски ТЗ § 12, п. 2).
5. Передачу линейных и угловых скоростей: заданных явно и вычисленных по отсчётам.
6. Падение на плоскость.
7. Столкновение с Box, Sphere и Capsule.
8. Self-collision с фильтрацией соседних сегментов.
9. Переход в Stable.
10. Неподвижность Skeleton после стабилизации: поза не изменяется до удаления экземпляра, в том числе при столкновении с активным экземпляром.
11. Удаление экземпляра.
12. Одновременную работу нескольких экземпляров.
13. Игнорирование сил и импульсов для Stable-экземпляров.
14. Принудительную стабилизацию по времени и по высоте.
15. Ограничение числа шагов за кадр при затянувшемся кадре.
16. Тестовые состояния ТЗ § 2.1 (стояние, ходьба, бег, прыжок, изменение направления) на последовательностях поз и скоростей, которые задаёт приложение.

## 21.3. Тесты точности

Необходимо отдельно проверять:

- соответствие мировых координат bind pose;
- корректность локальных суставных координат;
- сохранение длины сегментов;
- корректность ориентаций (правила § 2.2: кватернион, композиция, матрица);
- рамку тела (ось Y тела вдоль сегмента);
- отсутствие скачка при переходе от источника позы к Ragdoll;
- запись позы через корневую кость: прямая кинематика после `writePose()` воспроизводит мировые преобразования тел;
- обозначения анатомических осей (§ 10.7): сгибание локтя переводит кисть к плечу, сгибание колена --- пятку к ягодице, отведение бедра уводит колено наружу.

## 21.4. Нагрузочные тесты

Выполнить тесты с 1, 10, 50, 100, 250 и 500 экземплярами (см. ТЗ § 12, критерий 14).

Измерять:

- время физического шага;
- время записи поз в Skeleton;
- количество активных тел;
- количество ограничений;
- количество контактных пар;
- количество Stable-экземпляров;
- потребление памяти.

Нагрузочные тесты оформляются отдельным исполняемым файлом или фильтром и не входят в обязательный прогон CTest.

Реализовано: цель `ragdoll_load_tests` (параметризованный тест `LoadTest.InstancesFallAndSettle/1, 10, 50, 100, 250, 500`, 6 из 6 в Release и Debug). Каждый прогон: 4 с симуляции, проверяются число шагов, отсутствие отказавших шагов, расхождение суставов менее 30 мм и превышение пределов менее 15°; строка `LOAD N | …` в выводе содержит перечисленные выше показатели. Результаты и их разбор --- § 22.

---

# 22. Требования к производительности

Архитектура должна обеспечивать масштабирование до множества экземпляров без обязательного изменения внешнего интерфейса.

Обязательные меры:

- переиспользование временной памяти (TempAllocator Jolt);
- отсутствие ненужных динамических выделений в физическом цикле;
- отдельное хранение статических профилей;
- фильтрация ненужных столкновений;
- стабилизация и перевод тел в неподвижное состояние;
- возможность перехода на многопоточный JobSystem.

Предварительная цель (8 мс при 100 активных экземплярах, два подшага) по измерениям не достигается при настройках, дающих требуемую точность суставов (ТЗ § 12, п. 7, п. 10): устойчивость суставов требует 8 подшагов, и цена шага растёт почти линейно по числу активных экземпляров --- около 0.27 мс на экземпляр. Цель уточнена: **не более 30 мс на 100 активных экземпляров** (однопоточный JobSystem, шаг 1/60 с, 8 подшагов, 15/8 итераций, § 12.2). До 100 экземпляров шаг укладывается в кадр 30 Гц; 250 и 500 --- вне реального времени, для них требуется многопоточный JobSystem (§ 18).

Измерения `ragdoll_load_tests` (26.12.2026, Release, x64, одна машина разработчика; экземпляры в ряд с шагом 2.5 м, сброс с 0.3 м):

| Экземпляров | Active / Stable к концу | Шаг физики, среднее / максимум, мс | Запись поз, мс | Расхождение суставов, мм | Превышение пределов, ° | Экземпляры с превышением более 3° | Память процесса, МБ |
|---|---|---|---|---|---|---|---|
| 1 | 1 / 0 | 0.29 / 0.63 | 0.00 | 2.1 | 2.9 | 0 | 4.1 |
| 10 | 9 / 1 | 2.14 / 2.76 | 0.02 | 2.1 | 2.9 | 0 | 4.7 |
| 50 | 46 / 4 | 11.52 / 14.07 | 0.22 | 3.9 | 5.1 | 2 | 11.7 |
| 100 | 93 / 7 | 25.15 / 30.72 | 0.57 | 3.9 | 5.1 | 2 | 20.1 |
| 250 | 222 / 28 | 65.10 / 123.10 | 1.57 | 3.9 | 5.1 | 5 | 46.4 |
| 500 | 459 / 41 | 135.19 / 426.11 | 3.50 | 19.2 | 14.9 | 5 | 86.5 |

Память --- около 0.17 МБ на экземпляр. В строке на 500 экземпляров максимальные значения --- однократное событие у одного экземпляра из 500 (голеностоп, расхождение 19 мм дольше 0.27 с не держится), а не нехватка ёмкости мира: тела, ограничения и контакты размещаются с запасом (§ 12.2). Устойчивость к таким событиям требует отдельной настройки и в первой версии не обеспечена.

Что показали измерения решателя (Release, один экземпляр, падение на пол):

- превышение предела сустава в момент удара примерно равно угловой скорости лёгкого сегмента, умноженной на длительность подшага: подшаги снижают его, итерации скоростей и положений --- почти нет;
- именованные состояния (стояние; ходьба 1.4, бег 4.5, прыжок 3 м/с вверх, поворот 3 м/с + 4 рад/с; падение с 2 м) при 8/15/8: расхождение до 4.0 мм, превышение до 4.05°, успокаивание за 2.6–8.1 с (6 из 6);
- 24 случайных «жёстких» сценария: успокаивание в пределах 10 с --- 17 из 24, расхождение не более 10 мм --- 23 из 24, превышение не более 3° --- 13 из 24 (до 11–13° в худших);
- траектория падения чувствительна к последнему биту: Debug и Release сборки Jolt дают разные траектории, поэтому «успокаивание в пределах 10 с» проверяется тестами только для состояния стояния и именованных состояний, а в остальных случаях покой обеспечивает принудительная стабилизация (§ 15.4).

Число подшагов сравнивалось на стенде (1, 2, 4, 8): в профиль внесено наименьшее значение, при котором суставы сохраняют устойчивость в покое на полу, --- 8 (ТЗ § 6.4).

---

# 23. Этапы реализации

## Этап 0. Хост сцены

- класс `scene::Scene`, владеющий скелетами и плагином;
- стадия `update(deltaTime)` в цикле приложения;
- регистрация статического пола;
- поведение приложения без плагина не меняется.

## Этап 1. Архитектурный каркас

- создание каталогов;
- определение интерфейсов;
- подключение через CMake;
- сборка и подключение Jolt v5.7.0 (`DOUBLE_PRECISION`, динамический CRT);
- реализация жизненного цикла;
- создание пустого RagdollManager.

## Этап 2. Skeleton Integration

- SkeletonAdapter (bind pose, отсчёты позы);
- SkeletonMapping;
- PoseConverter (рамки тел, запись через корневую кость);
- проверка bind pose;
- тесты прямой кинемики после записи позы.

## Этап 3. Физическая модель

- RagdollProfile и загрузчик с проверками;
- RagdollInstance;
- JoltPhysicsBackend: создание тел;
- массы и инерция, ограничение отношения масс;
- фиксированный шаг и подшаги, ограничение шагов за кадр.

## Этап 4. Суставы

- JoltConstraintFactory;
- SixDOFConstraint;
- HingeConstraint;
- SwingTwistConstraint;
- анатомические оси и пределы из профиля;
- функциональные тесты осей.

## Этап 5. Collision

- примитивы;
- статические примитивы окружения;
- GroupFilterTable;
- self-collision фильтрация;
- ContactListener.

## Этап 6. Интеграция со сценой

- источник позы → Ragdoll (позы и скорости);
- фиксированный физический шаг;
- интерполяция и запись позы;
- Debug Renderer.

## Этап 7. Масштабирование

- стабилизация, принудительная стабилизация и Stable;
- профилирование;
- оптимизация памяти;
- JobSystemThreadPool;
- нагрузочные тесты.

---

# 24. Критерии готовности первой версии

Подсистема считается реализованной, если выполнены следующие условия (функциональные критерии приёмки см. в ТЗ § 12):

1. Ragdoll подключается к сцене независимо от реализации рендерера.
2. Физическое ядро собирается без SDL3 и OpenGL.
3. Существующий Skeleton используется без изменения его внутренней структуры.
4. Все 16 физических тел корректно сопоставлены с исходным скелетом (таблица § 9.2, все 75 костей).
5. Все 15 соединений проходят тесты.
6. Переход от источника позы к Ragdoll сохраняет позу и скорости.
7. Интеграционный слой корректно создаёт тела и суставные ограничения из профиля typeV_human.xml.
8. Реализованы предусмотренные типы коллизий средствами Jolt (примитивы и self-collision).
9. Поддерживается self-collision с фильтрацией.
10. Работает переход в Stable: поза зафиксирована в Skeleton, скелет остаётся неподвижным до удаления экземпляра, в том числе при столкновении с активным экземпляром.
11. Manager управляет множеством экземпляров.
12. Debug Renderer не связан с физическим ядром.
13. Пройдены unit- и интеграционные тесты.
14. Проведены нагрузочные тесты, и по их результатам уточнена цель § 22.
15. Сборка не нарушает работу существующего приложения.
16. Jolt собран в режиме двойной точности с динамическим CRT; собственные флаги Jolt (`/fp:fast`, без RTTI и исключений) не распространяются на цели проекта, а определения `JPH_*` и `/arch:AVX2` приходят только в цели, подключённые к Jolt напрямую (§ 20.3).

---

# 25. Архитектурные ограничения

В первой версии запрещается:

- перенос физики на GPU;
- использование Compute Shader;
- зависимость физического ядра от OpenGL;
- прямая модификация Skeleton из физического слоя;
- дублирование системы Skeleton;
- разработка собственного решателя ограничений, контактного решателя, широкой и узкой фаз (эти подсистемы предоставляются Jolt);
- преобразования между osgMath и Jolt вне математического адаптера `physics/joltMath.h`;
- использование типов Jolt в открытых заголовках плагина;
- смешивание физического шага и рендеринга;
- одновременное управление позой источником позы и Ragdoll;
- пробуждение и повторная активация Stable-экземпляров;
- использование неподтверждённых физических параметров как окончательных;
- динамическая загрузка плагина без отдельной спецификации ABI.

Произвольное смешение одинарной и двойной точности в собственных типах плагина не допускается: вычисления плагина ведутся в double (osgMath); одинарная точность встречается только внутри Jolt и на границе с ним (§ 12.4).

Существующий OpenGL-рендерер и его шейдеры не подлежат обязательной переработке в рамках данной спецификации.

---

# 26. Итоговое архитектурное решение

Ragdoll Plugin v1.2 представляет собой независимую физическую подсистему, подключаемую к существующей сцене и настроенную на целевую модель typeV.

Основой являются:

- Ragdoll Plugin;
- Ragdoll Core (интеграционный слой);
- Ragdoll Manager;
- Ragdoll Instance;
- Skeleton Adapter;
- Skeleton Mapping;
- Pose Converter;
- Jolt Physics Backend (движок Jolt Physics);
- Stabilization Manager;
- Ragdoll Profile.

Главный архитектурный принцип:

**Сцена предоставляет данные и управляет жизненным циклом. Ragdoll выполняет интеграцию и преобразование поз, динамические вычисления выполняет движок Jolt Physics. Skeleton Adapter обеспечивает передачу позы. Рендерер отображает результат.**

Между этими компонентами не должно быть скрытых зависимостей или прямого доступа к внутренним данным друг друга.

Это позволяет сохранять существующую систему скелета и в дальнейшем заменять физический движок на альтернативный без перестройки сцены.

Соответствие функциональных требований настоящей спецификации см. в ТЗ-паре: Ragdoll_TZ_v0.3.md.

---

# 27. Приложение A. Предварительные значения профиля typeV_human.xml

Все значения имеют статус provisional. Координаты и длины измерены по bind pose `skeleton.xml`; массы, радиусы и пределы --- антропометрические оценки и типовые значения, они подлежат калибровке по протоколу ТЗ § 12 (п. 9).

## A.1. Bind pose

Система координат: Y --- вверх, персонаж обращён к +X, левая сторона --- −Z.

| Точка | Высота, м |
|---|---|
| Сустав таза (`typeV_Pelvis`) | 0,915 |
| Сустав `typeV_Spine` | 0,965 |
| Сустав `typeV_Spine1` | 1,111 |
| Сустав `typeV_Spine2` | 1,263 |
| Сустав `typeV_Neck` | 1,476 |
| Сустав `typeV_Head` | 1,548 |
| `typeV_HeadNub` (макушка) | 1,734 |
| Плечо (`typeV_L_UpperArm`) | 1,418 |
| Локоть (`typeV_L_Forearm`) | 1,276 |
| Кисть (`typeV_L_Hand`) | 1,179 |
| Колено (`typeV_L_Calf`) | 0,482 |
| Лодыжка (`typeV_L_Foot`) | 0,092 |
| Основание пальцев ног (`typeV_L_Toe0`) | 0,009 |

Правая сторона зеркальна левой. Поперечные смещения от средней плоскости: тазобедренные суставы --- 0,101 м, суставы ключиц --- 0,040 м, плечевые суставы --- 0,176 м; стопы разнесены на 0,446 м.

Особенности позы файла:

- руки опущены на 30° ниже горизонтали; предплечье наклонено на 22,5° ниже горизонтали и развёрнуто вперёд --- его горизонтальное направление составляет 46° с поперечным;
- локоть согнут на 40°: предплечье отведено от линии плеча вперёд, к +X;
- колено согнуто на 12,5°: голень уходит назад от линии бедра --- колено на 3,5 см впереди тазобедренного сустава, лодыжка на 5,5 см позади колена; основание пальцев ног --- на высоте 0,009 м;
- локальная ось X костей позвоночника, рук и ног направлена вдоль кости, кроме кисти и стопы: у кисти ось X продолжает направление предплечья (20,6° к направлению на `typeV_…_Finger2Nub`), у стопы ось X направлена вниз, а ось Y --- вперёд;
- локальная ось Z костей позвоночника, рук (кроме кисти) и ног перпендикулярна сагиттальной плоскости и совпадает с осью сустава (§ 10.7) с точностью до знака; у предплечья и голени она направлена против положительного направления шарнира.

## A.2. Длины сегментов

| Тело | От сустава | До сустава (`tip`) | Длина, м |
|---|---|---|---|
| Pelvis | typeV_Pelvis | typeV_Spine | 0,055 |
| LowerSpine | typeV_Spine | typeV_Spine1 | 0,146 |
| Chest | typeV_Spine1 | typeV_Neck | 0,365 |
| Head | typeV_Head | typeV_HeadNub | 0,186 |
| UpperArm_L/R | typeV_…_UpperArm | typeV_…_Forearm | 0,283 |
| Forearm_L/R | typeV_…_Forearm | typeV_…_Hand | 0,255 |
| Hand_L/R | typeV_…_Hand | typeV_…_Finger2Nub | 0,184 |
| Thigh_L/R | typeV_…_Thigh | typeV_…_Calf | 0,439 |
| Calf_L/R | typeV_…_Calf | typeV_…_Foot | 0,398 |
| Foot_L/R | typeV_…_Foot | typeV_…_Toe0 | 0,143 |

Длины вычисляет загрузчик профиля по bind pose; в профиле они не задаются.

## A.3. Массы

Общая масса --- 80 кг. Доли головы и конечностей --- общепринятые антропометрические доли (по Уинтеру, данные Демпстера). Туловище (49,7 %) поделено между Pelvis, LowerSpine и Chest пропорционально длинам сегментов; длина Pelvis при этом принята 0,15 м.

| Тело | Доля массы тела | Масса, кг |
|---|---|---|
| Pelvis | 11,3 % | 9,01 |
| LowerSpine | 11,0 % | 8,80 |
| Chest | 27,4 % | 21,95 |
| Head | 8,1 % | 6,48 |
| UpperArm_L/R (каждое) | 2,8 % | 2,24 |
| Forearm_L/R (каждое) | 1,6 % | 1,28 |
| Hand_L/R (каждая) | 0,6 % | 0,48 |
| Thigh_L/R (каждое) | 10,0 % | 8,00 |
| Calf_L/R (каждая) | 4,65 % | 3,72 |
| Foot_L/R (каждая) | 1,45 % | 1,16 |

Сумма --- 100 % (80,00 кг). Отношения масс соединённых тел не превышают 10 : 1 (наибольшее --- Chest к UpperArm, 9,8 : 1), поэтому коррекция масс при загрузке не требуется.

## A.4. Коллайдеры

Для `box` размеры --- полуразмеры по X, Y, Z рамки тела. Для `capsule` полная длина вместе с полусферами равна длине сегмента по `tip` (A.2), капсула центрируется на середине сегмента (§ 11.4). Коробка стопы в bind pose стоит на плоскости Y = 0. Плечевые суставы лежат на 6 мм наружу от боковых граней коробки Chest, поэтому капсула плеча перекрывается с грудью и пара отключается фильтром (§ 13.3).

| Тело | Тип | Размеры, м | Смещение центра, м | Рамка |
|---|---|---|---|---|
| Pelvis | box | 0,11 × 0,08 × 0,16 | (0; 0,03; 0) | bindWorld |
| LowerSpine | box | 0,10 × 0,08 × 0,15 | (0; 0,073; 0) | bindWorld |
| Chest | box | 0,11 × 0,21 × 0,17 | (0; 0,18; 0) | bindWorld |
| Head | sphere | r = 0,10 | (0; 0,10; 0) | segment |
| UpperArm | capsule | r = 0,045 | --- | segment |
| Forearm | capsule | r = 0,035 | --- | segment |
| Hand | sphere | r = 0,04 | (0; 0,07; 0) | segment |
| Thigh | capsule | r = 0,075 | --- | segment |
| Calf | capsule | r = 0,055 | --- | segment |
| Foot | box | 0,12 × 0,03 × 0,05 | (0,07; −0,062; 0) | bindWorld |

Остальные параметры тел одинаковы: трение 0,5; восстановление 0; демпфирование линейное 0,02, угловое 0,3; максимальная линейная скорость 30 м/с; максимальная угловая скорость 30 рад/с.

Линейное демпфирование взято малым, потому что движок применяет его и к свободному падению: с коэффициентом 0,05 падение за 1 с отстаёт от `s = g·t²/2` на 1,65 %, что выходит за допуск 1 % (ТЗ § 12, п. 5); с 0,02 отставание за 1 с --- 0,5 %. На затухание движения это почти не влияет: постоянная времени линейного демпфирования 50 с, движение гасят контакты, трение и угловое демпфирование.

## A.5. Суставы

Пределы --- в градусах от bind pose, в осях § 10.7.

| Соединения | Тип | Пределы |
|---|---|---|
| Pelvis --- LowerSpine, LowerSpine --- Chest | sixDof | сгибание −15…+30; отведение ±15; скручивание ±15 |
| Chest --- Head | sixDof | сгибание ±45; отведение ±40; скручивание ±60 |
| Chest --- UpperArm_L/R | swingTwist | полуугол конуса 130; скручивание ±90 |
| UpperArm --- Forearm_L/R | hinge, `bend="forward"` | −40…+110 |
| Forearm --- Hand_L/R | sixDof | сгибание ±70; отведение ±20; скручивание ±20 |
| Pelvis --- Thigh_L | sixDof | сгибание −15…+110; отведение −20…+40; скручивание ±30 |
| Pelvis --- Thigh_R | sixDof | сгибание −15…+110; отведение −40…+20; скручивание ±30 |
| Thigh --- Calf_L/R | hinge, `bend="backward"` | −15…+140 |
| Calf --- Foot_L/R | sixDof | сгибание −50…+20; отведение ±20; скручивание ±10 |

Пояснения:

- **локоть**: в bind pose согнут на 40° --- предплечье отведено от линии плеча вперёд; −40 --- полное выпрямление, +110 --- сгибание на 150°. Положительное направление --- вперёд, поэтому `bend="forward"`: при сгибании кисть выносится вперёд и приближается к плечу.
- **колено**: в bind pose согнуто на 12,5° --- голень уходит назад от линии бедра; −12,5 --- прямая нога, предел −15 допускает переразгибание примерно на 2,5°; +140 --- сгибание примерно на 152°, пятка идёт к ягодице. Положительное направление --- назад (`bend="backward"`).
- **бедро**: положительное отведение уводит колено влево; для левой ноги это наружу (до +40), для правой --- внутрь (до +20), поэтому пределы зеркальны.
- **голеностоп**: сгибание --- подъём носка (+20), отрицательное --- опускание (−50).

## A.6. Мир

Как в примере § 11.4: гравитация 9,81 м/с²; шаг 1/60 с; два подшага; не более 5 шагов за кадр; пороги стабилизации 0,05 м/с, 0,15 рад/с, 0,005 м, 0,0087 рад за время подтверждения 0,5 с; принудительная стабилизация через 30 с или ниже −100 м.

---

# 28. Изменения версии 1.2

- Спецификация приведена к фактическому состоянию проекта: добавлен раздел § 2.4 (нет анимации и мешей, статическое окружение --- примитивы); хост сцены и стадия обновления описаны в § 5.4 и включены этапом 0 в § 23.
- «Анимация» заменена понятием «источник позы»; в адаптер добавлены отсчёты позы и вычисление скоростей (§ 8.2), в `activate()` --- явная передача скоростей.
- Скорости задаются конечными разностями в центре масс; формула угловой скорости добавлена (§ 10.2).
- Определена рамка тела и преобразование `T_bone_body` (§ 10.4); описана запись позы в `Skeleton` через корневую кость (§ 10.5) и интерполяция для отображения (§ 10.6).
- Введены анатомические оси суставов; пределы отсчитываются от bind pose (§ 10.7, приложение A.5); добавлен шарнир запястья в таблицу соединений.
- Таблица § 9.2 дополнена до всех 75 костей: 16 управляющих и 59 жёстко привязанных.
- `Stable`: автоматический сон движка отключён, тела переводятся в `Static`; экземпляры сталкиваются между собой; добавлена принудительная стабилизация (§ 13.5, § 15.3, § 15.4).
- Профиль: источник значений --- bind pose и антропометрия, проверки при загрузке, ограничение отношения масс (§ 11.3); в приложение A вынесены предварительные значения.
- Jolt: исправлено имя параметра (`DOUBLE_PRECISION`), описан реальный охват двойной точности (§ 2, § 12.4), способ подключения через `FetchContent` и динамический CRT (§ 20.3); указана обязательная последовательность инициализации Jolt 5.7 (§ 12.2) и параметры сборки без предупреждений-ошибок и без GPU-вычислений (§ 20.3).
- Уточнены правила переноса между osgMath и Jolt (§ 2.2).
- `IRagdollScene` сведён к доступу к адаптерам скелетов; регистрация статической геометрии перенесена в менеджер и ограничена примитивами; `MeshShape` выведен из первой версии (§ 5.2, § 6.2, § 13).
- Уточнены семантика сил и импульсов, состояния и время жизни (§ 5.3, § 6.2, § 7.2, § 8.4); добавлены вспомогательные типы (§ 6.4).
- Имена файлов приведены к стилю проекта; в структуру добавлены `joltMath.h`, `joltPhysicsBackend.h`, `ragdollDebugDraw.h`, `scene/Scene.*`; файлы скелета остаются на месте (§ 4).
- Тесты, критерии готовности и ограничения приведены в соответствие с перечисленными изменениями (§ 21, § 24, § 25).
- Документ-пара --- ТЗ v0.3.

---

# 29. Правки редакции 1.2

Внесены при сверке документов друг с другом и с кодом (25.12.2026). Номера разделов не менялись.

- Учтена подсистема анимации (спецификация `Animation_Plugin_v1.0.md`): источник позы в проекте --- не только внешний код приложения, но и `anim::AnimationSource` (§ 2.4); в § 5.4 добавлены замена скелета (`loadSkeleton`, `skeletonGeneration()`) и создание источника позы хостом.
- Файлы скелета перенесены из `source/` в `core/` (§ 2.4, § 4, § 10.5); в структуру добавлены панели редактора, `plugins/animation/` и `tests/gui/`; список тестов приведён к фактическому (§ 4).
- Зафиксированы правило «один скелет --- один экземпляр» (§ 6.2, § 6.3, § 16.4) и общие параметры физического мира менеджера (§ 6.2).
- Интерфейсы приведены к коду: `RagdollManager` (§ 6.2), вспомогательные типы (§ 6.4), `SkeletonAdapter` --- доступ к костям и привязка профиля (§ 8.1, § 8.2); уточнено, что сбрасывает `invalidatePoseCache()` (§ 8.3).
- Тип тазобедренного сустава в таблице § 9.3 приведён к профилю и приложению A.5: ограниченное 3D-вращение с зеркальными пределами отведения (то же --- в ТЗ § 4.2).
- Уточнено распространение определений Jolt на цели, подключённые к нему напрямую (§ 20.3, § 24), и описание цели `ragdoll_tests` (§ 20.3, § 21); в § 20.1 добавлена ссылка на цели подсистемы анимации.
- «Версия 1.0» заменена на «первая версия», чтобы не смешивать с редакцией документа (§ 1.1, § 7.2, § 11.1, § 24).
- (26.12.2026) Подсистема анимации переведена в шаблон (§ 2.4, § 5.4): `Scene::addSkeleton` и загрузка по умолчанию отменены, порядок подмены при замене скелета --- источник, адаптер, скелет. В § 12.2 описаны ёмкости мира и настройки решателя (8 подшагов, 15/8 итераций, аллокатор с запасным malloc); в § 17.1 --- профиль каждого тела для Debug Renderer; в § 20.1 и § 20.3 --- цель `ragdoll_load_tests` и опция `SCENE3D_CTEST_LOAD_TESTS`; § 4 дополнена новыми файлами тестов; § 21.4 и § 22 --- результаты нагрузочных тестов, уточнённая цель производительности и известные ограничения.
- (31.12.2026) Отладочная отрисовка получает геометрию тел по значению (§ 17.1): `debugdraw::BodyGeometry` (`RagdollPanel::bodyGeometry()`) вместо указателей на профили экземпляров, которые повисали после удаления экземпляра в той же фазе виджетов, где собран снимок. Проволочный коллайдер-капсула рисуется по физическому коллайдеру --- от сустава вдоль сегмента, полной длиной с полусферами (раньше --- на полсегмента к родительскому суставу).
