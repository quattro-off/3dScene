#include "assbinWriter.h"
#include "testUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include <assimp/Importer.hpp>

#include "animation/animationLoader.h"
#include "animation/animationTypes.h"

// Загрузчик клипов (спецификация Animation v1.0 § 4.2, § 6 пп. 3--4): файлы
// *.anim читает Assimp. Реальные клипы набора --- тестовый клип (второй
// аргумент animation_tests) и файлы его каталога; при их отсутствии тесты по
// ним пропускаются. Синтетические assbin-файлы (assbinWriter.h) задают
// раскладку и некорректные данные.

namespace
{
    using anim::AnimationClip;
    using anim::BoneTrack;
    using anim::loadAnimationClip;
    using anim::scanAnimationDirectory;
    using osg::Quatd;
    using osg::Vec3d;
    using test::AnimationData;
    using test::AssbinFormat;
    using test::ChannelData;
    using test::QuatKey;
    using test::TempDirectory;
    using test::TempFile;
    using test::VectorKey;

    // Смещение чанка AISCENE (идентификатор, длина) и счётчика анимаций в нём.
    constexpr size_t sceneChunkOffset = 0x200;
    constexpr size_t sceneAnimationCountOffset = sceneChunkOffset + 8 + 12;

    bool fileExists(const std::string& path)
    {
        std::error_code ec;
        return !path.empty() && std::filesystem::exists(path, ec);
    }

    VectorKey vectorKey(double time, float x, float y, float z) { return VectorKey{time, x, y, z}; }
    QuatKey quatKey(double time, float w, float x, float y, float z) { return QuatKey{time, w, x, y, z}; }

    // Корректная анимация: один канал кости typeV_Spine, по два ключа на поток
    // на тиках 0 и 1 --- длительность 1/30 с, частота ключей 30.
    AnimationData validAnimation()
    {
        ChannelData spine;
        spine.node = "typeV_Spine";
        spine.position = {vectorKey(0.0, 0.1f, 0.2f, 0.3f), vectorKey(1.0, 0.1f, 0.25f, 0.3f)};
        spine.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f),
                          quatKey(1.0, 0.5f, 0.5f, 0.5f, 0.5f)};
        AnimationData animation;
        animation.duration = 1.0;
        animation.channels.push_back(spine);
        return animation;
    }

    ChannelData channel(const std::string& node)
    {
        ChannelData data = validAnimation().channels.front();
        data.node = node;
        return data;
    }

    // Клип-часовой: проверяется, что при отказе clip не меняется.
    AnimationClip sentinelClip()
    {
        BoneTrack track;
        track.boneId = "keep";
        track.position.push_back(anim::PositionKey{0.1, Vec3d(1.0, 2.0, 3.0)});
        AnimationClip clip;
        clip.name = "unchanged";
        clip.fps = 42;
        clip.duration = 7.0;
        clip.skippedChannels = 3;
        clip.tracks.push_back(track);
        return clip;
    }

    bool sameClip(const AnimationClip& a, const AnimationClip& b)
    {
        if (a.name != b.name || a.fps != b.fps || a.duration != b.duration ||
            a.skippedChannels != b.skippedChannels || a.tracks.size() != b.tracks.size())
            return false;
        for (size_t index = 0; index < a.tracks.size(); ++index)
        {
            const BoneTrack& x = a.tracks[index];
            const BoneTrack& y = b.tracks[index];
            if (x.boneId != y.boneId || x.position.size() != y.position.size() ||
                x.rotation.size() != y.rotation.size())
                return false;
            for (size_t key = 0; key < x.position.size(); ++key)
                if (x.position[key].time != y.position[key].time ||
                    x.position[key].translation != y.position[key].translation)
                    return false;
            for (size_t key = 0; key < x.rotation.size(); ++key)
                if (x.rotation[key].time != y.rotation[key].time ||
                    x.rotation[key].rotation != y.rotation[key].rotation)
                    return false;
        }
        return true;
    }

    // loadAnimationClip отклоняет path с текстом expected в ошибке; clip не меняется.
    void expectRejected(const std::string& path, const skel::Skeleton& skeleton,
                        const std::string& expected)
    {
        AnimationClip clip = sentinelClip();
        std::string error = "not cleared";
        EXPECT_FALSE(loadAnimationClip(path, skeleton, clip, error)) << error;
        EXPECT_NE(error.find(expected), std::string::npos) << error;
        EXPECT_TRUE(sameClip(clip, sentinelClip()));
    }

    void expectRejected(const AnimationData& data, const skel::Skeleton& skeleton,
                        const std::string& expected)
    {
        TempFile file(test::buildAssbin(data), ".anim");
        ASSERT_TRUE(fileExists(file.path())) << file.path();
        expectRejected(file.path(), skeleton, expected);
    }

    // Трек клипа по id кости; nullptr --- нет.
    const BoneTrack* trackOf(const AnimationClip& clip, const std::string& boneId)
    {
        for (const BoneTrack& track : clip.tracks)
            if (track.boneId == boneId)
                return &track;
        return nullptr;
    }

    double dot(const Quatd& a, const Quatd& b)
    {
        return a.w() * b.w() + a.x() * b.x() + a.y() * b.y() + a.z() * b.z();
    }

    bool isUnit(const Quatd& q) { return std::abs(q.length() - 1.0) < 1e-9; }
}

