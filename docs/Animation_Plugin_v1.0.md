# Техническая спецификация
# Animation Plugin v1.0

**Проект:** 3dScene
**Подсистема:** Animation — источник позы скелета
**Язык:** C++23
**Статус:** Шаблон. Наполнение подсистемы не определено; реализована только
загрузка скелета (`anim::loadSkeleton`, § 4.6) и показ загруженного скелета
на сцене. Остальные контракты (§ 3, § 4.2–4.5) — каркас с заглушками,
помеченными «TODO шаблона» (состав — § 2.4). Покрыто юнит-тестами
`animation_tests` (загрузка скелета и шаблон) и GUI-тестами `gui_tests`
(хост сцены и панели редактора). Код: `plugins/animation/` (ядро),
`plugins/animation/tests/`, `source/animationPanel.*`, `source/editorPanel.*`
(приложение)
**Документ-пара:** Спецификация GUI «Ragdoll GUI» v1.0 (§ 11 «Вкладка Animation»),
спецификация «Ragdoll Plugin» v1.2 (§ 5.4, § 10, § 16)

Настоящий документ фиксирует архитектуру, модель данных и контракты классов и
функций подсистемы анимации: загрузка структуры скелета и анимаций, выбор
клипа, проигрывание и передача позы в скелет. Контракты записаны как каркас
для будущего наполнения; что из них реализовано — § 2.4, стадии — § 8.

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
  `DrawSkeleton` в `source/scene3d.cpp`).

Зарезервированы каркасом и не реализованы (§ 2.4):

- загрузка файлов анимаций и выбор клипа;
- проигрывание клипа: вычисление поз костей и запись их в `skel::Skeleton`;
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
                                                    ^
                                            AnimationPanel (GUI § 11)
```

---

# 2. Сборка и каталоги

| Цель | Содержимое | Зависимости |
|---|---|---|
| `animation_core` | `plugins/animation/src/`: загрузка скелета, заглушки загрузчика, плеер, источник | `scene3d_core` (osgMath, skeleton.h) |
| `scene3d` (приложение) | `source/animationPanel.h/.cpp`: вкладка «Animation» | `animation_core`, `imgui` |
| `animation_tests` | `plugins/animation/tests/`: загрузка скелета, шаблон | `animation_core`, GTest |
| `gui_tests` | `tests/gui/`: хост сцены и панели редактора (headless ImGui) | исходники приложения, `animation_core`, `ragdoll_plugin`, `imgui`, GTest |

- Опция сборки `SCENE3D_BUILD_ANIMATION` (по умолчанию `ON`); при `OFF`
  вкладка «Animation» рисуется заглушкой (GUI § 1.2), ядро не собирается.
  `AnimationSource` работает через `SkeletonAdapter` плагина Ragdoll: при
  `SCENE3D_BUILD_RAGDOLL = OFF` хост не создаёт источник
  (`Scene::animationSource()` возвращает `nullptr`). Цель `gui_tests`
  собирается только при обеих опциях.
- Открытые заголовки — `plugins/animation/include/animation/`:
  `animationTypes.h`, `animationSkeleton.h`, `animationLoader.h`,
  `animationPlayer.h`, `animationSource.h`. Только osgMath и стандартная библиотека.
- Каталог данных приложения — каталог над каталогом исполняемого файла
  (`build/`): в нём лежат `skeleton.xml` и `plugins/ragdoll/profiles/`.
  Отдельного каталога клипов нет: пока загрузчик не реализован, демонстрационный
  клип `animations/walk_demo.xml` из проекта удалён.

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
| `loadAnimationClip`, `scanAnimationDirectory` (§ 4.2) | заглушка: `false` с текстом «не реализовано», аргументы не меняются |
| запись поз в скелет и `samplePose` (`AnimationSource::update`, `applyAt`) | заглушка: ничего не пишет, `update` возвращает `false` |
| модель данных клипа (§ 3) | каркас: состав полей не определён наполнением |
| вкладка «Animation» (§ 4.5) | секция «Скелет» работает; «Анимации» и «Проигрывание» — заглушки |

Заглушки помечены в коде «TODO шаблона» (или «TODO(анимация)»). Подключение
заглушек к кадру сохранено: панель вызывает `update()` источника до
физического шага (GUI § 11.7), как это будет делать наполнение.

---

# 3. Модель данных

Состав полей ниже — каркас для будущего наполнения; загрузчик клипов не
реализован (§ 2.4).

## 3.1. Кадры и треки

- **Ключевой кадр** — пара (время, значение): для кости — локальная ориентация
  (кватернион относительно родителя, покой = bind-ориентация), для корня —
  мировое смещение (`translation`).
- **Трек кости** — набор кадров одной кости, отсортированный по времени.
- **Трек корня** — единственный; смещения в мировых координатах.
- Интерполяция между кадрами: slerp для ориентаций, линейная для смещений;
  вне диапазона кадров значение крайнего кадра.

## 3.2. Клип

`AnimationClip` — файл анимации: имя (имя файла), номинальный fps, длительность
(максимум времён кадров) и треки. Клип независим от профиля Ragdoll: трек
привязывается к кости скелета по `id` (`Skeleton::bone_names`).

## 3.3. Формат файла (XML)

Формат зафиксирован как каркас; загрузчика нет (§ 4.2).

```xml
<animation version="1" fps="30">
    <root>
        <key time="0.00" tx="0.00" ty="0.00" tz="0.00"/>
        <key time="1.20" tx="0.80" ty="0.00" tz="0.00"/>
    </root>
    <bone id="typeV_Spine">
        <key time="0.00" qx="0.000" qy="0.000" qz="0.000" qw="1.000"/>
        <key time="0.60" qx="0.000" qy="0.000" qz="0.130" qw="0.991"/>
    </bone>
    <!-- … одна секция <bone> на трек … -->
