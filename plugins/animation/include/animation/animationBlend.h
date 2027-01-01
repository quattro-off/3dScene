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