TEST(ClipLoaderBuild, AssbinImporterIsCompiledIn)
{
    // Сборочная проверка (§ 2.1): false --- импортёр assbin выключен при конфигурации.
    Assimp::Importer importer;
    EXPECT_TRUE(importer.IsExtensionSupported("assbin"));
}

// --- Файлы каталога данных -------------------------------------------------------------

TEST_F(AnimationFixture, ClipLoaderLoadsStandIdleShort)
{
    if (!fileExists(test::clipPath()))
        GTEST_SKIP() << "эталонный клип не найден: " << test::clipPath();

    AnimationClip clip;
    std::string error = "not cleared";
    ASSERT_TRUE(loadAnimationClip(test::clipPath(), skeleton, clip, error)) << error;
    EXPECT_TRUE(error.empty());

    // § 6, п. 3: имя, частота ключей, длительность, треки всех костей, кроме RootNode.
    EXPECT_EQ(clip.name, "Stand_Idle_Short");
    EXPECT_EQ(clip.fps, 30);
    EXPECT_NEAR(clip.duration, 1.3, 1e-12);
    ASSERT_EQ(clip.tracks.size(), 74u);
    EXPECT_EQ(clip.skippedChannels, 0u);

    // Каналы файла идут по алфавиту, а не по дереву; порядок сохранён.
    std::vector<std::string> ids;
    for (const BoneTrack& track : clip.tracks)
        ids.push_back(track.boneId);
    EXPECT_TRUE(std::is_sorted(ids.begin(), ids.end())) << ids.front() << " ... " << ids.back();

    for (const BoneTrack& track : clip.tracks)
    {
        SCOPED_TRACE(track.boneId);
        EXPECT_NE(skeleton.bone_names.find(track.boneId), skeleton.bone_names.end());
        ASSERT_EQ(track.position.size(), 40u);
        ASSERT_EQ(track.rotation.size(), 40u);

        for (size_t index = 0; index < track.rotation.size(); ++index)
        {
            // Времена 0...1.3 с шагом 1/30 с: тик / 30.
            const double expectedTime = static_cast<double>(index) / 30.0;
            EXPECT_NEAR(track.position[index].time, expectedTime, 1e-12);
            EXPECT_NEAR(track.rotation[index].time, expectedTime, 1e-12);
            EXPECT_TRUE(osg::isFinite(track.position[index].translation));
            EXPECT_TRUE(isUnit(track.rotation[index].rotation));
        }
        // Знаки соседних ключей выровнены: slerp по короткой дуге.
        for (size_t index = 1; index < track.rotation.size(); ++index)
            EXPECT_GE(dot(track.rotation[index - 1].rotation, track.rotation[index].rotation), 0.0);
    }

    // Первый ключ позиции таза: стоячее положение сустава (с точностью float).
    const BoneTrack* pelvis = trackOf(clip, "typeV_Pelvis");
    ASSERT_NE(pelvis, nullptr);
    EXPECT_NEAR(pelvis->position[0].translation.x(), 0.002465, 1e-6);
    EXPECT_NEAR(pelvis->position[0].translation.y(), 0.922058, 1e-6);
    EXPECT_NEAR(pelvis->position[0].translation.z(), 0.000222, 1e-6);

    // Трек находится по boneId независимо от позиции в tracks: у каждой кости
    // скелета, кроме RootNode, трек есть.
    for (const skel::Bone* bone : skeleton.bones)
    {
        const std::string id(bone->get_id().c_str());
        EXPECT_EQ(trackOf(clip, id) != nullptr, id != "RootNode") << id;
    }
}

