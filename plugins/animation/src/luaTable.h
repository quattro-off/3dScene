#pragma once

// Чтение таблицы Lua из текста файла — подмножество языка, которым записаны
// таблицы данных анимаций (бленд-спейсы *.lua, спецификация Animation v1.0
// § 3.4). Файл читается до первой таблицы: «[local] name = { ... }»; остаток
// файла (присваивание глобальной переменной, return) пропускается. Значения:
// строки, числа, true/false/nil, вложенные таблицы; функция записывается как
// исходный текст «function ... end» — её смысл знает загрузчик.
// Внутренний заголовок цели animation_core: наружу выходят модели и
// загрузчики открытых заголовков.

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace anim::lua
{
    enum class TokenKind { End, Identifier, Number, String, Symbol };

    struct Token
    {
        TokenKind kind = TokenKind::End;
        std::string text;      // Identifier, Symbol: символ; String: значение без кавычек; Number: запись числа
        double number = 0.0;   // Number
        size_t line = 1;       // строка начала токена, с 1
        size_t begin = 0;      // смещение начала токена в тексте
        size_t end = 0;        // смещение конца токена (за последним символом)
    };

    // Лексер Lua-таблиц: пробелы, комментарии (-- и --[[ ]]), идентификаторы,
    // числа (десятичные, с показателем, шестнадцатеричные), строки в одинарных
    // и двойных кавычках с escape-последовательностями, одиночные символы.
    // Ошибка (незакрытая строка) останавливает лексер: далее только End.
    class Lexer
    {
    public:
        explicit Lexer(const std::string& text);

        const Token& peek() const { return token_; }
        Token next();

        const std::string& text() const { return text_; }

        // Текст ошибки лексера; пуст, если ошибки не было.
        const std::string& error() const { return error_; }
        size_t errorLine() const { return errorLine_; }

    private:
        void skipBlank();
        Token scan();

        const std::string& text_;
        size_t position_ = 0;
        size_t line_ = 1;
        Token token_;
        std::string error_;
        size_t errorLine_ = 1;
    };

    // Значение Lua: nil, boolean, number, string, таблица или функция.
    struct Value
    {
        enum class Kind { Nil, Boolean, Number, String, Table, Function };

        // Именованное поле таблицы; позиционные элементы — items.
        using Field = std::pair<std::string, Value>;

        Kind kind = Kind::Nil;
        bool boolean = false;         // Boolean
        double number = 0.0;          // Number
        std::string text;             // String: значение; Function: исходный текст «function ... end»
        std::vector<Field> fields;    // Table: именованные поля в порядке файла
        std::vector<Value> items;     // Table: элементы массива в порядке файла
        size_t line = 1;              // строка начала значения

        // Поле таблицы по имени; при повторе — последнее присваивание, как в
        // Lua. nullptr — поля нет.
        const Value* field(const char* name) const;
    };

    // Читает первую таблицу файла: «[local] идентификатор = { ... }».
    // false — синтаксическая ошибка, текст с номером строки в error; table не
    // меняется.
    bool readTable(const std::string& text, Value& table, std::string& error);
} // namespace anim::lua
