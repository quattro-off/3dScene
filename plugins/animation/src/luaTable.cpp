#include "luaTable.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace anim::lua
{
    namespace
    {
        constexpr char kEnd = '\0';

        // Символ в позиции position; за концом текста — kEnd.
        char charAt(const std::string& text, size_t position)
        {
            return position < text.size() ? text[position] : kEnd;
        }

        bool isSpace(char c)
        {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
        }

        bool isDigit(char c) { return c >= '0' && c <= '9'; }

        bool isHexDigit(char c)
        {
            return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }

        bool isIdentifierStart(char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        }

        bool isIdentifierChar(char c) { return isIdentifierStart(c) || isDigit(c); }

        // Слова, которые не бывают именем поля: значения и начало функции.
        bool isKeyword(const std::string& word)
        {
            return word == "true" || word == "false" || word == "nil" || word == "function";
        }

        // Ключевые слова, открывающие блок, закрытый end (тело функции
        // пропускается по парности блоков).
        bool opensBlock(const std::string& word)
        {
            return word == "function" || word == "if" || word == "for" || word == "while" || word == "do";
        }

        std::ptrdiff_t offset(size_t position) { return static_cast<std::ptrdiff_t>(position); }
    } // namespace

    // --- Lexer ---------------------------------------------------------------------------

    Lexer::Lexer(const std::string& text) : text_(text)
    {
        // BOM UTF-8 (файл, сохранённый Блокнотом) пропускается.
        if (text_.compare(0, 3, "\xEF\xBB\xBF") == 0)
            position_ = 3;
        token_ = scan();
    }

    Token Lexer::next()
    {
        const Token current = token_;
        token_ = scan();
        return current;
    }

    void Lexer::skipBlank()
    {
        for (;;)
        {
            while (isSpace(charAt(text_, position_)))
            {
                if (charAt(text_, position_) == '\n')
                    ++line_;
                ++position_;
            }

            if (charAt(text_, position_) != '-' || charAt(text_, position_ + 1) != '-')
                return;
            position_ += 2;

            if (charAt(text_, position_) == '[' && charAt(text_, position_ + 1) == '[')
            {
                // Длинный комментарий --[[ ... ]].
                const size_t close = text_.find("]]", position_ + 2);
                const size_t end = close == std::string::npos ? text_.size() : close + 2;
                line_ += static_cast<size_t>(
                    std::count(text_.begin() + offset(position_), text_.begin() + offset(end), '\n'));
                position_ = end;
            }
            else
            {
                // Комментарий до конца строки.
                while (charAt(text_, position_) != kEnd && charAt(text_, position_) != '\n')
                    ++position_;
            }
        }
    }

    Token Lexer::scan()
    {
        // После ошибки лексера текст дальше не читается.
        if (!error_.empty())
            return Token{};

        skipBlank();

        Token token;
        token.line = line_;
        token.begin = position_;
        const char c = charAt(text_, position_);

        if (c == kEnd)
        {
            token.kind = TokenKind::End;
            token.end = position_;
            return token;
        }

        if (isIdentifierStart(c))
        {
            while (isIdentifierChar(charAt(text_, position_)))
                ++position_;
            token.kind = TokenKind::Identifier;
            token.text = text_.substr(token.begin, position_ - token.begin);
            token.end = position_;
            return token;
        }

        if (isDigit(c) || (c == '.' && isDigit(charAt(text_, position_ + 1))))
        {
            size_t end = position_;
            if (c == '0' && (charAt(text_, end + 1) == 'x' || charAt(text_, end + 1) == 'X'))
            {
                end += 2;
                while (isHexDigit(charAt(text_, end)))
                    ++end;
            }
            else
            {
                while (isDigit(charAt(text_, end)))
                    ++end;
                if (charAt(text_, end) == '.')
                {
                    ++end;
                    while (isDigit(charAt(text_, end)))
                        ++end;
                }
                if (charAt(text_, end) == 'e' || charAt(text_, end) == 'E')
                {
                    size_t exponent = end + 1;
                    if (charAt(text_, exponent) == '+' || charAt(text_, exponent) == '-')
                        ++exponent;
                    if (isDigit(charAt(text_, exponent)))
                    {
                        end = exponent;
                        while (isDigit(charAt(text_, end)))
                            ++end;
                    }
                }
            }
            token.kind = TokenKind::Number;
            token.text = text_.substr(token.begin, end - token.begin);
            token.number = std::strtod(token.text.c_str(), nullptr);
            position_ = end;
            token.end = end;
            return token;
        }

        if (c == '\'' || c == '"')
        {
            const char quote = c;
            ++position_;
            std::string value;
            for (;;)
            {
                const char s = charAt(text_, position_);
                if (s == kEnd || s == '\n')
                    break;      // незакрытая строка

                if (s == quote)
                {
                    ++position_;
                    token.kind = TokenKind::String;
                    token.text = std::move(value);
                    token.end = position_;
                    return token;
                }

                if (s == '\\')
                {
                    const char escaped = charAt(text_, position_ + 1);
                    switch (escaped)
                    {
                    case 'n': value += '\n'; break;
                    case 't': value += '\t'; break;
                    case 'r': value += '\r'; break;
                    case 'a': value += '\a'; break;
                    case 'b': value += '\b'; break;
                    case 'f': value += '\f'; break;
                    case 'v': value += '\v'; break;
                    case kEnd: break;
                    default:  value += escaped; break;    // \\ \' \" и прочие — сам символ
                    }
                    if (escaped == kEnd)
                        break;  // незакрытая строка
                    position_ += 2;
                    continue;
                }

                value += s;
                ++position_;
            }

            error_ = "незакрытая строка";
            errorLine_ = token.line;
            return Token{};
        }

        token.kind = TokenKind::Symbol;
        token.text.assign(1, c);
        token.end = position_ + 1;
        ++position_;
        return token;
    }

    // --- Parser --------------------------------------------------------------------------

    namespace
    {
        // «[local] имя = { поля }»: поля таблицы по правилам конструктора Lua
        // (name = value, элементы массива; разделители , и ;), значения —
        // строка, число, унарный минус числа, true/false/nil, таблица, функция.
        class Parser
        {
        public:
            explicit Parser(const std::string& text) : lexer_(text) {}

            bool read(Value& table, std::string& error)
            {
                if (peek().kind == TokenKind::Identifier && peek().text == "local")
                    lexer_.next();

                if (peek().kind != TokenKind::Identifier)
                {
                    fail(peek().line, "ожидалось «имя = { ... }»");
                    error = error_;
                    return false;
                }
                lexer_.next();

                if (!isSymbol(peek(), '='))
                {
                    fail(peek().line, "ожидался «=» после имени");
                    error = error_;
                    return false;
                }
                lexer_.next();

                Value parsed;
                if (!parseValue(parsed))
                {
                    error = error_;
                    return false;
                }
                if (parsed.kind != Value::Kind::Table)
                {
                    fail(parsed.line, "ожидалась таблица «{ ... }»");
                    error = error_;
                    return false;
                }
                table = std::move(parsed);
                return true;
            }

        private:
            void fail(size_t line, const std::string& what)
            {
                error_ = "строка " + std::to_string(line) + ": " + what;
            }

            // Неожиданный токен: ошибка лексера (незакрытая строка), конец файла
            // или «ожидалось ..., получено «токен»».
            void failUnexpected(const Token& token, const std::string& what)
            {
                if (!lexer_.error().empty())
                    fail(lexer_.errorLine(), lexer_.error());
                else if (token.kind == TokenKind::End)
                    fail(token.line, "неожиданный конец файла: " + what);
                else
                    fail(token.line, what + ", получено «" + token.text + "»");
            }

            const Token& peek() const { return lexer_.peek(); }

            static bool isSymbol(const Token& token, char symbol)
            {
                return token.kind == TokenKind::Symbol && token.text.size() == 1 && token.text[0] == symbol;
            }

            bool parseValue(Value& out)
            {
                const Token token = peek();
                out.line = token.line;

                switch (token.kind)
                {
                case TokenKind::String:
                    out.kind = Value::Kind::String;
                    out.text = token.text;
                    lexer_.next();
                    return true;

                case TokenKind::Number:
                    out.kind = Value::Kind::Number;
                    out.number = token.number;
                    lexer_.next();
                    return true;

                case TokenKind::Identifier:
                    if (token.text == "true" || token.text == "false")
                    {
                        out.kind = Value::Kind::Boolean;
                        out.boolean = token.text == "true";
                        lexer_.next();
                        return true;
                    }
                    if (token.text == "nil")
                    {
                        lexer_.next();        // kind остаётся Nil
                        return true;
                    }
                    if (token.text == "function")
                        return parseFunction(out);
                    fail(token.line, "ожидалось значение, получено «" + token.text + "»");
                    return false;

                case TokenKind::Symbol:
                    if (token.text == "{")
                        return parseTable(out);
                    if (token.text == "-")
                    {
                        // Унарный минус числа.
                        lexer_.next();
                        const Token number = peek();
                        if (number.kind != TokenKind::Number)
                        {
                            failUnexpected(number, "ожидалось число после «-»");
                            return false;
                        }
                        out.kind = Value::Kind::Number;
                        out.number = -number.number;
                        lexer_.next();
                        return true;
                    }
                    fail(token.line, "ожидалось значение, получено «" + token.text + "»");
                    return false;

                case TokenKind::End:
                    failUnexpected(token, "ожидалось значение");
                    return false;
                }
                fail(token.line, "ожидалось значение");
                return false;
            }

            // { [поле (разделитель поле)* [разделитель]] }: разделитель , или ;.
            bool parseTable(Value& out)
            {
                out.kind = Value::Kind::Table;
                lexer_.next();        // {

                if (isSymbol(peek(), '}'))
                {
                    lexer_.next();
                    return true;
                }

                for (;;)
                {
                    if (!parseField(out))
                        return false;

                    const Token token = peek();
                    if (isSymbol(token, ',') || isSymbol(token, ';'))
                    {
                        lexer_.next();
                        if (isSymbol(peek(), '}'))
                        {
                            lexer_.next();    // завершающий разделитель
                            return true;
                        }
                        continue;
                    }
                    if (isSymbol(token, '}'))
                    {
                        lexer_.next();
                        return true;
                    }
                    if (token.kind == TokenKind::End)
                    {
                        failUnexpected(token, "незакрытая таблица «{»");
                        return false;
                    }
                    fail(token.line, "ожидался «,» или «}» после поля таблицы, получено «" + token.text + "»");
                    return false;
                }
            }

            bool parseField(Value& table)
            {
                const Token token = peek();
                if (token.kind == TokenKind::End)
                {
                    failUnexpected(token, "незакрытая таблица «{»");
                    return false;
                }

                // Именованное поле: за идентификатором стоит «=».
                if (token.kind == TokenKind::Identifier && !isKeyword(token.text))
                {
                    Lexer lookahead = lexer_;
                    lookahead.next();
                    if (isSymbol(lookahead.peek(), '='))
                    {
                        lexer_.next();        // имя
                        lexer_.next();        // =
                        Value value;
                        if (!parseValue(value))
                            return false;
                        table.fields.emplace_back(token.text, std::move(value));
                        return true;
                    }
                }

                if (isSymbol(token, '['))
                {
                    fail(token.line, "поле с ключом в квадратных скобках не поддерживается");
                    return false;
                }

                Value value;
                if (!parseValue(value))
                    return false;
                table.items.push_back(std::move(value));
                return true;
            }

            // function ... end: тело пропускается по парности блоков, значение —
            // исходный текст функции.
            bool parseFunction(Value& out)
            {
                const size_t begin = peek().begin;
                lexer_.next();        // function

                int depth = 1;
                for (;;)
                {
                    const Token token = peek();
                    if (token.kind == TokenKind::End)
                    {
                        failUnexpected(token, "функция без «end»");
                        return false;
                    }

                    bool closed = false;
                    if (token.kind == TokenKind::Identifier)
                    {
                        if (opensBlock(token.text))
                            ++depth;
                        else if (token.text == "end")
                            closed = true;
                    }
                    lexer_.next();

                    if (closed)
                    {
                        --depth;
                        if (depth == 0)
                        {
                            out.kind = Value::Kind::Function;
                            out.text = lexer_.text().substr(begin, token.end - begin);
                            return true;
                        }
                    }
                }
            }

            Lexer lexer_;
            std::string error_;
        };
    } // namespace

    const Value* Value::field(const char* name) const
    {
        for (auto field = fields.rbegin(); field != fields.rend(); ++field)
            if (field->first == name)
                return &field->second;
        return nullptr;
    }

    bool readTable(const std::string& text, Value& table, std::string& error)
    {
        Parser parser(text);
        return parser.read(table, error);
    }
} // namespace anim::lua