// --- Синтетические файлы ----------------------------------------------------------------

TEST_F(AnimationFixture, ClipLoaderConvertsKeysAndSkipsForeignChannels)
{
    // Каналы в файле не по алфавиту, между костями --- служебный узел и узел,
    // которого нет в скелете: треки в порядке каналов файла, чужие пропущены.
    AnimationData data;
    data.duration = 2.0;
    ChannelData pelvis;
    pelvis.node = "typeV_Pelvis";
    pelvis.position = {vectorKey(0.0, 1.0f, 0.0f, 0.0f), vectorKey(2.0, 1.0f, 0.5f, 0.0f)};
    pelvis.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f)};
    data.channels = {pelvis, channel("__conn_hand_L"), channel("NotABone"),
                     validAnimation().channels.front()};
    TempFile file(test::buildAssbin(data), ".anim");
    ASSERT_TRUE(fileExists(file.path())) << file.path();

    AnimationClip clip;
    std::string error = "not cleared";
    ASSERT_TRUE(loadAnimationClip(file.path(), skeleton, clip, error)) << error;
    EXPECT_TRUE(error.empty());

    // Имя --- имя файла без расширения; длительность mDuration / mTicksPerSecond.
    EXPECT_EQ(clip.name, std::filesystem::path(file.path()).stem().string());
    EXPECT_DOUBLE_EQ(clip.duration, 2.0 / 30.0);
    ASSERT_EQ(clip.tracks.size(), 2u);
    EXPECT_EQ(clip.skippedChannels, 2u);

    ASSERT_EQ(clip.tracks[0].boneId, "typeV_Pelvis");
    ASSERT_EQ(clip.tracks[1].boneId, "typeV_Spine");
    ASSERT_EQ(clip.tracks[0].position.size(), 2u);
    ASSERT_EQ(clip.tracks[0].rotation.size(), 1u);
    EXPECT_DOUBLE_EQ(clip.tracks[0].position[0].time, 0.0);
    EXPECT_DOUBLE_EQ(clip.tracks[0].position[1].time, 2.0 / 30.0);
    EXPECT_EQ(clip.tracks[0].position[1].translation, Vec3d(1.0, 0.5, 0.0));
    EXPECT_TRUE(test::sameRotation(clip.tracks[0].rotation[0].rotation, Quatd(0.0, 0.0, 0.0, 1.0)));

    // Значения float приведены к double без изменений (сравнение с float-литералами:
    // 0.1f как double не равно 0.1).
    const BoneTrack& spine = clip.tracks[1];
    EXPECT_EQ(spine.position[0].translation, Vec3d(0.1f, 0.2f, 0.3f));
    EXPECT_EQ(spine.position[1].translation, Vec3d(0.1f, 0.25f, 0.3f));
    EXPECT_TRUE(test::sameRotation(spine.rotation[1].rotation, Quatd(0.5, 0.5, 0.5, 0.5)));
}

TEST_F(AnimationFixture, ClipLoaderNormalizesAndAlignsQuaternionSigns)
{
    ChannelData spine;
    spine.node = "typeV_Spine";
    spine.position = {vectorKey(0.0, 0.0f, 0.0f, 0.0f)};
    spine.rotation = {
        quatKey(0.0, 2.0f, 0.0f, 0.0f, 0.0f),      // длина 2: нормируется
        quatKey(1.0, -1.0f, 0.0f, 0.0f, 0.0f),     // противоположный знак: выравнивается
        quatKey(2.0, 0.0f, 1.0f, 0.0f, 0.0f),      // скалярное произведение 0: знак сохраняется
        quatKey(3.0, 0.0f, 0.0f, -1.0f, 0.0f),     // то же для оси Y
    };
    AnimationData data;
    data.duration = 3.0;
    data.channels.push_back(spine);
    TempFile file(test::buildAssbin(data), ".anim");

    AnimationClip clip;
    std::string error;
    ASSERT_TRUE(loadAnimationClip(file.path(), skeleton, clip, error)) << error;
    ASSERT_EQ(clip.tracks.size(), 1u);
    const std::vector<anim::RotationKey>& keys = clip.tracks[0].rotation;
    ASSERT_EQ(keys.size(), 4u);
    EXPECT_EQ(keys[0].rotation, Quatd(0.0, 0.0, 0.0, 1.0));
    EXPECT_EQ(keys[1].rotation, Quatd(0.0, 0.0, 0.0, 1.0));
    EXPECT_EQ(keys[2].rotation, Quatd(1.0, 0.0, 0.0, 0.0));
    EXPECT_EQ(keys[3].rotation, Quatd(0.0, -1.0, 0.0, 0.0));
}

