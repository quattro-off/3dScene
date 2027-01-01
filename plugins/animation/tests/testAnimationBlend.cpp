#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "animation/animationBlend.h"
#include "animation/animationLoader.h"
#include "animation/animationTypes.h"

// Загрузчик бленд-спейсов (спецификация Animation v1.0 § 3.4, § 4.7): файлы
// *.lua каталога клипов. Реальный файл — bs_move_simple.lua (третий аргумент
// animation_tests); синтетические повторяют раскладку набора LockOn: 1D, 2D,
// gesture, комментарии, табуляция с пробелами вперемешку, {x =-45 без пробела.

namespace
{
    using anim::BlendSpace;
    using anim::BlendType;
    using anim::loadBlendSpace;
    using osg::Vec3d;
    using test::TempFile;

    // 2D-бленд с главным движением — раскладка bs_move_simple.lua набора.
    const std::string kMoveSimple = R"lua(local blend_space =
{
    name = 'bs_move_simple',
    type = '2D',
    loop = true,
    x_axis = {name = 'direction', default_value = 0},
    y_axis = {name = 'speed', default_value = 0},

	{x = 0,     y = 0, animation = 'Idle'},
    {x = 45,    y = 0, animation = 'Idle'},  -- наискось вперёд
	{x =-45,   y = 0, animation = 'Idle'},
    {x = 180,   y = 0, animation = 'Idle'},
	{x = -180,  y = 0, animation = 'Idle'},
    {x = 0,     y = 50, animation = 'Walk_F_Loop'},
	{x = 135,   y = 50, animation = 'Walk_BL_BkPd_Loop'},
    {x = -45.5, y = 75.25, animation = 'Jog_F_Loop_Slow'},

    principal_motion =
    {
        params = {'root_distance'},
        fun = function (param)
            return TranslationMatrix(param, 0, 0);
        end,
    },
};
global_blend_space = blend_space;
return blend_space;)lua";

    // Блок principal_motion файла kMoveSimple целиком.
    const std::string kMotionBlock =
        "    principal_motion =\n"
        "    {\n"
        "        params = {'root_distance'},\n"
        "        fun = function (param)\n"
        "            return TranslationMatrix(param, 0, 0);\n"
        "        end,\n"
        "    },\n";

    // 1D-бленд без главного движения — раскладка bs_stand_turn.lua набора.
    const std::string kStandTurn = R"lua(local blend_space =
{
    name = 'bs_stand_turn',
    type = '1D',
    loop = false,

    x_axis = {name = 'turn_angle', default_value = 0},
    y_axis = {name = '', default_value = 0},

    {x = -180, y = 0, animation = 'Stand_Turning_R_180'},
    {x = -15,  y = 0, animation = 'Stand_Turning_R_15'},
    {x = 0,    y = 0, animation = 'Stand_Idle_Short'},
    {x = 15,   y = 0, animation = 'Stand_Turning_L_15'},
    {x = 180,  y = 0, animation = 'Stand_Turning_L_180'},

};
global_blend_space = blend_space;
return blend_space;)lua";

    // Gesture-бленд с двумя осями — раскладка offset_stand_aim.lua набора:
    // базовая анимация первая, углы нецелые.
    const std::string kStandAim = R"lua(local blend_space =
{
    name = 'offset_stand_aim',
    type = 'gesture',
    loop = false,
    x_axis = {name = 'vertical', default_value = 0},
    y_axis = {name = 'horizontal', default_value = 0},

	{x = 0,    y = 0, 	animation = 'W2_Stand_Aim_Point_Center'},-- base anim always first

	{x = 88.43, y = 0, 	animation = 'W2_Stand_Aim_Point_U90'},
	{x = 48,    y = 0, 	animation = 'W2_Stand_Aim_Point_U45'},
	{x =-45.42, y = 0, 	animation = 'W2_Stand_Aim_Point_D45'},

	{x = 0,  y =  45, 	animation = 'W2_Stand_Aim_Point_L45'},
	{x = 45, y = -90, 	animation = 'W2_Stand_Aim_Point_RU45'},

    principal_motion =
    {
        params = {'root_distance'},
        fun = function (param)
            return TranslationMatrix(param, 0, 0);
        end,
    },
};
global_blend_space = blend_space;
return blend_space;)lua";

    // Текст с заменённой первой встречей from (для порчи полей).
    std::string replaced(std::string text, const std::string& from, const std::string& to)
    {
        const size_t at = text.find(from);
        EXPECT_NE(at, std::string::npos) << "в тестовом тексте нет: " << from;
        return at == std::string::npos ? text : text.replace(at, from.size(), to);
    }

    // Бленд-часовой: проверяется, что при отказе blend не меняется.
    BlendSpace sentinelBlend()
    {
        BlendSpace blend;
        blend.name = "unchanged";
        blend.fileName = "keep";
        blend.type = BlendType::Gesture;
        blend.loop = true;
        blend.xAxis = {"x", 1.0};
        blend.yAxis = {"y", 2.0};
        blend.samples = {{1.0, 2.0, "a"}, {3.0, 4.0, "b"}};
        blend.hasPrincipalMotion = true;
        blend.principalMotion = {"p", Vec3d(0.0, 1.0, 0.0), Vec3d(5.0, 0.0, 0.0)};
        return blend;
    }

    bool sameBlend(const BlendSpace& a, const BlendSpace& b)
    {
        if (a.name != b.name || a.fileName != b.fileName || a.type != b.type || a.loop != b.loop ||
            a.xAxis.name != b.xAxis.name || a.xAxis.defaultValue != b.xAxis.defaultValue ||
            a.yAxis.name != b.yAxis.name || a.yAxis.defaultValue != b.yAxis.defaultValue ||
            a.hasPrincipalMotion != b.hasPrincipalMotion || a.samples.size() != b.samples.size())
            return false;
        if (a.hasPrincipalMotion &&
            (a.principalMotion.parameter != b.principalMotion.parameter ||
             a.principalMotion.direction != b.principalMotion.direction ||
             a.principalMotion.offset != b.principalMotion.offset))
            return false;
        for (size_t index = 0; index < a.samples.size(); ++index)
            if (a.samples[index].x != b.samples[index].x || a.samples[index].y != b.samples[index].y ||
                a.samples[index].animation != b.samples[index].animation)
                return false;
        return true;
    }

    // loadBlendSpace отклоняет текст text с подстрокой expected в ошибке; blend не меняется.
    void expectRejected(const std::string& text, const std::string& expected)
    {
        SCOPED_TRACE("ожидается: " + expected);
        TempFile file(text, ".lua");
        BlendSpace blend = sentinelBlend();
        std::string error = "not cleared";
        EXPECT_FALSE(loadBlendSpace(file.path(), blend, error)) << error;
        EXPECT_NE(error.find(expected), std::string::npos) << error;
        EXPECT_TRUE(sameBlend(blend, sentinelBlend()));
    }

    bool fileExists(const std::string& path)
    {
        std::error_code ec;
        return !path.empty() && std::filesystem::exists(path, ec);
    }
}

