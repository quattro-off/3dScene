#pragma once

// Синтетические файлы *.anim для тестов загрузчика клипов: бинарный дамп сцены
// Assimp (assbin 1.0), собранный тестом по раскладке спецификации Animation
// v1.0 § 3.3. Пишутся заголовок 512 байт, чанк AISCENE с корневым узлом AINODE
// и одна анимация AIANIMATION с каналами AINODEANIM. Меши, материалы, текстуры,
// свет и камеры AssbinLoader читает по счётчикам сцены — здесь они нулевые.
// Содержимое каналов задаёт тест, включая некорректные данные.

#include <cstdint>
#include <string>
#include <vector>

namespace test
{
    // Ключ позиции (и масштаба) файла: время и 3 × float.
    struct VectorKey
    {
        double time;        // тики
        float x, y, z;
    };

    // Ключ поворота файла: время и 4 × float в порядке файла (w, x, y, z).
    struct QuatKey
    {
        double time;        // тики
        float w, x, y, z;
    };

    // Канал AINODEANIM: узел и два потока ключей (масштаб не записывается).
    struct ChannelData
    {
        std::string node;
        std::vector<VectorKey> position;
        std::vector<QuatKey> rotation;
    };

    // Анимация AIANIMATION; имя в файле «Take 001».
    struct AnimationData
    {
        double duration = 0.0;              // тики
        double ticksPerSecond = 30.0;
        std::vector<ChannelData> channels;
    };

    // Поля заголовка и сцены, которые тесты портят для отказов чтения.
    struct AssbinFormat
    {
        unsigned int versionMajor = 1;
        unsigned int versionMinor = 0;
        bool rootNode = true;               // корневой узел AINODE в AISCENE
    };

    namespace assbin_detail
    {
        // Запись little-endian (порядок хоста x86 и x64) в строку байтов.
        class ByteWriter
        {
        public:
            void u16(unsigned int value) { append(static_cast<uint16_t>(value)); }
            void u32(uint32_t value) { append(value); }
            void f32(float value) { append(value); }
            void f64(double value) { append(value); }

            // Строка: длина и символы без завершающего нуля.
            void text(const std::string& value)
            {
                u32(static_cast<uint32_t>(value.size()));
                bytes_.append(value);
            }

            void zeros(size_t count) { bytes_.append(count, '\0'); }

            // Чанк: идентификатор, длина полезных данных без 8 байт заголовка, данные.
            void chunk(uint32_t id, const std::string& payload)
            {
                u32(id);
                u32(static_cast<uint32_t>(payload.size()));
                bytes_.append(payload);
            }

            const std::string& bytes() const { return bytes_; }

        private:
            template <typename T>
            void append(T value) { bytes_.append(reinterpret_cast<const char*>(&value), sizeof(T)); }

            std::string bytes_;
        };

        // Чанк AINODEANIM целиком: имя; число ключей позиции, поворота и
        // масштаба; mPreState, mPostState; ключи позиции, поворота, масштаба.
        inline std::string channelChunk(const ChannelData& channel)
        {
            ByteWriter payload;
            payload.text(channel.node);
            payload.u32(static_cast<uint32_t>(channel.position.size()));
            payload.u32(static_cast<uint32_t>(channel.rotation.size()));
            payload.u32(0);                // ключи масштаба
            payload.u32(0);                // mPreState: aiAnimBehaviour_DEFAULT
            payload.u32(0);                // mPostState
            for (const VectorKey& key : channel.position)
            {
                payload.f64(key.time);
                payload.f32(key.x);
                payload.f32(key.y);
                payload.f32(key.z);
            }
            for (const QuatKey& key : channel.rotation)
            {
                payload.f64(key.time);
                payload.f32(key.w);
                payload.f32(key.x);
                payload.f32(key.y);
                payload.f32(key.z);
            }

            ByteWriter chunk;
            chunk.chunk(0x1238, payload.bytes());
            return chunk.bytes();
        }

        // Чанк AIANIMATION целиком: имя; mDuration; mTicksPerSecond; число каналов; каналы.
        inline std::string animationChunk(const AnimationData& animation)
        {
            ByteWriter payload;
            payload.text("Take 001");
            payload.f64(animation.duration);
            payload.f64(animation.ticksPerSecond);
            payload.u32(static_cast<uint32_t>(animation.channels.size()));

            std::string body = payload.bytes();
            for (const ChannelData& channel : animation.channels)
                body += channelChunk(channel);

            ByteWriter chunk;
            chunk.chunk(0x123b, body);
            return chunk.bytes();
        }

        // Чанк AINODE корневого узла: имя; матрица 4×4; число потомков, мешей и
        // свойств метаданных — все нули.
        inline std::string rootNodeChunk()
        {
            ByteWriter payload;
            payload.text("RootNode");
            for (int row = 0; row < 4; ++row)
                for (int column = 0; column < 4; ++column)
                    payload.f32(row == column ? 1.0f : 0.0f);
            payload.u32(0);                // потомки
            payload.u32(0);                // меши
            payload.u32(0);                // метаданные

            ByteWriter chunk;
            chunk.chunk(0x123c, payload.bytes());
            return chunk.bytes();
        }
    } // namespace assbin_detail

    // Байты файла *.anim: заголовок 512 байт, затем чанк AISCENE (флаги, семь
    // счётчиков, дерево узлов, анимации).
    inline std::string buildAssbin(const std::vector<AnimationData>& animations,
                                   const AssbinFormat& format = AssbinFormat())
    {
        using namespace assbin_detail;

        // Заголовок: сигнатура 44 байта, версии, ревизия, флаги сборки, shortened,
        // compressed, путь выходного файла 256, командная строка 128, резерв 64.
        std::string signature = "ASSIMP.binary-dump.2026-12-31";
        signature.resize(44, '\0');
        ByteWriter fields;
        fields.u32(format.versionMajor);
        fields.u32(format.versionMinor);
        fields.u32(0);                     // ревизия Assimp, записавшей файл
        fields.u32(0x11);                  // флаги сборки: SHARED | SINGLETHREADED
        fields.u16(0);                     // shortened
        fields.u16(0);                     // compressed
        fields.zeros(256 + 128 + 64);
        std::string bytes = signature + fields.bytes();

        ByteWriter scene;
        scene.u32(0);                      // флаги сцены
        scene.u32(0);                      // меши
        scene.u32(0);                      // материалы
        scene.u32(static_cast<uint32_t>(animations.size()));   // анимации
        scene.u32(0);                      // текстуры
        scene.u32(0);                      // источники света
        scene.u32(0);                      // камеры
        std::string body = scene.bytes();
        if (format.rootNode)
            body += rootNodeChunk();
        for (const AnimationData& animation : animations)
            body += animationChunk(animation);

        ByteWriter chunk;
        chunk.chunk(0x1239, body);
        bytes += chunk.bytes();
        return bytes;
    }

    // То же с одной анимацией — как у файлов набора.
    inline std::string buildAssbin(const AnimationData& animation, const AssbinFormat& format = AssbinFormat())
    {
        return buildAssbin(std::vector<AnimationData>{animation}, format);
    }
} // namespace test