TEST_F(AnimationFixture, ClipLoaderSkipsSecondChannelOfSameBone)
{
    // Кость уже занята другим каналом: остаётся трек первого канала.
    AnimationData data;
    data.duration = 1.0;
    ChannelData second = channel("typeV_Spine");
    second.position = {vectorKey(0.0, 9.0f, 9.0f, 9.0f), vectorKey(1.0, 9.0f, 9.0f, 9.0f)};
    data.channels = {validAnimation().channels.front(), second};
    TempFile file(test::buildAssbin(data), ".anim");

    AnimationClip clip;
    std::string error;
    ASSERT_TRUE(loadAnimationClip(file.path(), skeleton, clip, error)) << error;
    ASSERT_EQ(clip.tracks.size(), 1u);
    EXPECT_EQ(clip.skippedChannels, 1u);
    EXPECT_EQ(clip.tracks[0].position[0].translation, Vec3d(0.1f, 0.2f, 0.3f));
}

TEST_F(AnimationFixture, ClipLoaderComputesKeyFrameRateFromMedianInterval)
{
    // Ключи каждые 1.25 тика при 30 тиках/с: 30 / 1.25 = 24 с^-1; один длинный
    // интервал медиану не сдвигает.
    auto loadFps = [&](const AnimationData& data) {
        TempFile file(test::buildAssbin(data), ".anim");
        AnimationClip clip;
        std::string error;
        EXPECT_TRUE(loadAnimationClip(file.path(), skeleton, clip, error)) << error;
        return clip.fps;
    };

    ChannelData uneven = channel("typeV_Spine");
    uneven.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f), quatKey(1.25, 1.0f, 0.0f, 0.0f, 0.0f),
                       quatKey(2.5, 1.0f, 0.0f, 0.0f, 0.0f), quatKey(3.75, 1.0f, 0.0f, 0.0f, 0.0f),
                       quatKey(8.75, 1.0f, 0.0f, 0.0f, 0.0f)};
    AnimationData data;
    data.duration = 8.75;
    data.channels.push_back(uneven);
    EXPECT_EQ(loadFps(data), 24);

    // Один ключ поворота: интервалов нет --- 0.
    ChannelData single = channel("typeV_Spine");
    single.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f)};
    data.duration = 0.0;
    data.channels = {single};
    EXPECT_EQ(loadFps(data), 0);

    // Интервалы двух треков --- в одном пуле: медиана {1, 2} = 1.5, 30 / 1.5 = 20.
    ChannelData slow = channel("typeV_Pelvis");
    slow.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f), quatKey(2.0, 1.0f, 0.0f, 0.0f, 0.0f)};
    data.duration = 2.0;
    data.channels = {validAnimation().channels.front(), slow};
    EXPECT_EQ(loadFps(data), 20);
}

// --- Отказы -------------------------------------------------------------------------------

TEST_F(AnimationFixture, ClipLoaderRejectsEmptyPathAndMissingSkeleton)
{
    expectRejected("", skeleton, "не задан путь к файлу анимации");

    skel::Skeleton empty;
    expectRejected(test::clipPath(), empty, "скелет не загружен");
}

TEST_F(AnimationFixture, ClipLoaderRejectsMissingAndForeignFiles)
{
    // Отсутствующий файл и не-assbin-файл (COLLADA skeleton.xml): ошибка
    // чтения с текстом Assimp.
    expectRejected("no/such/clip.anim", skeleton, "не удалось загрузить анимацию: no/such/clip.anim");
    expectRejected(std::string(test::skeletonPath().c_str()), skeleton, "не удалось загрузить анимацию");
}