// --- Синтетические файлы -------------------------------------------------------------

TEST(BlendLoader, ReadsTwoDimensionalBlend)
{
    TempFile file(kMoveSimple, ".lua");
    BlendSpace blend;
    std::string error = "not cleared";
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;
    EXPECT_TRUE(error.empty());

    // Поля файла; fileName — ствол пути.
    EXPECT_EQ(blend.name, "bs_move_simple");
    EXPECT_EQ(blend.fileName, std::filesystem::path(file.path()).stem().string());
    EXPECT_EQ(blend.type, BlendType::TwoD);
    EXPECT_TRUE(blend.loop);
    EXPECT_EQ(blend.xAxis.name, "direction");
    EXPECT_DOUBLE_EQ(blend.xAxis.defaultValue, 0.0);
    EXPECT_EQ(blend.yAxis.name, "speed");
    EXPECT_DOUBLE_EQ(blend.yAxis.defaultValue, 0.0);
    EXPECT_EQ(blend.axisCount(), 2);

    // Узлы в порядке файла: табуляция, пробелы и «x =-45» без пробела читаются
    // одинаково, дробные — как в файле.
    ASSERT_EQ(blend.samples.size(), 8u);
    const double x[8] = {0.0, 45.0, -45.0, 180.0, -180.0, 0.0, 135.0, -45.5};
    const double y[8] = {0.0, 0.0, 0.0, 0.0, 0.0, 50.0, 50.0, 75.25};
    const char* animation[8] = {"Idle", "Idle", "Idle", "Idle", "Idle",
                                "Walk_F_Loop", "Walk_BL_BkPd_Loop", "Jog_F_Loop_Slow"};
    for (size_t index = 0; index < 8; ++index)
    {
        SCOPED_TRACE(index);
        EXPECT_DOUBLE_EQ(blend.samples[index].x, x[index]);
        EXPECT_DOUBLE_EQ(blend.samples[index].y, y[index]);
        EXPECT_EQ(blend.samples[index].animation, animation[index]);
    }

    // Главное движение: сдвиг по X на значение параметра root_distance.
    ASSERT_TRUE(blend.hasPrincipalMotion);
    EXPECT_EQ(blend.principalMotion.parameter, "root_distance");
    EXPECT_EQ(blend.principalMotion.direction, Vec3d(1.0, 0.0, 0.0));
    EXPECT_EQ(blend.principalMotion.offset, Vec3d(0.0, 0.0, 0.0));
}

