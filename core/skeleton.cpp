#include "skeleton.h"
#include <osg/mathCompat.h>

#include <algorithm>
#include <fstream>
#include <functional>
#include <sstream>
#include "tinyxml2.h"
#include <nlohmann/json.hpp>
#include "chainPosition.h"

using namespace skel;

namespace
{
    // Длина и ориентация кости и всех её потомков конечны.
    bool bonesAreFinite(const Bone& bone)
    {
        if (!osg::isFinite(bone.get_length()) || !osg::isValid(bone.get_orientation()))
            return false;
        for (const Bone& child : bone.get_child())
            if (!bonesAreFinite(child))
                return false;
        return true;
    }
}

bool skel::loadSkeletonFile(const char* file_name, Skeleton& skeleton, std::string& error)
{
    if (file_name == nullptr || file_name[0] == '\0')
    {
        error = "не задан путь к файлу скелета";
        return false;
    }

    // load() при ошибке оставляет скелет пустым.
    if (!skeleton.load(ed::string(file_name)))
    {
        error = std::string("не удалось загрузить скелет: ") + file_name
              + " (файл не прочитан или не является COLLADA-сценой с костями)";
        return false;
    }

    if (skeleton.bones.empty() || !osg::isFinite(skeleton.world_root_position)
        || !bonesAreFinite(skeleton.skeleton))
    {
        // Нечисловые данные не должны попасть в прямую кинематику и физику:
        // объект остаётся пустым, как и при любой другой ошибке.
        skeleton.bones.clear();
        skeleton.bone_names.clear();
        skeleton.chains.clear();
        skeleton.skeleton = Bone{};
        error = std::string("скелет некорректен: ") + file_name
              + " (нет костей или встречаются нечисловые данные)";
        return false;
    }

    error.clear();
    return true;
}

bool skel::loadSkeletonJsonFile(const char* file_name, Skeleton& skeleton, std::string& error)
{
    if (file_name == nullptr || file_name[0] == '\0')
    {
        error = "не задан путь к файлу скелета";
        return false;
    }

    // loadJson при ошибке оставляет скелет пустым.
    if (!skeleton.loadJson(ed::string(file_name)))
    {
        error = std::string("не удалось загрузить скелет: ") + file_name
              + " (файл не прочитан или не является корректной JSON-сценой с костями)";
        return false;
    }

    if (skeleton.bones.empty() || !osg::isFinite(skeleton.world_root_position)
        || !bonesAreFinite(skeleton.skeleton))
    {
        // Нечисловые данные не должны попасть в прямую кинематику и физику:
        // объект остаётся пустым, как и при любой другой ошибке.
        skeleton.bones.clear();
        skeleton.bone_names.clear();
        skeleton.chains.clear();
        skeleton.skeleton = Bone{};
        error = std::string("скелет некорректен: ") + file_name
              + " (нет костей или встречаются нечисловые данные)";
        return false;
    }

    error.clear();
    return true;
}

/* ------------------------------------------------------------------
 *  Загрузка скелета из COLLADA‑файла.
 * ------------------------------------------------------------------*/
