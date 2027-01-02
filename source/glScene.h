#pragma once

// Отрисовка 3D-сцены средствами OpenGL 3.3 Core: небольшой собственный
// рендерер поверх glad.
//
// Тела (сферы, цилиндры, параллелепипеды) выводятся сразу, с проверкой
// глубины. Линии накапливаются и выводятся в End(): полосами постоянной
// толщины в пикселях, потому что широкие линии glLineWidth в базовом профиле
// OpenGL не гарантированы. Подписи тоже только накапливаются: это текст в
// экранных координатах, его выводит SceneApp (sceneRender.h) средствами ImGui.
//
// Зависимости: glad (функции OpenGL) и osgMath (Vec3d, Matrixd).

#include <glad/gl.h>

#include <osg/Matrixd>
#include <osg/Vec3d>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace glscene
{
    struct Color
    {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;
    };

    // Цвета raylib (RAYWHITE, LIGHTGRAY, RED, ...).
    inline constexpr Color RayWhite{245.0f / 255.0f, 245.0f / 255.0f, 245.0f / 255.0f};
    inline constexpr Color LightGray{200.0f / 255.0f, 200.0f / 255.0f, 200.0f / 255.0f};
    inline constexpr Color DarkGray{80.0f / 255.0f, 80.0f / 255.0f, 80.0f / 255.0f};
    inline constexpr Color Red{230.0f / 255.0f, 41.0f / 255.0f, 55.0f / 255.0f};
    inline constexpr Color Green{0.0f, 228.0f / 255.0f, 48.0f / 255.0f};
    inline constexpr Color Blue{0.0f, 121.0f / 255.0f, 241.0f / 255.0f};
    inline constexpr Color Yellow{253.0f / 255.0f, 249.0f / 255.0f, 0.0f};
    inline constexpr Color Orange{255.0f, 161.0f / 255.0f, 0.0f};
    inline constexpr Color Purple{200.0f / 255.0f, 122.0f / 255.0f, 255.0f};
    inline constexpr Color Pink{255.0f, 101.0f / 255.0f, 163.0f / 255.0f};

    // Вектор в float: расчёты рендерера (osg::Vec3d хранит double).
    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };

    inline Vec3 operator-(const Vec3& a, const Vec3& b)
    {
        return {a.x - b.x, a.y - b.y, a.z - b.z};
    }

    inline Vec3 operator*(const Vec3& a, float k)
    {
        return {a.x * k, a.y * k, a.z * k};
    }

    inline Vec3 ToVec3(const osg::Vec3d& v)
    {
        return {static_cast<float>(v.x()),
                static_cast<float>(v.y()),
                static_cast<float>(v.z())};
    }

    inline Vec3 Cross(const Vec3& a, const Vec3& b)
    {
        return {a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x};
    }

    inline float Length(const Vec3& v)
    {
        return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    }

    // Единичный вектор; нулевой длины возвращается нулевым.
    inline Vec3 Normalized(const Vec3& v)
    {
        const float len = Length(v);
        return len > 1.0e-12f ? v * (1.0f / len) : v;
    }

    // Матрица 4×4 для OpenGL: столбцовая запись, m[столбец * 4 + строка].
    struct Mat4
    {
        float m[16];
    };

    inline Mat4 operator*(const Mat4& a, const Mat4& b)
    {
        Mat4 result{};
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k)
                    sum += a.m[k * 4 + row] * b.m[column * 4 + k];
                result.m[column * 4 + row] = sum;
            }
        }
        return result;
    }

    // Перспективная проекция: fovy — угол обзора по вертикали, радианы.
    inline Mat4 Perspective(float fovy, float aspect, float zNear, float zFar)
    {
        const float tanHalfFovy = std::tan(fovy * 0.5f);

        Mat4 result{};
        result.m[0] = 1.0f / (aspect * tanHalfFovy);
        result.m[5] = 1.0f / tanHalfFovy;
        result.m[10] = -(zFar + zNear) / (zFar - zNear);
        result.m[11] = -1.0f;
        result.m[14] = -(2.0f * zFar * zNear) / (zFar - zNear);
        return result;
    }

    // Матрица вида: камера в eye смотрит на center, up направлен вверх.
    inline Mat4 LookAt(const osg::Vec3d& eye, const osg::Vec3d& center, const osg::Vec3d& up)
    {
        const Vec3 forward = Normalized(ToVec3(center) - ToVec3(eye));
        const Vec3 side = Normalized(Cross(forward, ToVec3(up)));
        const Vec3 trueUp = Cross(side, forward);
        const Vec3 e = ToVec3(eye);

        // Строки поворота — оси камеры в системе мира; трансляция — их
        // скалярные произведения с положением камеры.
        Mat4 result{};
        result.m[0] = side.x;     result.m[4] = side.y;     result.m[8] = side.z;
        result.m[1] = trueUp.x;   result.m[5] = trueUp.y;   result.m[9] = trueUp.z;
        result.m[2] = -forward.x; result.m[6] = -forward.y; result.m[10] = -forward.z;
        result.m[12] = -(side.x * e.x + side.y * e.y + side.z * e.z);
        result.m[13] = -(trueUp.x * e.x + trueUp.y * e.y + trueUp.z * e.z);
        result.m[14] = forward.x * e.x + forward.y * e.y + forward.z * e.z;
        result.m[15] = 1.0f;
        return result;
    }

    // Матрица тела: оси (уже с масштабом) становятся столбцами, origin — положение.
    inline Mat4 FromBasis(const Vec3& xAxis, const Vec3& yAxis, const Vec3& zAxis, const Vec3& origin)
    {
        Mat4 result{};
        result.m[0] = xAxis.x;    result.m[4] = yAxis.x;    result.m[8] = zAxis.x;    result.m[12] = origin.x;
        result.m[1] = xAxis.y;    result.m[5] = yAxis.y;    result.m[9] = zAxis.y;    result.m[13] = origin.y;
        result.m[2] = xAxis.z;    result.m[6] = yAxis.z;    result.m[10] = zAxis.z;   result.m[14] = origin.z;
        result.m[15] = 1.0f;
        return result;
    }

    // Матрица osgMath в записи OpenGL. В строках поворота такой матрицы лежат
    // оси рамки, в последней строке — её начало: точка p рамки переходит в
    // p * matrix. Столбцовая запись — та же матрица, транспонированная: оси
    // становятся столбцами, начало — четвёртым столбцом.
    inline Mat4 ToMat4(const osg::Matrixd& matrix)
    {
        Mat4 result{};
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
                result.m[column * 4 + row] = static_cast<float>(matrix(column, row));
        }
        return result;
    }

    // Матрица модели для OpenGL: куб из detail::MakeBox() (от -1 до 1 по
    // каждой оси) растягивается на halfSize, переносится в center — в осях
    // рамки — и переводится рамкой в оси мира. Оси рамки единичные и
    // перпендикулярные друг другу.
    inline Mat4 ModelInFrame(const osg::Matrixd& frame, const osg::Vec3d& center,
                             const osg::Vec3d& halfSize)
    {
        Mat4 place{};
        place.m[0] = static_cast<float>(halfSize.x());
        place.m[5] = static_cast<float>(halfSize.y());
        place.m[10] = static_cast<float>(halfSize.z());
        place.m[12] = static_cast<float>(center.x());
        place.m[13] = static_cast<float>(center.y());
        place.m[14] = static_cast<float>(center.z());
        place.m[15] = 1.0f;
        return ToMat4(frame) * place;
    }

    namespace detail
    {
        inline constexpr float kPi = 3.14159265358979323846f;

        // Сетка: линии через центр темнее остальных (как DrawGrid в raylib).
        inline constexpr Color kGridLine{0.7f, 0.7f, 0.7f};
        inline constexpr Color kGridAxis{0.5f, 0.5f, 0.5f};

        inline GLuint CompileShader(GLenum type, const char* source)
        {
            const GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);

            GLint compiled = GL_FALSE;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (compiled != GL_TRUE)
            {
                char log[2048];
                glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
                std::fprintf(stderr, "glscene: shader compilation failed:\n%s\n", log);
                glDeleteShader(shader);
                return 0;
            }
            return shader;
        }

        inline GLuint CreateProgram(const char* vertexSource, const char* fragmentSource)
        {
            const GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, vertexSource);
            const GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, fragmentSource);
            const GLuint program = glCreateProgram();

            bool linked = vertexShader != 0 && fragmentShader != 0;
            if (linked)
            {
                glAttachShader(program, vertexShader);
                glAttachShader(program, fragmentShader);
                glLinkProgram(program);

                GLint status = GL_FALSE;
                glGetProgramiv(program, GL_LINK_STATUS, &status);
                linked = status == GL_TRUE;
                if (!linked)
                {
                    char log[2048];
                    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
                    std::fprintf(stderr, "glscene: shader linking failed:\n%s\n", log);
                }
            }

            glDeleteShader(vertexShader);
            glDeleteShader(fragmentShader);
            if (!linked)
            {
                glDeleteProgram(program);
                return 0;
            }
            return program;
        }

        // Меш: на вершину положение (xyz) и нормаль (xyz), треугольники —
        // индексами. faceShaded = true — вместо нормали вершина несёт яркость
        // грани (один float): так задан куб MakeBox(), его затенение
        // фиксировано в осях модели. Объекты OpenGL освобождаются Destroy()
        // при текущем контексте.
        struct Mesh
        {
            GLuint vertexArray = 0;
            GLuint vertexBuffer = 0;
            GLuint indexBuffer = 0;
            GLsizei indexCount = 0;

            bool Create(const std::vector<float>& vertices,
                        const std::vector<unsigned int>& indices, bool faceShaded = false)
            {
                Destroy();

                glGenVertexArrays(1, &vertexArray);
                glGenBuffers(1, &vertexBuffer);
                glGenBuffers(1, &indexBuffer);

                glBindVertexArray(vertexArray);

                glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
                glBufferData(GL_ARRAY_BUFFER,
                             static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                             vertices.data(), GL_STATIC_DRAW);

                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                             static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                             indices.data(), GL_STATIC_DRAW);

                const GLsizei stride = static_cast<GLsizei>((faceShaded ? 4 : 6) * sizeof(float));
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
                glEnableVertexAttribArray(1);
                glVertexAttribPointer(1, faceShaded ? 1 : 3, GL_FLOAT, GL_FALSE, stride,
                                      reinterpret_cast<const void*>(3 * sizeof(float)));

                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);

                indexCount = static_cast<GLsizei>(indices.size());
                return glGetError() == GL_NO_ERROR;
            }

            void Destroy()
            {
                if (vertexArray != 0)
                {
                    glDeleteVertexArrays(1, &vertexArray);
                    vertexArray = 0;
                }
                if (vertexBuffer != 0)
                {
                    glDeleteBuffers(1, &vertexBuffer);
                    vertexBuffer = 0;
                }
                if (indexBuffer != 0)
                {
                    glDeleteBuffers(1, &indexBuffer);
                    indexBuffer = 0;
                }
                indexCount = 0;
            }

            void Draw() const
            {
                glBindVertexArray(vertexArray);
                glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
            }
        };

        // Сфера единичного радиуса с центром в начале координат.
        inline void MakeSphere(int rings, int slices,
                               std::vector<float>& vertices, std::vector<unsigned int>& indices)
        {
            // phi — от полюса до полюса, theta — вокруг оси Y.
            for (int ring = 0; ring <= rings; ++ring)
            {
                const float phi = kPi * static_cast<float>(ring) / static_cast<float>(rings);
                for (int slice = 0; slice <= slices; ++slice)
                {
                    const float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
                    const float x = std::cos(theta) * std::sin(phi);
                    const float y = std::cos(phi);
                    const float z = std::sin(theta) * std::sin(phi);

                    // Нормаль единичной сферы равна её положению.
                    vertices.insert(vertices.end(), {x, y, z, x, y, z});
                }
            }

            for (int ring = 0; ring < rings; ++ring)
            {
                for (int slice = 0; slice < slices; ++slice)
                {
                    const unsigned int a = static_cast<unsigned int>(ring * (slices + 1) + slice);
                    const unsigned int b = a + 1;
                    const unsigned int c = a + static_cast<unsigned int>(slices + 1);
                    const unsigned int d = c + 1;
                    indices.insert(indices.end(), {a, c, b, b, c, d});
                }
            }
        }

        // Цилиндр единичного радиуса вдоль +Y: от y = 0 до y = 1, с крышками.
        inline void MakeCylinder(int slices,
                                 std::vector<float>& vertices, std::vector<unsigned int>& indices)
        {
            // Боковая поверхность: нижняя и верхняя вершины на каждом ребре.
            for (int slice = 0; slice <= slices; ++slice)
            {
                const float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
                const float x = std::cos(theta);
                const float z = std::sin(theta);
                vertices.insert(vertices.end(), {x, 0.0f, z, x, 0.0f, z});
                vertices.insert(vertices.end(), {x, 1.0f, z, x, 0.0f, z});
            }

            for (int slice = 0; slice < slices; ++slice)
            {
                const unsigned int bottom0 = static_cast<unsigned int>(2 * slice);
                const unsigned int top0 = bottom0 + 1;
                const unsigned int bottom1 = bottom0 + 2;
                const unsigned int top1 = bottom0 + 3;
                indices.insert(indices.end(), {bottom0, bottom1, top0, top0, bottom1, top1});
            }

            // Крышки: вершины обода у них свои — нормали смотрят вдоль оси.
            const unsigned int bottomCenter = static_cast<unsigned int>(vertices.size() / 6);
            vertices.insert(vertices.end(), {0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f});
            for (int slice = 0; slice <= slices; ++slice)
            {
                const float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
                vertices.insert(vertices.end(), {std::cos(theta), 0.0f, std::sin(theta), 0.0f, -1.0f, 0.0f});
            }

            const unsigned int topCenter = static_cast<unsigned int>(vertices.size() / 6);
            vertices.insert(vertices.end(), {0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f});
            for (int slice = 0; slice <= slices; ++slice)
            {
                const float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
                vertices.insert(vertices.end(), {std::cos(theta), 1.0f, std::sin(theta), 0.0f, 1.0f, 0.0f});
            }

            for (int slice = 0; slice < slices; ++slice)
            {
                indices.insert(indices.end(), {bottomCenter, bottomCenter + 2 + slice, bottomCenter + 1 + slice});
                indices.insert(indices.end(), {topCenter, topCenter + 1 + slice, topCenter + 2 + slice});
            }
        }

        // Грань куба: ось (0 — X, 1 — Y, 2 — Z), сторона по ней и яркость.
        // Яркость как у моделей в Minecraft: верх светлый, низ тёмный, перед
        // и зад светлее боков. Без этого грани одного цвета сливаются.
        struct BoxFace
        {
            int         axis;
            bool        positive;
            float       brightness;
        };

        inline constexpr BoxFace kBoxFaces[6]
        {
            {0, true,   0.8f},      // перед,  +X
            {0, false,  0.8f},      // зад,    -X
            {1, true,   1.0f},      // верх,   +Y
            {1, false,  0.5f},      // низ,    -Y
            {2, true,   0.6f},      // правый, +Z
            {2, false,  0.6f},      // левый,  -Z
        };

        // Куб с центром в начале координат, от -1 до 1 по каждой оси: на
        // вершину положение (xyz) и яркость грани — 4 числа. У граней свои
        // вершины; треугольники обходятся против часовой стрелки, если
        // смотреть на грань снаружи.
        inline void MakeBox(std::vector<float>& vertices, std::vector<unsigned int>& indices)
        {
            for (const BoxFace& face : kBoxFaces)
            {
                // Грань натянута на оси u и v, для которых u × v — ось грани
                // (X, Y, Z → Y, Z, X).
                const int u = (face.axis + 1) % 3;
                const int v = (face.axis + 2) % 3;
                const unsigned int first = static_cast<unsigned int>(vertices.size() / 4);

                for (int corner = 0; corner < 4; ++corner)
                {
                    // Обход начинается с угла (-u, -v): у положительной грани
                    // сначала растёт u, у отрицательной — v.
                    float du = (corner == 1 || corner == 2) ? 1.0f : -1.0f;
                    float dv = (corner == 2 || corner == 3) ? 1.0f : -1.0f;
                    if (!face.positive)
                        std::swap(du, dv);

                    float position[3] = {-1.0f, -1.0f, -1.0f};
                    position[face.axis] = face.positive ? 1.0f : -1.0f;
                    position[u] = du;
                    position[v] = dv;

                    vertices.insert(vertices.end(),
                                    {position[0], position[1], position[2], face.brightness});
                }

                indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            }
        }
    } // namespace detail

    class Renderer
    {
    public:
        // Подпись сцены в экранных координатах: пиксели кадра, начало —
        // левый верхний угол.
        struct Label
        {
            float x = 0.0f;
            float y = 0.0f;
            Color color;
            std::string text;
        };

        Renderer() = default;
        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;

        // Объекты OpenGL освобождает Shutdown() при текущем контексте:
        // к моменту деструктора контекста может уже не быть.
        ~Renderer() = default;

        // Создаёт шейдеры и буферы (нужен текущий контекст OpenGL 3.3).
        // lineWidth — толщина линий по умолчанию, пиксели кадра. При ошибке
        // возвращает false, текст ошибки выводит в stderr.
        bool Init(float lineWidth)
        {
            lineWidth_ = lineWidth;

            solidProgram_ = detail::CreateProgram(kSolidVertexShader, kSolidFragmentShader);
            lineProgram_ = detail::CreateProgram(kLineVertexShader, kLineFragmentShader);
            boxProgram_ = detail::CreateProgram(kBoxVertexShader, kLineFragmentShader);
            if (solidProgram_ == 0 || lineProgram_ == 0 || boxProgram_ == 0)
                return false;

            solidViewProjection_ = glGetUniformLocation(solidProgram_, "uViewProjection");
            solidView_ = glGetUniformLocation(solidProgram_, "uView");
            solidModel_ = glGetUniformLocation(solidProgram_, "uModel");
            solidColor_ = glGetUniformLocation(solidProgram_, "uColor");
            lineViewProjection_ = glGetUniformLocation(lineProgram_, "uViewProjection");
            lineViewport_ = glGetUniformLocation(lineProgram_, "uViewport");
            boxViewProjection_ = glGetUniformLocation(boxProgram_, "uViewProjection");
            boxModel_ = glGetUniformLocation(boxProgram_, "uModel");
            boxColor_ = glGetUniformLocation(boxProgram_, "uColor");

            std::vector<float> vertices;
            std::vector<unsigned int> indices;
            detail::MakeSphere(16, 16, vertices, indices);
            if (!sphere_.Create(vertices, indices))
                return false;

            vertices.clear();
            indices.clear();
            detail::MakeCylinder(16, vertices, indices);
            if (!cylinder_.Create(vertices, indices))
                return false;

            vertices.clear();
            indices.clear();
            detail::MakeBox(vertices, indices);
            if (!box_.Create(vertices, indices, true))
                return false;

            // Буфер вершин линий: заполняется порциями в FlushLines().
            glGenVertexArrays(1, &lineArray_);
            glGenBuffers(1, &lineBuffer_);
            glBindVertexArray(lineArray_);
            glBindBuffer(GL_ARRAY_BUFFER, lineBuffer_);
            glBufferData(GL_ARRAY_BUFFER,
                         static_cast<GLsizeiptr>(kMaxLineVertices * sizeof(LineVertex)),
                         nullptr, GL_DYNAMIC_DRAW);

            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                                  reinterpret_cast<const void*>(offsetof(LineVertex, position)));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                                  reinterpret_cast<const void*>(offsetof(LineVertex, other)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                                  reinterpret_cast<const void*>(offsetof(LineVertex, color)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                                  reinterpret_cast<const void*>(offsetof(LineVertex, sideWidth)));

            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);

            lineVertices_.reserve(kMaxLineVertices);
            return glGetError() == GL_NO_ERROR;
        }

        // Освобождает объекты OpenGL (контекст должен быть текущим).
        void Shutdown()
        {
            if (lineArray_ != 0)
            {
                glDeleteVertexArrays(1, &lineArray_);
                lineArray_ = 0;
            }
            if (lineBuffer_ != 0)
            {
                glDeleteBuffers(1, &lineBuffer_);
                lineBuffer_ = 0;
            }
            sphere_.Destroy();
            cylinder_.Destroy();
            box_.Destroy();
            if (solidProgram_ != 0)
            {
                glDeleteProgram(solidProgram_);
                solidProgram_ = 0;
            }
            if (lineProgram_ != 0)
            {
                glDeleteProgram(lineProgram_);
                lineProgram_ = 0;
            }
            if (boxProgram_ != 0)
            {
                glDeleteProgram(boxProgram_);
                boxProgram_ = 0;
            }
        }

        // Начало кадра: очищает кадр, задаёт матрицы вида и проекции и размер
        // кадра в пикселях. Примитивы, вызванные до End(), составляют сцену.
        void Begin(const Mat4& view, const Mat4& projection, int width, int height)
        {
            view_ = view;
            viewProjection_ = projection * view;
            width_ = width;
            height_ = height;

            lineVertices_.clear();
            labels_.clear();

            glViewport(0, 0, width, height);
            glClearColor(RayWhite.r, RayWhite.g, RayWhite.b, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glEnable(GL_MULTISAMPLE);
        }

        // Конец кадра: выводит накопленные линии поверх тел. Подписи
        // остаются в Labels() до следующего Begin().
        void End()
        {
            FlushLines();
        }

        void DrawSphere(const osg::Vec3d& center, double radius, const Color& color)
        {
            if (!(radius > 0.0))
                return;

            const float r = static_cast<float>(radius);
            DrawSolid(sphere_, FromBasis({r, 0.0f, 0.0f}, {0.0f, r, 0.0f}, {0.0f, 0.0f, r},
                                         ToVec3(center)), color);
        }

        // Сфера проволокой: параллели и меридианы линиями.
        void DrawSphereWires(const osg::Vec3d& center, double radius,
                             int slices, int stacks, const Color& color)
        {
            if (!(radius > 0.0) || slices < 3 || stacks < 2)
                return;

            const float r = static_cast<float>(radius);

            const auto point = [&](float theta, float phi)
            {
                return center + osg::Vec3d(r * std::cos(theta) * std::sin(phi),
                                           r * std::cos(phi),
                                           r * std::sin(theta) * std::sin(phi));
            };

            // Параллели — между полюсами.
            for (int stack = 1; stack < stacks; ++stack)
            {
                const float phi = detail::kPi * static_cast<float>(stack) / static_cast<float>(stacks);
                for (int slice = 0; slice < slices; ++slice)
                {
                    const float theta0 = 2.0f * detail::kPi * static_cast<float>(slice) / static_cast<float>(slices);
                    const float theta1 = 2.0f * detail::kPi * static_cast<float>(slice + 1) / static_cast<float>(slices);
                    DrawLine(point(theta0, phi), point(theta1, phi), color);
                }
            }

            // Меридианы — от полюса до полюса, stacks сегментов на каждом.
            for (int slice = 0; slice < slices; ++slice)
            {
                const float theta = 2.0f * detail::kPi * static_cast<float>(slice) / static_cast<float>(slices);
                for (int segment = 0; segment < stacks; ++segment)
                {
                    const float phi0 = detail::kPi * static_cast<float>(segment) / static_cast<float>(stacks);
                    const float phi1 = detail::kPi * static_cast<float>(segment + 1) / static_cast<float>(stacks);
                    DrawLine(point(theta, phi0), point(theta, phi1), color);
                }
            }
        }

        // Цилиндр между двумя точками.
        void DrawCylinder(const osg::Vec3d& from, const osg::Vec3d& to, double radius,
                          const Color& color)
        {
            if (!(radius > 0.0))
                return;

            const Vec3 fromF = ToVec3(from);
            Vec3 axis = ToVec3(to) - fromF;
            const float length = Length(axis);
            if (!(length > 1.0e-8f))
                return;

            axis = axis * (1.0f / length);

            // Перпендикуляр к оси — через координатную ось, наименее с ней
            // связанную.
            const Vec3 helper = std::fabs(axis.z) < 0.9f ? Vec3{0.0f, 0.0f, 1.0f}
                                                         : Vec3{0.0f, 1.0f, 0.0f};
            const Vec3 xAxis = Normalized(Cross(helper, axis));
            const Vec3 zAxis = Cross(axis, xAxis);
            const float r = static_cast<float>(radius);

            // Меш цилиндра идёт вдоль +Y от 0 до 1: ось Y направляется вдоль отрезка.
            DrawSolid(cylinder_, FromBasis(xAxis * r, axis * length, zAxis * r, fromF), color);
        }

        // Параллелепипед в рамке: центр и половины размеров — в осях рамки,
        // рамка (оси единичные и перпендикулярные) — в осях мира. Грани
        // затенены в осях рамки и от камеры не зависят: верх (+Y) светлый, низ
        // тёмный, перед и зад (+X, -X) светлее боков.
        void DrawBox(const osg::Matrixd& frame, const osg::Vec3d& center,
                     const osg::Vec3d& halfSize, const Color& color)
        {
            if (!(halfSize.x() > 0.0) || !(halfSize.y() > 0.0) || !(halfSize.z() > 0.0))
                return;

            DrawBoxModel(ModelInFrame(frame, center, halfSize), color);
        }

        // Отрезок; width = 0 — толщина по умолчанию (Init). Выводится в End()
        // поверх тел: глубина проверяется, но не записывается.
        void DrawLine(const osg::Vec3d& from, const osg::Vec3d& to, const Color& color,
                      float width = 0.0f)
        {
            // Буфер заполнен — выводится то, что накоплено.
            if (lineVertices_.size() + kVerticesPerLine > kMaxLineVertices)
                FlushLines();

            const Vec3 a = ToVec3(from);
            const Vec3 b = ToVec3(to);

            LineVertex vertex{};
            vertex.color[0] = color.r;
            vertex.color[1] = color.g;
            vertex.color[2] = color.b;
            vertex.color[3] = color.a;
            vertex.sideWidth[1] = width > 0.0f ? width : lineWidth_;

            // Два треугольника полосы между концами; сторона -1 или +1
            // говорит, в какую сторону от оси сдвинута вершина.
            vertex.sideWidth[0] = -1.0f;
            AddLineVertex(a, b, vertex);
            vertex.sideWidth[0] = 1.0f;
            AddLineVertex(a, b, vertex);
            AddLineVertex(b, a, vertex);
            AddLineVertex(a, b, vertex);
            AddLineVertex(b, a, vertex);
            vertex.sideWidth[0] = -1.0f;
            AddLineVertex(b, a, vertex);
        }

        // Сетка в плоскости y = height (по умолчанию 0) с центром в начале
        // координат: slices ячеек на сторону, ячейка spacing × spacing. Как DrawGrid
        // в raylib. height — высота пола сцены (floor_height, Classes § 12.13).
        void DrawGrid(int slices, float spacing, float height = 0.0f)
        {
            if (slices <= 0 || !(spacing > 0.0f))
                return;

            const int halfSlices = slices / 2;
            const float half = static_cast<float>(halfSlices) * spacing;

            for (int i = -halfSlices; i <= halfSlices; ++i)
            {
                const Color color = i == 0 ? detail::kGridAxis : detail::kGridLine;
                const float x = static_cast<float>(i) * spacing;
                DrawLine(osg::Vec3d(x, height, -half), osg::Vec3d(x, height, half), color);
                DrawLine(osg::Vec3d(-half, height, x), osg::Vec3d(half, height, x), color);
            }
        }

        // Проекция прохода от первого лица (DrawFirstPerson): перспективная с
        // ближней плоскостью kFirstPersonNear и дальней kFirstPersonFar, глубина
        // сжата в начало диапазона.
        static Mat4 FirstPersonProjection(float fovy, float aspect)
        {
            Mat4 projection = Perspective(fovy, aspect, kFirstPersonNear, kFirstPersonFar);

            // Глубина z точки на расстоянии d от камеры умножается на
            // kFirstPersonDepthShare и сдвигается так, чтобы ближняя плоскость
            // осталась на -1: z' = share * z + (share - 1). Отсюда новые
            // элементы матрицы проекции: строка z.
            projection.m[10] = kFirstPersonDepthShare * projection.m[10] + (1.0f - kFirstPersonDepthShare);
            projection.m[14] = kFirstPersonDepthShare * projection.m[14];
            return projection;
        }

        // Проход от первого лица — для оружия, которое игрок видит на экране.
        // Примитивы, вызванные drawCallback(renderer), рисуются в осях камеры
        // (X — вперёд, Y — вверх, Z — вправо; сама камера — в начале координат)
        // с полем зрения fovy (радианы). Кадр не очищается: проход рисуется
        // поверх мира, а глубину оружие занимает в начале диапазона
        // (FirstPersonProjection) — оно всегда ближе геометрии мира, а внутри
        // модели порядок деталей по глубине сохраняется. Сетка и линии
        // остаются в осях мира. Вызывать между Begin() и End().
        template <typename DrawCallback>
        void DrawFirstPerson(float fovy, DrawCallback&& drawCallback)
        {
            const Mat4 worldView = view_;
            const Mat4 worldViewProjection = viewProjection_;

            // Камера в начале координат, взгляд — вдоль +X.
            view_ = LookAt(osg::Vec3d(0.0, 0.0, 0.0), osg::Vec3d(1.0, 0.0, 0.0),
                           osg::Vec3d(0.0, 1.0, 0.0));
            viewProjection_ = FirstPersonProjection(
                fovy, static_cast<float>(width_) / static_cast<float>(height_)) * view_;
            drawCallback(*this);

            // Оси мира возвращаются: End() выводит в них линии, Project()
            // считает в них подписи.
            view_ = worldView;
            viewProjection_ = worldViewProjection;
        }

        // Подпись у точки сцены; текст выводится SceneApp поверх сцены.
        void DrawLabel(const osg::Vec3d& worldPosition, const char* text, const Color& color)
        {
            if (text == nullptr || text[0] == '\0')
                return;

            Label label;
            if (!Project(worldPosition, label.x, label.y))
                return;

            label.color = color;
            label.text = text;
            labels_.push_back(std::move(label));
        }

        // Экранные координаты точки мира (пиксели кадра, начало — левый
        // верхний угол). false — точка за камерой.
        bool Project(const osg::Vec3d& worldPosition, float& x, float& y) const
        {
            const Vec3 p = ToVec3(worldPosition);
            const float* m = viewProjection_.m;
            const float clip[4] = {
                m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14],
                m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15]};

            if (!(clip[3] > 0.0f))
                return false;

            x = (clip[0] / clip[3] + 1.0f) * 0.5f * static_cast<float>(width_);
            y = (1.0f - clip[1] / clip[3]) * 0.5f * static_cast<float>(height_);
            return true;
        }

        // Подписи текущего кадра.
        const std::vector<Label>& Labels() const
        {
            return labels_;
        }

    private:
        // Вершина линии: конец отрезка, второй конец, цвет, сторона (-1, +1)
        // и толщина в пикселях.
        struct LineVertex
        {
            float position[3];
            float other[3];
            float color[4];
            float sideWidth[2];
        };

        static constexpr std::size_t kVerticesPerLine = 6;
        static constexpr std::size_t kMaxLines = 4096;
        static constexpr std::size_t kMaxLineVertices = kMaxLines * kVerticesPerLine;

        // Проход от первого лица. Ближняя плоскость в десять раз ближе ближней
        // плоскости мира (у SceneApp это 5 см): иначе модель оружия резалась бы.
        static constexpr float kFirstPersonNear = 0.005f;
        static constexpr float kFirstPersonFar = 10.0f;

        // Какую долю диапазона глубины занимает оружие: его глубина сжата в
        // начало диапазона, поэтому оно всегда ближе геометрии мира — не режется
        // о стены и не спорит с миром за глубину, — а внутри модели порядок
        // деталей по глубине сохраняется. Мир начинается сразу за своей ближней
        // плоскостью: перекрыть оружие может только геометрия вплотную к ней.
        static constexpr float kFirstPersonDepthShare = 0.01f;

        static constexpr const char* kSolidVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