TEST(BlendLoader, ReadsOneDimensionalBlend)
{
    TempFile file(kStandTurn, ".lua");
    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;

    // Ось y без имени не считается; главного движения нет.
    EXPECT_EQ(blend.type, BlendType::OneD);
    EXPECT_FALSE(blend.loop);
    EXPECT_EQ(blend.xAxis.name, "turn_angle");
    EXPECT_TRUE(blend.yAxis.name.empty());
    EXPECT_EQ(blend.axisCount(), 1);
    EXPECT_FALSE(blend.hasPrincipalMotion);
    ASSERT_EQ(blend.samples.size(), 5u);
    EXPECT_DOUBLE_EQ(blend.samples.front().x, -180.0);
    EXPECT_EQ(blend.samples.front().animation, "Stand_Turning_R_180");
    EXPECT_EQ(blend.samples[2].animation, "Stand_Idle_Short");
    for (const anim::BlendSample& sample : blend.samples)
        EXPECT_DOUBLE_EQ(sample.y, 0.0);
}

TEST(BlendLoader, ReadsGestureBlend)
{
    TempFile file(kStandAim, ".lua");
    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;

    EXPECT_EQ(blend.type, BlendType::Gesture);
    EXPECT_FALSE(blend.loop);
    EXPECT_EQ(blend.xAxis.name, "vertical");
    EXPECT_EQ(blend.yAxis.name, "horizontal");
    EXPECT_EQ(blend.axisCount(), 2);

    // Базовая анимация — первый узел; нецелые углы читаются точно по записи файла.
    ASSERT_EQ(blend.samples.size(), 6u);
    EXPECT_EQ(blend.samples[0].animation, "W2_Stand_Aim_Point_Center");
    EXPECT_DOUBLE_EQ(blend.samples[1].x, 88.43);
    EXPECT_DOUBLE_EQ(blend.samples[3].x, -45.42);
    EXPECT_DOUBLE_EQ(blend.samples[5].y, -90.0);
    EXPECT_TRUE(blend.hasPrincipalMotion);
    EXPECT_EQ(blend.principalMotion.direction, Vec3d(1.0, 0.0, 0.0));
}