TEST_F(AnimationFixture, ClipLoaderRejectsCorruptedAssbin)
{
    // Только заголовок, без чанков.
    {
        const std::string valid = test::buildAssbin(validAnimation());
        TempFile file(valid.substr(0, 0x200), ".anim");
        expectRejected(file.path(), skeleton, "не удалось загрузить анимацию");
    }
    // Версия формата 2.0.
    {
        AssbinFormat format;
        format.versionMajor = 2;
        TempFile file(test::buildAssbin(validAnimation(), format), ".anim");
        expectRejected(file.path(), skeleton, "не удалось загрузить анимацию");
    }
    // Неверный идентификатор первого чанка.
    {
        std::string bytes = test::buildAssbin(validAnimation());
        bytes[sceneChunkOffset] = '\0';
        TempFile file(bytes, ".anim");
        expectRejected(file.path(), skeleton, "не удалось загрузить анимацию");
    }
    // Нет корневого узла: чанк анимации читается как узел.
    {
        AssbinFormat format;
        format.rootNode = false;
        TempFile file(test::buildAssbin(validAnimation(), format), ".anim");
        expectRejected(file.path(), skeleton, "не удалось загрузить анимацию");
    }
    // Обрыв в ключах.
    {
        TempFile file(test::buildAssbin(validAnimation()).substr(0, 0x200 + 120), ".anim");
        expectRejected(file.path(), skeleton, "не удалось загрузить анимацию");
    }
}

TEST_F(AnimationFixture, ClipLoaderRejectsWrongAnimationCount)
{
    // Файл без анимаций: счётчик анимаций сцены обнулён.
    {
        std::string bytes = test::buildAssbin(validAnimation());
        std::memset(bytes.data() + sceneAnimationCountOffset, 0, 4);
        TempFile file(bytes, ".anim");
        expectRejected(file.path(), skeleton, "файл не содержит анимаций: " + file.path());
    }
    // Две анимации «Take 001».
    {
        TempFile file(test::buildAssbin(std::vector<AnimationData>{validAnimation(), validAnimation()}), ".anim");
        expectRejected(file.path(), skeleton, "файл содержит несколько анимаций (2), ожидается одна: " + file.path());
    }
}

TEST_F(AnimationFixture, ClipLoaderRejectsBadTickRate)
{
    for (const double ticksPerSecond : {0.0, -30.0,
                                        std::numeric_limits<double>::quiet_NaN(),
                                        std::numeric_limits<double>::infinity()})
    {
        SCOPED_TRACE(ticksPerSecond);
        AnimationData data = validAnimation();
        data.ticksPerSecond = ticksPerSecond;
        TempFile file(test::buildAssbin(data), ".anim");
        expectRejected(file.path(), skeleton,
                       "анимация некорректна: " + file.path() + " (частота тиков некорректна)");
    }
}

TEST_F(AnimationFixture, ClipLoaderRejectsBadDuration)
{
    // Отрицательная длительность: Assimp заменяет значение -1 («не задана»)
    // длительностью по ключам (ScenePreprocessor), до загрузчика доходят
    // прочие отрицательные и нечисловые значения.
    for (const double duration : {-2.0, std::numeric_limits<double>::quiet_NaN(),
                                  -std::numeric_limits<double>::infinity()})
    {
        SCOPED_TRACE(duration);
        AnimationData data = validAnimation();
        data.duration = duration;
        TempFile file(test::buildAssbin(data), ".anim");
        expectRejected(file.path(), skeleton,
                       "анимация некорректна: " + file.path() + " (длительность некорректна)");
    }
}

TEST_F(AnimationFixture, ClipLoaderRejectsAnimationWithoutChannels)
{
    AnimationData data;
    data.channels.clear();
    TempFile file(test::buildAssbin(data), ".anim");
    expectRejected(file.path(), skeleton,
                   "анимация некорректна: " + file.path() + " (нет каналов)");
}

TEST_F(AnimationFixture, ClipLoaderRejectsChannelWithoutKeys)
{
    ChannelData empty = channel("typeV_Spine");
    empty.position.clear();
    empty.rotation.clear();
    AnimationData data;
    data.channels = {empty};
    expectRejected(data, skeleton, "(канал typeV_Spine без ключей)");
}

TEST_F(AnimationFixture, ClipLoaderRejectsNonIncreasingKeyTimes)
{
    // Позиции: повтор времени; повороты: время убывает; нечисловое время.
    {
        AnimationData data = validAnimation();
        data.channels[0].position[1].time = 0.0;
        expectRejected(data, skeleton, "(канал typeV_Spine: время ключей не возрастает)");
    }
    {
        AnimationData data = validAnimation();
        data.channels[0].rotation[1].time = -1.0;
        expectRejected(data, skeleton, "(канал typeV_Spine: время ключей не возрастает)");
    }
    {
        AnimationData data = validAnimation();
        data.channels[0].rotation[1].time = std::numeric_limits<double>::quiet_NaN();
        expectRejected(data, skeleton, "(канал typeV_Spine: время ключей не возрастает)");
    }
}