bool Skeleton::load(const ed::string& file_name)
{
        // Повторный вызов заменяет скелет: прежнее дерево уничтожается,
        // поэтому указатели и индексы сбрасываются вместе с ним.
        auto reset = [&]
        {
            bones.clear();
            bone_names.clear();
            chains.clear();
            skeleton = Bone{};
        };
        reset();

        ::tinyxml2::XMLDocument doc;
        auto rez = doc.LoadFile(file_name.c_str());
        if (rez != ::tinyxml2::XMLError::XML_SUCCESS) return false;

        ::tinyxml2::XMLElement* collada = doc.FirstChildElement("COLLADA");
        ::tinyxml2::XMLElement* library =
            collada ? collada->FirstChildElement("library_visual_scenes") : nullptr;
        ::tinyxml2::XMLElement* visualScene =
            library ? library->FirstChildElement("visual_scene") : nullptr;

        if (!visualScene) return false;

        ::tinyxml2::XMLElement* rootNode = visualScene->FirstChildElement("node");
        if (!rootNode) return false;


        // Матрица, в которой меньше 16 чисел, считается ошибкой файла.
        bool valid = true;

        std::function<void(::tinyxml2::XMLElement*, Bone*)> parseNode =
            [&](::tinyxml2::XMLElement* node, Bone* parentBone)
            {
                Bone bone;
                if (auto id_name = node->Attribute("id"))
                    bone.set_id(id_name);

                ::tinyxml2::XMLElement* matrixNode = node->FirstChildElement("matrix");
                if (matrixNode && matrixNode->GetText())
                {
                    std::stringstream ss(matrixNode->GetText());
                    double v[16]{};
                    for (int i = 0; i < 16; ++i)
                        if (!(ss >> v[i])) valid = false;

                    // COLLADA хранит матрицу построчно в столбцово-векторной
                    // записи (трансляция — в 4-м столбце). После транспонирования
                    // mat — в записи OSG: смещение узла — последняя строка
                    // (getTrans), строки блока поворота — оси кости в системе
                    // родителя (quatFromMatrix). Матрица узла pos собирается
                    // из них (set_orientation).
                    osg::Matrixd mat(
                        v[0], v[1], v[2], v[3],
                        v[4], v[5], v[6], v[7],
                        v[8], v[9], v[10], v[11],
                        v[12], v[13], v[14], v[15]);

                    mat.transpose();

                    bone.set_length(mat.getTrans());   
                    bone.set_orientation(quatFromMatrix(mat));
                }


                Bone* bonePtr = nullptr;
                if (parentBone)
                {
                    parentBone->get_child().push_back(std::move(bone));
                    bonePtr = &parentBone->get_child().back();
                }
                else
                {
                    skeleton = std::move(bone);
                    bonePtr = &skeleton;
                }

                bones.push_back(bonePtr);
                bone_names[bonePtr->get_id()] = bones.size() - 1;

                for (::tinyxml2::XMLElement* child = node->FirstChildElement("node");
                    child; child = child->NextSiblingElement("node"))
                {
                    if (child->Attribute("type") &&
                        ed::string(child->Attribute("type")) == "JOINT")
                    {
                        parseNode(child, bonePtr);
                    }
                }
            };

        parseNode(rootNode, nullptr);

        // Неполная матрица: загруженный скелет считается некорректным.
        if (!valid)
        {
            reset();
            return false;
        }

        /* Построение цепочек от каждой кости к корню. */
        chains.push_back({ 0 });                     // корень
        for (size_t num = 1; num < bones.size(); ++num)
        {
            auto& bone = bones[num];
            auto& chain = chains.emplace_back();
            chainBones(skeleton, bone->get_id(), chain, true);
        }

        return true;
}


/* ------------------------------------------------------------------
 *  Загрузка скелета из JSON-файла — дубль load() для skeleton.json.
 *  Путь, матрица и рекурсия — как в load(); числа берутся из JSON-массивов.
 * ------------------------------------------------------------------*/