TEST(BlendLoader, ReadsLuaSyntaxVariants)
{
    // Без local, с BOM, разделители «;», двойные кавычки и escape, показатель,
    // шестнадцатеричная запись, длинный комментарий с фигурными скобками,
    // повторное name (как в Lua — последнее), лишние поля пропускаются,
    // отсутствующие loop и default_value — false и 0.
    const std::string text =
        "\xEF\xBB\xBF"
        "blend_space =\r\n"
        "{\r\n"
        "    --[[ header { skipped } ]]\r\n"
        "    name = \"bs_quoted\\'s\"; name = 'bs_last'; type = '2D'; weight = 0.5;\r\n"
        "    x_axis = {name = 'speed'};\r\n"
        "    y_axis = {name = 'direction', default_value = 1e2, bounds = {0, 180}};\r\n"
        "    {x = 0x10, y = 2, animation = \"A\\nB\"};\r\n"
        "    {x = 0, y = -2.5e-1, animation = 'C'},\r\n"
        "};\r\n"
        "return blend_space;\r\n";
    TempFile file(text, ".lua");

    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;

    EXPECT_EQ(blend.name, "bs_last");
    EXPECT_EQ(blend.type, BlendType::TwoD);
    EXPECT_FALSE(blend.loop);
    EXPECT_EQ(blend.xAxis.name, "speed");
    EXPECT_DOUBLE_EQ(blend.xAxis.defaultValue, 0.0);
    EXPECT_EQ(blend.yAxis.name, "direction");
    EXPECT_DOUBLE_EQ(blend.yAxis.defaultValue, 100.0);
    ASSERT_EQ(blend.samples.size(), 2u);
    EXPECT_DOUBLE_EQ(blend.samples[0].x, 16.0);
    EXPECT_EQ(blend.samples[0].animation, "A\nB");
    EXPECT_DOUBLE_EQ(blend.samples[1].y, -0.25);
    EXPECT_FALSE(blend.hasPrincipalMotion);
}

TEST(BlendLoader, RecognizesPrincipalMotionByFormalParameter)
{
    // Параметр сдвига — формальный параметр функции, любое имя; слоты сдвига и
    // постоянные слагаемые читаются из аргументов.
    struct Variant
    {
        const char* fun;
        Vec3d direction;
        Vec3d offset;
    };
    const Variant variants[] = {
        {"fun = function (root_distance) return TranslationMatrix(root_distance, 0, 0) end", Vec3d(1, 0, 0), Vec3d(0, 0, 0)},
        {"fun = function (p) return TranslationMatrix(0, p, 0); end", Vec3d(0, 1, 0), Vec3d(0, 0, 0)},
        {"fun = function (p) return TranslationMatrix(0, 0, p); end", Vec3d(0, 0, 1), Vec3d(0, 0, 0)},
        {"fun = function (p) return TranslationMatrix(p, 1.5, -2); end", Vec3d(1, 0, 0), Vec3d(0, 1.5, -2)},
        {"fun = function (p) return TranslationMatrix(-3, p); end", Vec3d(0, 1, 0), Vec3d(-3, 0, 0)},
        {"fun = function (p) return TranslationMatrix(p); end", Vec3d(1, 0, 0), Vec3d(0, 0, 0)},
    };
    for (const Variant& variant : variants)
    {
        SCOPED_TRACE(variant.fun);
        const std::string text = replaced(kMoveSimple,
            "fun = function (param)\n            return TranslationMatrix(param, 0, 0);\n        end",
            variant.fun);
        TempFile file(text, ".lua");
        BlendSpace blend;
        std::string error;
        ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;
        ASSERT_TRUE(blend.hasPrincipalMotion);
        EXPECT_EQ(blend.principalMotion.parameter, "root_distance");
        EXPECT_EQ(blend.principalMotion.direction, variant.direction);
        EXPECT_EQ(blend.principalMotion.offset, variant.offset);
    }
}

// --- Отказы -------------------------------------------------------------------------

