#include "animation/animationBlend.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "luaTable.h"

namespace
{
    using anim::BlendAxis;
    using anim::BlendSpace;
    using anim::PrincipalMotion;
    using anim::lua::Token;
    using anim::lua::TokenKind;
    using anim::lua::Value;

    // «бленд-спейс некорректен: <path> (<причина>)».
    std::string malformed(const std::string& path, const std::string& reason)
    {
        return "бленд-спейс некорректен: " + path + " (" + reason + ")";
    }

    std::string at(size_t line, const std::string& what)
    {
        return "строка " + std::to_string(line) + ": " + what;
    }

    bool isNumber(const Value& value)
    {
        return value.kind == Value::Kind::Number && std::isfinite(value.number);
    }

    // Читает файл целиком, байты как есть.
    bool readTextFile(const std::string& path, std::string& text, std::string& reason)
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(std::filesystem::path(path), ec))
        {
            reason = "файл не найден";
            return false;
        }

        std::ifstream file(std::filesystem::path(path), std::ios::binary);
        if (!file)
        {
            reason = "файл не открылся";
            return false;
        }

        std::ostringstream buffer;
        buffer << file.rdbuf();
        if (file.bad())
        {
            reason = "файл не прочитан";
            return false;
        }
        text = buffer.str();
        return true;
    }

    // Ось: таблица {name = '...', default_value = ...}.
    bool readAxis(const Value& table, const char* fieldName, BlendAxis& axis, std::string& reason)
    {
        const Value* field = table.field(fieldName);
        if (field == nullptr)
        {
            reason = at(table.line, std::string("нет поля ") + fieldName);
            return false;
        }
        if (field->kind != Value::Kind::Table)
        {
            reason = at(field->line, std::string("поле ") + fieldName + ": ожидалась таблица {name = ..., default_value = ...}");
            return false;
        }

        const Value* name = field->field("name");
        if (name != nullptr)
        {
            if (name->kind != Value::Kind::String)
            {
                reason = at(name->line, std::string("поле ") + fieldName + ".name: ожидалась строка");
                return false;
            }
            axis.name = name->text;
        }

        const Value* defaultValue = field->field("default_value");
        if (defaultValue != nullptr)
        {
            if (!isNumber(*defaultValue))
            {
                reason = at(defaultValue->line, std::string("поле ") + fieldName + ".default_value: ожидалось число");
                return false;
            }
            axis.defaultValue = defaultValue->number;
        }
        return true;
    }

    // Текст функции principal_motion.fun: «function (p) return TranslationMatrix(a, b, c); end»,
    // где ровно один аргумент — формальный параметр p, остальные — числа.
    // Другая функция — ошибка: её смысл загрузчику неизвестен.
    bool readTranslation(const Value& function, const std::string& parameter,
                         PrincipalMotion& motion, std::string& reason)
    {
        anim::lua::Lexer lexer(function.text);
        std::vector<Token> tokens;
        for (Token token = lexer.next(); token.kind != TokenKind::End; token = lexer.next())
            tokens.push_back(std::move(token));
        if (!lexer.error().empty())
        {
            reason = at(function.line, "поле principal_motion.fun: " + lexer.error());
            return false;
        }

        // Курсор по токенам; за концом списка читается пустой токен.
        const Token endToken;
        size_t index = 0;
        const auto peek = [&]() -> const Token& { return index < tokens.size() ? tokens[index] : endToken; };
        const auto is = [&](TokenKind kind) { return peek().kind == kind; };
        const auto isWord = [&](const char* text) {
            return peek().kind == TokenKind::Identifier && peek().text == text;
        };
        const auto isSymbol = [&](char symbol) {
            return peek().kind == TokenKind::Symbol && peek().text.size() == 1 && peek().text[0] == symbol;
        };

        const std::string expected = "поле principal_motion.fun: ожидалось «function (param) return TranslationMatrix(...) end»";
        const auto fail = [&]() { reason = at(function.line, expected); return false; };

        // function ( p ) return TranslationMatrix (
        if (!isWord("function")) return fail();
        ++index;
        if (!isSymbol('(')) return fail();
        ++index;
        if (!is(TokenKind::Identifier)) return fail();
        const std::string formal = tokens[index++].text;
        if (!isSymbol(')')) return fail();
        ++index;
        if (!isWord("return")) return fail();
        ++index;
        if (!is(TokenKind::Identifier)) return fail();
        const std::string name = tokens[index++].text;
        if (name != "TranslationMatrix")
        {
            reason = at(function.line, "поле principal_motion.fun: функция " + name +
                                       " не поддерживается, ожидалась TranslationMatrix");
            return false;
        }
        if (!isSymbol('(')) return fail();
        ++index;

        // Аргументы через запятую: от одного до трёх, ровно один — параметр.
        int parameterUses = 0;
        int axis = 0;
        for (; axis < 3; ++axis)
        {
            if (axis > 0)
            {
                if (!isSymbol(','))
                    break;              // конец списка аргументов
                ++index;
            }

            if (is(TokenKind::Number))
            {
                motion.offset[axis] = tokens[index++].number;
            }
            else if (isSymbol('-') && index + 1 < tokens.size() && tokens[index + 1].kind == TokenKind::Number)
            {
                // Унарный минус числа, как в Lua.
                motion.offset[axis] = -tokens[index + 1].number;
                index += 2;
            }
            else if (isWord(formal.c_str()))
            {
                motion.direction[axis] = 1.0;
                ++parameterUses;
                ++index;
            }
            else
            {
                reason = at(function.line, "поле principal_motion.fun: аргумент " + std::to_string(axis + 1) +
                                           " TranslationMatrix: ожидался " + formal + " или число");
                return false;
            }
        }
        if (axis == 0)
            return fail();

        // ) [;] end — и ничего далее.
        if (!isSymbol(')')) return fail();
        ++index;
        if (isSymbol(';'))
            ++index;
        if (!isWord("end")) return fail();
        ++index;
        if (index != tokens.size()) return fail();

        if (parameterUses != 1)
        {
            reason = at(function.line, "поле principal_motion.fun: параметр " + formal +
                                       " должен входить в сдвиг ровно один раз");
            return false;
        }
        motion.parameter = parameter;
        return true;
    }

    // Таблица файла → поля модели; false — причина в reason.
    bool readBlend(const Value& table, BlendSpace& blend, std::string& reason)
    {
        const Value* name = table.field("name");
        if (name == nullptr)
        {
            reason = at(table.line, "нет поля name");
            return false;
        }
        if (name->kind != Value::Kind::String || name->text.empty())
        {
            reason = at(name->line, "поле name: ожидалась непустая строка");
            return false;
        }
        blend.name = name->text;

        const Value* type = table.field("type");
        if (type == nullptr)
        {
            reason = at(table.line, "нет поля type");
            return false;
        }
        if (type->kind != Value::Kind::String)
        {
            reason = at(type->line, "поле type: ожидалась строка '1D', '2D' или 'gesture'");
            return false;
        }
        if (type->text == "1D")
            blend.type = anim::BlendType::OneD;
        else if (type->text == "2D")
            blend.type = anim::BlendType::TwoD;
        else if (type->text == "gesture")
            blend.type = anim::BlendType::Gesture;
        else
        {
            reason = at(type->line, "поле type: неизвестное значение '" + type->text + "', ожидалось '1D', '2D' или 'gesture'");
            return false;
        }

        // Отсутствующее поле в Lua ложно: loop без поля — false.
        const Value* loop = table.field("loop");
        if (loop != nullptr)
        {
            if (loop->kind != Value::Kind::Boolean)
            {
                reason = at(loop->line, "поле loop: ожидалось true или false");
                return false;
            }
            blend.loop = loop->boolean;
        }

        if (!readAxis(table, "x_axis", blend.xAxis, reason))
            return false;
        if (!readAxis(table, "y_axis", blend.yAxis, reason))
            return false;
        if (blend.axisCount() == 0)
        {
            reason = at(table.line, "нет ни одной оси с именем (x_axis и y_axis пусты)");
            return false;
        }

        // Узлы — элементы массива таблицы.
        if (table.items.empty())
        {
            reason = at(table.line, "нет узлов {x = ..., y = ..., animation = ...}");
            return false;
        }
        blend.samples.reserve(table.items.size());
        for (const Value& item : table.items)
        {
            if (item.kind != Value::Kind::Table)
            {
                reason = at(item.line, "узел: ожидалась таблица {x = ..., y = ..., animation = ...}");
                return false;
            }

            const Value* x = item.field("x");
            const Value* y = item.field("y");
            if (x == nullptr || !isNumber(*x))
            {
                reason = at(x != nullptr ? x->line : item.line, "узел: поле x: ожидалось число");
                return false;
            }
            if (y == nullptr || !isNumber(*y))
            {
                reason = at(y != nullptr ? y->line : item.line, "узел: поле y: ожидалось число");
                return false;
            }

            const Value* animation = item.field("animation");
            if (animation == nullptr || animation->kind != Value::Kind::String || animation->text.empty())
            {
                reason = at(animation != nullptr ? animation->line : item.line, "узел: поле animation: ожидалась непустая строка");
                return false;
            }
            blend.samples.push_back(anim::BlendSample{x->number, y->number, animation->text});
        }

        // Главное движение необязательно.
        const Value* motion = table.field("principal_motion");
        if (motion != nullptr)
        {
            if (motion->kind != Value::Kind::Table)
            {
                reason = at(motion->line, "поле principal_motion: ожидалась таблица {params = {...}, fun = function ... end}");
                return false;
            }

            const Value* params = motion->field("params");
            if (params == nullptr || params->kind != Value::Kind::Table || params->items.size() != 1 ||
                params->items.front().kind != Value::Kind::String || params->items.front().text.empty())
            {
                reason = at(params != nullptr ? params->line : motion->line, "поле principal_motion.params: ожидался один параметр {'имя'}");
                return false;
            }

            const Value* fun = motion->field("fun");
            if (fun == nullptr || fun->kind != Value::Kind::Function)
            {
                reason = at(fun != nullptr ? fun->line : motion->line, "поле principal_motion.fun: ожидалась функция");
                return false;
            }

            PrincipalMotion parsed;
            parsed.parameter = params->items.front().text;
            if (!readTranslation(*fun, parsed.parameter, parsed, reason))
                return false;
            blend.principalMotion = parsed;
            blend.hasPrincipalMotion = true;
        }
        return true;
    }
} // namespace

namespace anim
{
    bool loadBlendSpace(const std::string& path, BlendSpace& blend, std::string& error)
    {
        if (path.empty())
        {
            error = "не задан путь к файлу бленд-спейса";
            return false;
        }

        std::string text;
        std::string reason;
        if (!readTextFile(path, text, reason))
        {
            error = "не удалось прочитать файл бленд-спейса: " + path + " (" + reason + ")";
            return false;
        }

        Value table;
        if (!lua::readTable(text, table, reason))
        {
            error = malformed(path, reason);
            return false;
        }

        // Бленд собирается в локальный объект и перемещается в blend только при успехе.
        BlendSpace loaded;
        loaded.fileName = std::filesystem::path(path).stem().string();
        if (!readBlend(table, loaded, reason))
        {
            error = malformed(path, reason);
            return false;
        }

        blend = std::move(loaded);
        error.clear();
        return true;
    }
} // namespace anim