bool Skeleton::loadJson(const ed::string& file_name)
{
    // Повторный вызов заменяет скелет: прежнее дерево уничтожается,
    // поэтому указатели и индексы сбрасываются вместе с ним.
    auto reset = [&]
    {
        bones.clear();
        bone_names.clear();
        chains.clear();
        skeleton = Bone{};
    };
    reset();

    std::ifstream input(file_name.c_str(), std::ios::binary);
    if (!input) return false;

    nlohmann::json document;
    try
    {
        document = nlohmann::json::parse(input);
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }

    // Объект по ключу; nullptr, если ключа нет или значение не объект.
    auto objectAt = [](const nlohmann::json& parent, const char* key)
        -> const nlohmann::json*
    {
        if (!parent.is_object()) return nullptr;
        const auto found = parent.find(key);
        if (found == parent.end() || !found->is_object()) return nullptr;
        return &*found;
    };

    const nlohmann::json* collada = objectAt(document, "COLLADA");
    const nlohmann::json* library =
        collada ? objectAt(*collada, "library_visual_scenes") : nullptr;
    const nlohmann::json* visualScene =
        library ? objectAt(*library, "visual_scene") : nullptr;
    if (!visualScene) return false;

    const nlohmann::json* rootNode = objectAt(*visualScene, "node");
    if (!rootNode) return false;

    // Матрица, в которой меньше 16 чисел, считается ошибкой файла.
    bool valid = true;

    std::function<void(const nlohmann::json&, Bone*)> parseNode =
        [&](const nlohmann::json& node, Bone* parentBone)
        {
            Bone bone;
            const auto id = node.find("id");
            if (id != node.end() && id->is_string())
                bone.set_id(id->get<std::string>());

            const auto matrix = node.find("matrix");
            if (matrix != node.end() && matrix->is_array())
            {
                const nlohmann::json& values = *matrix;
                double v[16]{};
                for (size_t i = 0; i < 16; ++i)
                    if (i < values.size() && values[i].is_number())
                        v[i] = values[i].get<double>();
                    else
                        valid = false;

                // Матрица узла хранится построчно в столбцово-векторной
                // записи (трансляция — в 4-м столбце). После транспонирования
                // mat — в записи OSG: смещение узла — последняя строка
                // (getTrans), строки блока поворота — оси кости в системе
                // родителя (quatFromMatrix).
                osg::Matrixd mat(
                    v[0], v[1], v[2], v[3],
                    v[4], v[5], v[6], v[7],
                    v[8], v[9], v[10], v[11],
                    v[12], v[13], v[14], v[15]);

                mat.transpose();

                bone.set_length(mat.getTrans());
                bone.set_orientation(quatFromMatrix(mat));
            }
            else if (matrix != node.end())
            {
                // matrix есть, но не массив — некорректный файл.
                valid = false;
            }

            Bone* bonePtr = nullptr;
            if (parentBone)
            {
                parentBone->get_child().push_back(std::move(bone));
                bonePtr = &parentBone->get_child().back();
            }
            else
            {
                skeleton = std::move(bone);
                bonePtr = &skeleton;
            }

            bones.push_back(bonePtr);
            bone_names[bonePtr->get_id()] = bones.size() - 1;

            const auto children = node.find("node");
            if (children != node.end() && children->is_array())
            {
                for (const nlohmann::json& child : *children)
                {
                    const auto type = child.find("type");
                    if (type != child.end() && type->is_string() &&
                        type->get<std::string>() == "JOINT")
                    {
                        parseNode(child, bonePtr);
                    }
                }
            }
        };

    parseNode(*rootNode, nullptr);

    // Неполная матрица: загруженный скелет считается некорректным.
    if (!valid)
    {
        reset();
        return false;
    }

    /* Построение цепочек от каждой кости к корню. */
    chains.push_back({ 0 });
    for (size_t num = 1; num < bones.size(); ++num)
    {
        auto& bone = bones[num];
        auto& chain = chains.emplace_back();
        chainBones(skeleton, bone->get_id(), chain, true);
    }

    return true;
}


/* ------------------------------------------------------------------
 *  Рекурсивный поиск цепочки кости.
 * ------------------------------------------------------------------*/
bool Skeleton::chainBones(const Bone& bone,
        const ed::string& final_bone_id,
        ed::vector<uint32_t>& chain,
        bool b_first)
{
        if (bone.get_id() == final_bone_id) return true;

        for (auto& child : bone.get_child())
        {
            if (chainBones(child, final_bone_id, chain, false))
            {
                chain.push_back(bone_names[child.get_id()]);
                if (b_first)
                {
                    chain.push_back(bone_names[bone.get_id()]);
                }
                return true;
            }
        }
        return false;
}

/* ------------------------------------------------------------------
 *  Получаем мировую позицию кости.
 *  Реализация: цепочка от заданной кости к корню; позиция получается
 *  от корня складыванием смещений (длина + ориентация родителя).
 * ------------------------------------------------------------------*/
osg::Vec3d Skeleton::getWorldPos(const Bone* bone)
{
        if (!bone) return world_root_position;

        // Корень – позиция корневой точки скелета
        if (bone == &skeleton) return world_root_position;

        const auto found = bone_names.find(bone->get_id());
        if (found == bone_names.end() || found->second >= chains.size())
            return world_root_position;

        const auto& chain = chains[found->second];

        if (chain.empty() || chain.front() != found->second) return world_root_position;

        for (size_t index : chain)
        {
            if (index >= bones.size() || !bones[index]) return world_root_position;
        }

        ChainFk fk(bones, world_root_position);
        fk.reset(chain.size());

        return fk.world_position(chain, 0);
}