TEST(BlendLoader, RejectsUnsupportedPrincipalMotion)
{
    // Функция не TranslationMatrix, тело сложнее одного return, параметр не
    // входит в сдвиг или входит дважды, аргумент не параметр и не число.
    expectRejected(replaced(kMoveSimple, "return TranslationMatrix(param, 0, 0);", "return RotationMatrix(param);"),
                   "principal_motion.fun: функция RotationMatrix не поддерживается");
    expectRejected(replaced(kMoveSimple, "return TranslationMatrix(param, 0, 0);",
                            "local m = TranslationMatrix(param, 0, 0) return m;"),
                   "principal_motion.fun:");
    expectRejected(replaced(kMoveSimple, "TranslationMatrix(param, 0, 0)", "TranslationMatrix(0, 0, 0)"),
                   "должен входить в сдвиг ровно один раз");
    expectRejected(replaced(kMoveSimple, "TranslationMatrix(param, 0, 0)", "TranslationMatrix(param, param, 0)"),
                   "должен входить в сдвиг ровно один раз");
    expectRejected(replaced(kMoveSimple, "TranslationMatrix(param, 0, 0)", "TranslationMatrix(param, speed, 0)"),
                   "аргумент 2 TranslationMatrix: ожидался param или число");

    // params: не один строковый параметр.
    expectRejected(replaced(kMoveSimple, "params = {'root_distance'}", "params = {}"),
                   "principal_motion.params: ожидался один параметр");
    expectRejected(replaced(kMoveSimple, "params = {'root_distance'}", "params = {'a', 'b'}"),
                   "principal_motion.params: ожидался один параметр");
    expectRejected(replaced(kMoveSimple, "params = {'root_distance'}", "params = {''}"),
                   "principal_motion.params: ожидался один параметр");
    expectRejected(replaced(kMoveSimple, "params = {'root_distance'}", "params = 'root_distance'"),
                   "principal_motion.params: ожидался один параметр");
    expectRejected(replaced(kMoveSimple, "        params = {'root_distance'},\n", ""),
                   "principal_motion.params: ожидался один параметр");
    expectRejected(replaced(kMoveSimple, "        fun = function (param)\n            return TranslationMatrix(param, 0, 0);\n        end,\n", ""),
                   "principal_motion.fun: ожидалась функция");
    expectRejected(replaced(kMoveSimple, "fun = function (param)\n            return TranslationMatrix(param, 0, 0);\n        end",
                            "fun = 'identity'"),
                   "principal_motion.fun: ожидалась функция");
    expectRejected(replaced(kMoveSimple, kMotionBlock, "    principal_motion = 'x',\n"),
                   "principal_motion: ожидалась таблица");
}

TEST(BlendLoader, RejectsMissingFiles)
{
    BlendSpace blend = sentinelBlend();
    std::string error;
    EXPECT_FALSE(loadBlendSpace("", blend, error));
    EXPECT_EQ(error, "не задан путь к файлу бленд-спейса");
    EXPECT_TRUE(sameBlend(blend, sentinelBlend()));

    error = "not cleared";
    EXPECT_FALSE(loadBlendSpace("no/such/blend.lua", blend, error));
    EXPECT_NE(error.find("не удалось прочитать файл бленд-спейса: no/such/blend.lua (файл не найден)"),
              std::string::npos) << error;
    EXPECT_TRUE(sameBlend(blend, sentinelBlend()));

    // Каталог вместо файла.
    error = "not cleared";
    EXPECT_FALSE(loadBlendSpace(std::filesystem::temp_directory_path().string(), blend, error));
    EXPECT_NE(error.find("не удалось прочитать файл бленд-спейса"), std::string::npos) << error;
    EXPECT_TRUE(sameBlend(blend, sentinelBlend()));
}

TEST(BlendLoader, RejectsLuaSyntaxErrors)
{
    expectRejected("", "строка 1: ожидалось «имя = { ... }»");
    expectRejected("return 1;", "строка 1: ожидался «=» после имени");
    expectRejected("local blend_space = 42;", "строка 1: ожидалась таблица «{ ... }»");
    // Незакрытая строка: ошибка на строке 11, где строка начата.
    expectRejected(replaced(kStandTurn, "animation = 'Stand_Turning_R_15'}", "animation = 'Stand_Turning_R_15"),
                   "строка 11: незакрытая строка");
    // Обрыв файла внутри таблицы.
    expectRejected(kStandTurn.substr(0, kStandTurn.find("};")), "неожиданный конец файла: незакрытая таблица «{»");
    // Пропущена запятая между узлами.
    expectRejected(replaced(kStandTurn, "animation = 'Stand_Turning_R_15'},\n", "animation = 'Stand_Turning_R_15'}\n"),
                   "ожидался «,» или «}» после поля таблицы");
    expectRejected(replaced(kStandTurn, "{x = -15,", "{x = minus15,"), "ожидалось значение, получено «minus15»");
    expectRejected(replaced(kStandTurn, "x = 0,", "x = other_table,"), "ожидалось значение, получено «other_table»");
    expectRejected(replaced(kStandTurn, "x = 0,", "['x'] = 0,"), "поле с ключом в квадратных скобках не поддерживается");
    expectRejected(replaced(kStandTurn, "{x = -15,", "{x = -,"),
                   "строка 11: ожидалось число после «-»");
}

