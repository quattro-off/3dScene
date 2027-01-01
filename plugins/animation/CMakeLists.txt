# --- Подсистема анимации -------------------------------------------------------
# plugins/animation — источник позы скелета (спецификация —
# docs/Animation_Plugin_v1.0.md). Статическая библиотека animation_core с
# открытыми заголовками. Реализованы загрузка скелета (anim::loadSkeleton),
# загрузчик клипов *.anim на Assimp (anim::loadAnimationClip, стадия А) и
# транспорт плеера; поза по трекам и запись поз — заглушки с TODO. Не зависит
# от ImGui, OpenGL и Jolt. AnimationSource принимает SkeletonAdapter плагина
# Ragdoll, поэтому хост создаёт источник только вместе с ним. Сам разбор файла
# скелета живёт в ядре (skel::loadSkeletonFile): без этой подсистемы скелет
# загружает вкладка Ragdoll, а вкладка Animation рисуется заглушкой.

include(FetchContent)

# Assimp (Open Asset Import Library) v6.0.6 читает файлы клипов *.anim —
# бинарный дамп сцены Assimp (спецификация Animation v1.0 § 2.1, § 3.3).
# Скачивается при первой конфигурации и кэшируется в build/_deps, как Jolt
# Physics и Google Test. Значения по умолчанию Assimp проекту не подходят:
# он собирается разделяемой библиотекой, со своим набором тестов и с /WX.
# Настройки задаются до FetchContent_MakeAvailable (обычные переменные:
# option() в дереве Assimp их не переопределяет).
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

add_library(animation_core STATIC
    src/animationSkeleton.cpp
    src/animationLoader.cpp
    src/animationBlend.cpp
    src/luaTable.cpp
    src/animationPlayer.cpp
    src/animationSource.cpp
)

# Assimp — закрытая зависимость: его заголовки нужны только
# animationLoader.cpp (§ 4.2) и не переходят в цели приложения.
target_link_libraries(animation_core
    PUBLIC scene3d_core
    PRIVATE assimp::assimp
)

target_include_directories(animation_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

# SkeletonAdapter — только заголовочный интерфейс (абстрактный класс):
# ссылки в AnimationSource не требуют линковки ragdoll_core.
target_include_directories(animation_core PRIVATE
    "${PROJECT_SOURCE_DIR}/plugins/ragdoll/include"
)

if(MSVC)
    target_compile_options(animation_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# --- Тесты ---------------------------------------------------------------------
if(SCENE3D_BUILD_TESTS)
    # Тесты подсистемы анимации (спецификация Animation v1.0 § 6): загрузка
    # скелета, транспорт плеера, bind-поза, загрузчик клипов на Assimp
    # (реальные клипы каталога и синтетические assbin-файлы) и загрузчик
    # бленд-спейсов из *.lua (реальный файл и синтетические). Шпион-адаптер
    # (testUtils.h) построен на заголовочном интерфейсе плагина
    # Ragdoll --- линковка ragdoll_core не требуется.
    add_executable(animation_tests
        tests/testMain.cpp
        tests/testAnimationSkeleton.cpp
        tests/testAnimationTemplate.cpp
        tests/testAnimationLoader.cpp
        tests/testAnimationBlend.cpp
    )

    # Assimp подключается к тестам напрямую, как Jolt к ragdoll_tests: тест
    # сборки импортёра assbin вызывает Assimp::Importer (заголовки Assimp).
    target_link_libraries(animation_tests PRIVATE animation_core assimp::assimp GTest::gtest)

    # SkeletonAdapter — только заголовочный интерфейс (абстрактный класс):
    # шпион-адаптеру линковка ragdoll_core не нужна.
    target_include_directories(animation_tests PRIVATE
        "${PROJECT_SOURCE_DIR}/plugins/ragdoll/include")

    if(MSVC)
        target_compile_options(animation_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    # Пути к скелету, тестовому клипу и бленд-спейсу --- аргументами, как
    # путь к скелету у scene3d_tests. Файлы --- каталог данных animations/
    # (§ 2); переданные аргументами, они проверяются на месте: исчезнувший
    # эталонный файл --- ошибка набора тестов, а не пропущенные тесты.
    add_test(NAME animation_tests COMMAND animation_tests
        "${PROJECT_SOURCE_DIR}/animations/skeleton.xml"
        "${PROJECT_SOURCE_DIR}/animations/Stand_Idle_Short.anim"
        "${PROJECT_SOURCE_DIR}/animations/bs_move_simple.lua"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