</animation>
```

Правила валидации, которые должен будет выполнять загрузчик: отбрасывать клип
при неизвестном `id` кости, несортированных или дублирующихся временах, пустом
клипе, версии != 1; текст причины — в `error`.

---

# 4. Классы и функции (контракты)

Объявления ниже — каркас; что реализовано — § 2.4. Ядро — в
`plugins/animation/src/`, панель GUI (§ 4.5) — в `source/animationPanel.*`.
Единицы: метры, секунды; углы в кватернионах.

## 4.1. `animationTypes.h`

```cpp
#pragma once

// Модель данных анимации: кадры, треки, клипы (спецификация Animation v1.0 § 3).
// Только osgMath и стандартная библиотека.
//
// Шаблон подсистемы анимации (спецификация § 2.4): состав полей --- каркас для
// будущего наполнения; загрузчик клипов не реализован.
//
// Единицы: метры, секунды; ориентации — кватернионы.

#include <cstddef>
#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

namespace anim
{
    // Ключевой кадр: время и значение (ориентация или смещение).
    struct Keyframe
    {
        double time = 0.0;        // с, от начала клипа
        osg::Quatd rotation{};    // трек кости: локальная ориентация
        osg::Vec3d translation{}; // трек корня: мировое смещение
    };

    // Трек кости: кадры локальных ориентаций одной кости.
    struct BoneTrack
    {
        std::string boneId;            // id кости в Skeleton::bone_names
        std::vector<Keyframe> keys;    // отсортированы по времени
    };

    // Клип — одна секция <root> и набор <bone> файла (§ 3.3).
    struct AnimationClip
    {
        static constexpr size_t npos = static_cast<size_t>(-1);

        std::string name;              // имя файла без расширения
        int fps = 0;                   // номинальная частота кадров
        double duration = 0.0;         // с; максимум времён кадров
        std::vector<BoneTrack> tracks;
        std::vector<Keyframe> root;    // трек корня; пусто — корень неподвижен
    };
} // namespace anim
```

## 4.2. `animationLoader.h`

```cpp
#pragma once

// Загрузка клипов из XML и сканирование каталога клипов (спецификация
// Animation v1.0 § 3.3, § 4.2). Скелет нужен для проверки id костей;
// валидация дерева и времён — здесь.
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено, обе функции возвращают false с текстом «не реализовано».

#include <string>
#include <vector>

#include "animationTypes.h"

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает клип из path. false — клип некорректен, текст в error;
    // clip не меняется. Проверки: версия, id костей против skeleton,
    // сортировка и уникальность времён, непустой клип.
    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error);

    // Списки файлов *.xml в каталоге dir, отсортированные по имени.
    // false — каталог не открылся, текст в error; files не меняется.
    bool scanAnimationDirectory(const std::string& dir,
                                std::vector<std::string>& files,
                                std::string& error);
} // namespace anim
```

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
// определено; загрузка скелета --- единственная реализованная возможность.
// Другого способа загрузить скелет в приложении нет.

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
3. Заглушки: `loadAnimationClip` и `scanAnimationDirectory` возвращают `false`
   с текстом «не реализовано» и не меняют аргументы.
4. `AnimationPlayer`: без клипа время не меняется; транспорт с клипом — `tick`
   идёт со скоростью проигрывания, без loop зажимается на duration, при loop
   идёт по кругу; `seek` зажимает в диапазон; `stop` обнуляет время;
   `evaluate` без треков даёт bind-позу — прямую кинематику по дереву.
5. `AnimationSource`: bind-поза захвачена при создании; `update` и `applyAt`
   ничего не пишут; `resetToBind` восстанавливает ориентации и корень,
   останавливает плеер и сбрасывает отсчёты адаптера.
6. Юнит-тесты `animation_tests` (CTest) покрывают пункты 2–5 — реализованы:
   `plugins/animation/tests/` (`testAnimationSkeleton.cpp`,
   `testAnimationTemplate.cpp`).
7. GUI-тесты `gui_tests` (CTest) покрывают поведение хоста (§ 5.3) и вкладки
   (GUI v1.0 § 11.3, § 11.6) — реализованы: `tests/gui/`.

---

# 7. Вне объёма версии 1.0

- Наполнение шаблона: загрузка клипов, поза по трекам, запись поз и отсчёты
  адаптера, GUI секций «Анимации» и «Проигрывание» (§ 2.4).
- Блендинг и аддитивные анимации, маски костей.
- IK, ретаргетинг на другой скелет, редактор ключевых кадров.
- Выравнивание времени плеера по позе Ragdoll после передачи управления
  (§ 5.2), сжатие клипов, загрузка по сети.
- Автоматическая запись позы в клип (захват с скелета).

---

# 8. Стадии реализации

| Стадия | Содержание | Критерии | Состояние |
|---|---|---|---|
| 0 | Каркас заголовков и целей CMake (`animation_core`, опция сборки) | § 6, п. 1 | выполнено |
| Т | Загрузка скелета (`anim::loadSkeleton`), показ на сцене, секция «Скелет» вкладки, bind-поза | § 6, пп. 2, 5; GUI § 11.3, § 11.8 | выполнено (шаблон) |
| 1 | Загрузчик и поза плеера по трекам | § 6, пп. 3–4 (заменяются критериями наполнения) | отложено: заглушки с TODO |
| 2 | Запись поз `AnimationSource` и интеграция с хостом | § 6, п. 5 (то же) | отложено: каркас |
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