TEST(BlendLoader, RejectsMalformedContent)
{
    // Обязательные поля.
    expectRejected(replaced(kStandTurn, "    name = 'bs_stand_turn',\n", ""), "нет поля name");
    expectRejected(replaced(kStandTurn, "name = 'bs_stand_turn',", "name = '',"), "поле name: ожидалась непустая строка");
    expectRejected(replaced(kStandTurn, "name = 'bs_stand_turn',", "name = 7,"), "поле name: ожидалась непустая строка");
    expectRejected(replaced(kStandTurn, "    type = '1D',\n", ""), "нет поля type");
    expectRejected(replaced(kStandTurn, "type = '1D',", "type = '3D',"), "неизвестное значение '3D'");
    expectRejected(replaced(kStandTurn, "type = '1D',", "type = 1,"), "поле type: ожидалась строка");
    expectRejected(replaced(kStandTurn, "loop = false,", "loop = 'yes',"), "поле loop: ожидалось true или false");
    expectRejected(replaced(kStandTurn, "    x_axis = {name = 'turn_angle', default_value = 0},\n", ""), "нет поля x_axis");
    expectRejected(replaced(kStandTurn, "    y_axis = {name = '', default_value = 0},\n", ""), "нет поля y_axis");
    expectRejected(replaced(kStandTurn, "x_axis = {name = 'turn_angle', default_value = 0},", "x_axis = 'turn_angle',"),
                   "поле x_axis: ожидалась таблица");
    expectRejected(replaced(kStandTurn, "default_value = 0},", "default_value = '0'},"),
                   "поле x_axis.default_value: ожидалось число");
    expectRejected(replaced(kStandTurn, "x_axis = {name = 'turn_angle',", "x_axis = {name = 5,"),
                   "поле x_axis.name: ожидалась строка");
    expectRejected(replaced(kStandTurn, "x_axis = {name = 'turn_angle',", "x_axis = {name = '',"),
                   "нет ни одной оси с именем");

    // Узлы.
    const std::string samples =
        "    {x = -180, y = 0, animation = 'Stand_Turning_R_180'},\n"
        "    {x = -15,  y = 0, animation = 'Stand_Turning_R_15'},\n"
        "    {x = 0,    y = 0, animation = 'Stand_Idle_Short'},\n"
        "    {x = 15,   y = 0, animation = 'Stand_Turning_L_15'},\n"
        "    {x = 180,  y = 0, animation = 'Stand_Turning_L_180'},\n";
    expectRejected(replaced(kStandTurn, samples, ""), "нет узлов");
    expectRejected(replaced(kStandTurn, "{x = -15,  y = 0, animation = 'Stand_Turning_R_15'},", "'Stand_Turning_R_15',"),
                   "узел: ожидалась таблица");
    expectRejected(replaced(kStandTurn, "{x = -15,  y = 0,", "{y = 0,"), "узел: поле x: ожидалось число");
    expectRejected(replaced(kStandTurn, "{x = -15,  y = 0,", "{x = -15,"), "узел: поле y: ожидалось число");
    expectRejected(replaced(kStandTurn, "{x = -15,  y = 0,", "{x = '-15', y = 0,"), "узел: поле x: ожидалось число");
    expectRejected(replaced(kStandTurn, "{x = -15,  y = 0, animation = 'Stand_Turning_R_15'},", "{x = -15,  y = 0},"),
                   "узел: поле animation: ожидалась непустая строка");
    expectRejected(replaced(kStandTurn, "animation = 'Stand_Turning_R_15'", "animation = ''"), "поле animation: ожидалась непустая строка");
}