TEST_F(AnimationFixture, ClipLoaderRejectsNonNumericValues)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    {
        AnimationData data = validAnimation();
        data.channels[0].position[0].x = nan;
        expectRejected(data, skeleton, "(канал typeV_Spine: нечисловое значение)");
    }
    {
        AnimationData data = validAnimation();
        data.channels[0].position[1].y = inf;
        expectRejected(data, skeleton, "(канал typeV_Spine: нечисловое значение)");
    }
    {
        // Кватернион нулевой длины.
        AnimationData data = validAnimation();
        data.channels[0].rotation[1] = quatKey(1.0, 0.0f, 0.0f, 0.0f, 0.0f);
        expectRejected(data, skeleton, "(канал typeV_Spine: нечисловое значение)");
    }
    {
        AnimationData data = validAnimation();
        data.channels[0].rotation[0].z = nan;
        expectRejected(data, skeleton, "(канал typeV_Spine: нечисловое значение)");
    }
}

TEST_F(AnimationFixture, ClipLoaderValidatesServiceNodeChannelsBeforeSkipping)
{
    // Проверки каналов --- до пропуска чужих имён: некорректный канал
    // служебного узла --- ошибка.
    ChannelData conn = channel("__conn_hand_L");
    conn.rotation = {quatKey(0.0, 1.0f, 0.0f, 0.0f, 0.0f), quatKey(1.0, 0.0f, 0.0f, 0.0f, 0.0f)};
    AnimationData data = validAnimation();
    data.channels.push_back(conn);
    expectRejected(data, skeleton, "(канал __conn_hand_L: нечисловое значение)");
}

TEST_F(AnimationFixture, ClipLoaderRejectsClipWithoutBoneChannels)
{
    AnimationData data;
    data.channels = {channel("__conn_hand_L"), channel("NotABone")};
    TempFile file(test::buildAssbin(data), ".anim");
    expectRejected(file.path(), skeleton,
                   "анимация некорректна: " + file.path() + " (нет каналов для костей скелета)");
}

// --- Каталог клипов ------------------------------------------------------------------------

TEST(AnimationDirectoryScan, ListsAnimFilesSortedByName)
{
    TempDirectory dir;
    dir.makeFile("a.anim");
    dir.makeFile("b.ANIM");
    dir.makeFile("c.xml");
    dir.makeFile("d.ANiM");
    dir.makeDirectory("sub");
    dir.makeFile("sub/e.anim");

    std::vector<std::string> files{"old"};
    std::string error = "not cleared";
    ASSERT_TRUE(scanAnimationDirectory(dir.path(), files, error)) << error;
    EXPECT_TRUE(error.empty());

    // Регулярные файлы *.anim без учёта регистра, полный путь dir / имя, по
    // имени; подкаталог не обходится.
    ASSERT_EQ(files.size(), 3u);
    EXPECT_EQ(files[0], dir.file("a.anim"));
    EXPECT_EQ(files[1], dir.file("b.ANIM"));
    EXPECT_EQ(files[2], dir.file("d.ANiM"));
}

TEST(AnimationDirectoryScan, EmptyDirectoryGivesEmptyList)
{
    TempDirectory dir;
    std::vector<std::string> files{"old"};
    std::string error = "not cleared";
    ASSERT_TRUE(scanAnimationDirectory(dir.path(), files, error)) << error;
    EXPECT_TRUE(error.empty());
    EXPECT_TRUE(files.empty());
}

TEST(AnimationDirectoryScan, MissingDirectoryKeepsFiles)
{
    TempDirectory dir;
    const std::string missing = dir.file("no_such_dir");
    std::vector<std::string> files{"keep"};
    std::string error;
    EXPECT_FALSE(scanAnimationDirectory(missing, files, error));
    EXPECT_NE(error.find("не удалось открыть каталог анимаций: " + missing), std::string::npos) << error;
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files.front(), "keep");
}

TEST(AnimationDirectoryScan, FileInsteadOfDirectoryIsAnError)
{
    TempDirectory dir;
    dir.makeFile("clip.anim");
    std::vector<std::string> files{"keep"};
    std::string error;
    EXPECT_FALSE(scanAnimationDirectory(dir.file("clip.anim"), files, error));
    EXPECT_NE(error.find("не удалось открыть каталог анимаций: "), std::string::npos) << error;
    EXPECT_EQ(files, (std::vector<std::string>{"keep"}));
}
