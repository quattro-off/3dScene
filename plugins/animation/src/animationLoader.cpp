#include "animation/animationLoader.h"

namespace anim
{
    // Шаблон подсистемы анимации (спецификация Animation v1.0, § 2.4): наполнение
    // плагина не определено; рабочие функции --- загрузка скелета и его отрисовка
    // на сцене. Интерфейсы загрузчика сохранены как каркас, тела функций --- заглушки.

    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error)
    {
        static_cast<void>(path);
        static_cast<void>(skeleton);
        static_cast<void>(clip);
        // TODO(анимация): формат клипа, проверка id костей против скелета, сортировка
        // и уникальность времён, непустой клип (спецификация § 3.3, § 4.2).
        error = "loadAnimationClip: не реализовано --- плагин анимации собран как шаблон";
        return false;
    }

    bool scanAnimationDirectory(const std::string& dir, std::vector<std::string>& files,
                                std::string& error)
    {
        static_cast<void>(dir);
        static_cast<void>(files);
        // TODO(анимация): список файлов клипов каталога (спецификация § 4.2).
        error = "scanAnimationDirectory: не реализовано --- плагин анимации собран как шаблон";
        return false;
    }
} // namespace anim