TEST(BlendLoader, MissingLoopAndDefaultValueReadAsFalseAndZero)
{
    // Как в Lua: отсутствующее поле ложно, число — нуль.
    const std::string text = replaced(kStandTurn, "    loop = false,\n", "");
    TempFile file(text, ".lua");
    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;
    EXPECT_FALSE(blend.loop);
}

TEST(BlendLoader, KeepsFileNameWhenNameDiffers)
{
    // В наборе имя в поле часто не совпадает с файлом (опечатки копипаста):
    // идентифицирует бленд имя файла, поле name хранится как записано.
    TempFile file(replaced(kStandTurn, "name = 'bs_stand_turn',", "name = 'bs_other',"), ".lua");
    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(file.path(), blend, error)) << error;
    EXPECT_EQ(blend.name, "bs_other");
    EXPECT_EQ(blend.fileName, std::filesystem::path(file.path()).stem().string());
}

// --- Файлы каталога данных -------------------------------------------------------------

TEST(BlendLoader, LoadsMoveSimpleFromDataDirectory)
{
    if (!fileExists(test::blendPath()))
        GTEST_SKIP() << "тестовый бленд-спейс не найден: " << test::blendPath();

    BlendSpace blend;
    std::string error = "not cleared";
    ASSERT_TRUE(loadBlendSpace(test::blendPath(), blend, error)) << error;
    EXPECT_TRUE(error.empty());

    EXPECT_EQ(blend.fileName, "bs_move_simple");
    EXPECT_EQ(blend.name, "bs_move_simple");
    EXPECT_EQ(blend.type, BlendType::TwoD);
    EXPECT_TRUE(blend.loop);
    EXPECT_EQ(blend.xAxis.name, "direction");
    EXPECT_EQ(blend.yAxis.name, "speed");
    EXPECT_EQ(blend.axisCount(), 2);
    ASSERT_TRUE(blend.hasPrincipalMotion);
    EXPECT_EQ(blend.principalMotion.parameter, "root_distance");
    EXPECT_EQ(blend.principalMotion.direction, Vec3d(1.0, 0.0, 0.0));

    // Узлы: конечные координаты, непустые имена анимаций.
    ASSERT_FALSE(blend.samples.empty());
    for (const anim::BlendSample& sample : blend.samples)
    {
        SCOPED_TRACE(sample.animation);
        EXPECT_TRUE(std::isfinite(sample.x));
        EXPECT_TRUE(std::isfinite(sample.y));
        EXPECT_FALSE(sample.animation.empty());
    }
}

TEST_F(AnimationFixture, BlendOfDataDirectoryReferencesLoadableClips)
{
    // Каждый узел бленда каталога данных — файл *.anim рядом с ним, и каждый
    // читается загрузчиком клипов (спецификация § 4.2) скелетом skeleton.xml.
    if (!fileExists(test::blendPath()))
        GTEST_SKIP() << "тестовый бленд-спейс не найден: " << test::blendPath();

    const std::filesystem::path directory = std::filesystem::path(test::blendPath()).parent_path();
    bool hasClips = false;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec))
    {
        std::string extension = it->path().extension().string();
        hasClips = hasClips || extension == ".anim";
    }
    if (!hasClips)
        GTEST_SKIP() << "в каталоге нет клипов: " << directory.string();

    BlendSpace blend;
    std::string error;
    ASSERT_TRUE(loadBlendSpace(test::blendPath(), blend, error)) << error;
    ASSERT_FALSE(blend.samples.empty());

    for (const anim::BlendSample& sample : blend.samples)
    {
        SCOPED_TRACE(sample.animation);
        const std::filesystem::path clipFile = directory / (sample.animation + ".anim");
        ASSERT_TRUE(std::filesystem::exists(clipFile)) << "бленд ссылается на отсутствующий клип: " << clipFile.string();

        anim::AnimationClip clip;
        std::string clipError;
        ASSERT_TRUE(anim::loadAnimationClip(clipFile.string(), skeleton, clip, clipError)) << clipError;
        EXPECT_EQ(clip.name, sample.animation);
        EXPECT_FALSE(clip.tracks.empty());
    }
}