uniform mat4 uViewProjection;
uniform mat4 uView;
uniform mat4 uModel;
uniform vec4 uColor;

out vec3 vViewNormal;
out vec4 vColor;

void main()
{
    // Нормали при неравномерном масштабе (цилиндр): обратное транспонирование.
    vViewNormal = mat3(uView) * (mat3(transpose(inverse(uModel))) * aNormal);
    vColor = uColor;
    gl_Position = uViewProjection * (uModel * vec4(aPosition, 1.0));
}
)GLSL";

        static constexpr const char* kSolidFragmentShader = R"GLSL(#version 330 core
in vec3 vViewNormal;
in vec4 vColor;

out vec4 outColor;

void main()
{
    // Свет из-за плеча камеры: сверху и чуть справа (в системе камеры).
    vec3 lightDirection = normalize(vec3(0.3, 0.6, 1.0));
    float diffuse = max(dot(normalize(vViewNormal), lightDirection), 0.0);
    outColor = vec4(vColor.rgb * (0.65 + 0.35 * diffuse), vColor.a);
}
)GLSL";

        // Тела с яркостью грани в вершине (куб): цвет — материал, умноженный
        // на яркость. Фрагментный шейдер — общий с линиями (kLineFragmentShader).
        static constexpr const char* kBoxVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in float aBrightness;

uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform vec4 uColor;

out vec4 vColor;

void main()
{
    vColor = vec4(uColor.rgb * aBrightness, uColor.a);
    gl_Position = uViewProjection * (uModel * vec4(aPosition, 1.0));
}
)GLSL";

        static constexpr const char* kLineVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aOther;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aSideWidth;

uniform mat4 uViewProjection;
uniform vec2 uViewport;

out vec4 vColor;

void main()
{
    vec4 a = uViewProjection * vec4(aPosition, 1.0);
    vec4 b = uViewProjection * vec4(aOther, 1.0);

    // Конец за ближней плоскостью дал бы неверное направление отрезка:
    // отрезок обрезается по плоскости w = 0.001.
    const float kNear = 0.001;
    if (a.w < kNear) a = b + (a - b) * ((kNear - b.w) / (a.w - b.w));
    if (b.w < kNear) b = a + (b - a) * ((kNear - a.w) / (b.w - a.w));

    vec2 delta = a.xy / a.w - b.xy / b.w;
    vec2 direction = dot(delta, delta) > 0.0 ? normalize(delta) : vec2(1.0, 0.0);

    // Перпендикуляр к отрезку в пикселях; в NDC оси масштабируются по-разному.
    vec2 offsetPixels = vec2(-direction.y, direction.x) * (0.5 * aSideWidth.y * aSideWidth.x);
    vec2 offsetNdc = offsetPixels * 2.0 / uViewport;

    gl_Position = vec4(a.xy + offsetNdc * a.w, a.zw);
    vColor = aColor;
}
)GLSL";

        static constexpr const char* kLineFragmentShader = R"GLSL(#version 330 core
in vec4 vColor;

out vec4 outColor;

void main()
{
    outColor = vColor;
}
)GLSL";

        void DrawSolid(const detail::Mesh& mesh, const Mat4& model, const Color& color)
        {
            glUseProgram(solidProgram_);
            glUniformMatrix4fv(solidViewProjection_, 1, GL_FALSE, viewProjection_.m);
            glUniformMatrix4fv(solidView_, 1, GL_FALSE, view_.m);
            glUniformMatrix4fv(solidModel_, 1, GL_FALSE, model.m);
            glUniform4f(solidColor_, color.r, color.g, color.b, color.a);
            mesh.Draw();
        }

        void DrawBoxModel(const Mat4& model, const Color& color)
        {
            glUseProgram(boxProgram_);
            glUniformMatrix4fv(boxViewProjection_, 1, GL_FALSE, viewProjection_.m);
            glUniformMatrix4fv(boxModel_, 1, GL_FALSE, model.m);
            glUniform4f(boxColor_, color.r, color.g, color.b, color.a);
            box_.Draw();
        }

        void AddLineVertex(const Vec3& position, const Vec3& other, const LineVertex& vertex)
        {
            LineVertex& target = lineVertices_.emplace_back(vertex);
            target.position[0] = position.x;
            target.position[1] = position.y;
            target.position[2] = position.z;
            target.other[0] = other.x;
            target.other[1] = other.y;
            target.other[2] = other.z;
        }

        // Выводит накопленные линии: полосами, с прозрачностью, без записи глубины,
        // и возвращает состоянию кадра - запись глубины включена, смешение выключено.
        // Кроме End(), вызывается посреди кадра, когда буфер линий заполнился: без
        // возврата тела, нарисованные после него, шли без записи глубины и со смешением.
        void FlushLines()
        {
            const GLsizei vertexCount = static_cast<GLsizei>(lineVertices_.size());
            if (vertexCount == 0)
                return;

            glUseProgram(lineProgram_);
            glUniformMatrix4fv(lineViewProjection_, 1, GL_FALSE, viewProjection_.m);
            glUniform2f(lineViewport_, static_cast<float>(width_), static_cast<float>(height_));

            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            glBindVertexArray(lineArray_);
            // Привязка GL_ARRAY_BUFFER не входит в VAO: буфер привязывается явным образом.
            glBindBuffer(GL_ARRAY_BUFFER, lineBuffer_);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                            static_cast<GLsizeiptr>(vertexCount * sizeof(LineVertex)),
                            lineVertices_.data());
            glDrawArrays(GL_TRIANGLES, 0, vertexCount);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindVertexArray(0);

            lineVertices_.clear();

            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }

        detail::Mesh sphere_;                 // сфера единичного радиуса
        detail::Mesh cylinder_;               // цилиндр: радиус 1, вдоль +Y от 0 до 1
        detail::Mesh box_;                    // куб от -1 до 1 по каждой оси
        GLuint solidProgram_ = 0;
        GLuint lineProgram_ = 0;
        GLuint boxProgram_ = 0;
        GLint solidViewProjection_ = -1;
        GLint solidView_ = -1;
        GLint solidModel_ = -1;
        GLint solidColor_ = -1;
        GLint lineViewProjection_ = -1;
        GLint lineViewport_ = -1;
        GLint boxViewProjection_ = -1;
        GLint boxModel_ = -1;
        GLint boxColor_ = -1;
        GLuint lineArray_ = 0;
        GLuint lineBuffer_ = 0;
        std::vector<LineVertex> lineVertices_;
        std::vector<Label> labels_;
        Mat4 view_{};
        Mat4 viewProjection_{};
        int width_ = 0;
        int height_ = 0;
        float lineWidth_ = 1.0f;
    };
} // namespace glscene
