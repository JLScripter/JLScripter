#include "tooling/language/language_kit.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <variant>

namespace fs = std::filesystem;

namespace LanguageKit
{
    namespace
    {
        using RuntimeValue = std::variant<std::monostate, double, std::string, bool>;

        bool contains(const std::vector<std::string> &values, const std::string &value)
        {
            return std::find(values.begin(), values.end(), value) != values.end();
        }

        std::string canonicalKeyword(const Definition &definition, const std::string &word)
        {
            for (const auto &entry : definition.keywords)
                if (contains(entry.second, word))
                    return entry.first;
            return {};
        }

        std::string valueText(const RuntimeValue &value)
        {
            if (std::holds_alternative<std::monostate>(value))
                return "null";
            if (const auto *number = std::get_if<double>(&value))
            {
                std::ostringstream out;
                if (std::floor(*number) == *number)
                    out << static_cast<long long>(*number);
                else
                    out << *number;
                return out.str();
            }
            if (const auto *text = std::get_if<std::string>(&value))
                return *text;
            return std::get<bool>(value) ? "true" : "false";
        }

        bool truthy(const RuntimeValue &value)
        {
            if (const auto *boolean = std::get_if<bool>(&value))
                return *boolean;
            if (const auto *number = std::get_if<double>(&value))
                return *number != 0;
            if (const auto *text = std::get_if<std::string>(&value))
                return !text->empty();
            return false;
        }

        double number(const RuntimeValue &value, int line)
        {
            if (const auto *result = std::get_if<double>(&value))
                return *result;
            throw std::runtime_error("ML201 linha " + std::to_string(line) + ": operação exige número.");
        }

        enum class ExprKind
        {
            Literal,
            Identifier,
            Binary,
            Call
        };
        struct Expr
        {
            ExprKind kind = ExprKind::Literal;
            RuntimeValue literal;
            std::string text;
            int line = 1;
            std::unique_ptr<Expr> left;
            std::unique_ptr<Expr> right;
            std::vector<std::unique_ptr<Expr>> arguments;
        };

        enum class StatementKind
        {
            Variable,
            Print,
            If,
            Function,
            Return,
            Expression
        };
        struct Statement
        {
            StatementKind kind = StatementKind::Expression;
            std::string name;
            int line = 1;
            std::vector<std::string> parameters;
            std::unique_ptr<Expr> expression;
            std::vector<std::unique_ptr<Statement>> body;
            std::vector<std::unique_ptr<Statement>> alternate;
        };

        class Parser
        {
        public:
            Parser(const Definition &definition, std::vector<TokenInfo> tokens)
                : definition(definition), tokens(std::move(tokens)) {}

            std::vector<std::unique_ptr<Statement>> parse()
            {
                std::vector<std::unique_ptr<Statement>> result;
                skipSeparators();
                while (!is("eof"))
                {
                    result.push_back(statement());
                    skipSeparators();
                }
                return result;
            }

        private:
            const Definition &definition;
            std::vector<TokenInfo> tokens;
            std::size_t current = 0;

            const TokenInfo &peek(std::size_t offset = 0) const
            {
                return tokens[std::min(current + offset, tokens.size() - 1)];
            }
            bool is(const std::string &type) const { return peek().type == type; }
            bool symbol(const std::string &value) const { return peek().value == value; }
            bool keyword(const std::string &canonical) const
            {
                return peek().type == "keyword" && canonicalKeyword(definition, peek().value) == canonical;
            }
            TokenInfo take()
            {
                TokenInfo token = peek();
                if (current + 1 < tokens.size())
                    ++current;
                return token;
            }
            TokenInfo expectValue(const std::string &value, const std::string &message)
            {
                if (!symbol(value))
                    fail(message);
                return take();
            }
            TokenInfo expectType(const std::string &type, const std::string &message)
            {
                if (!is(type))
                    fail(message);
                return take();
            }
            [[noreturn]] void fail(const std::string &message) const
            {
                throw std::runtime_error("ML101 " + peek().file + ":" + std::to_string(peek().line) + ":" +
                                         std::to_string(peek().column) + ": " + message +
                                         " Encontrado '" + peek().value + "'.");
            }
            void skipSeparators()
            {
                while (is("separator"))
                    take();
            }

            std::unique_ptr<Statement> statement()
            {
                if (keyword("variable"))
                    return variableStatement();
                if (keyword("print"))
                    return printStatement();
                if (keyword("if"))
                    return ifStatement();
                if (keyword("function"))
                    return functionStatement();
                if (keyword("return"))
                    return returnStatement();
                auto result = std::make_unique<Statement>();
                result->line = peek().line;
                result->expression = expression();
                return result;
            }

            std::unique_ptr<Statement> variableStatement()
            {
                const TokenInfo start = take();
                const TokenInfo name = expectType("identifier", "esperado nome da variável.");
                expectValue("=", "esperado '=' após o nome da variável.");
                auto result = std::make_unique<Statement>();
                result->kind = StatementKind::Variable;
                result->name = name.value;
                result->line = start.line;
                result->expression = expression();
                return result;
            }

            std::unique_ptr<Statement> printStatement()
            {
                const TokenInfo start = take();
                auto result = std::make_unique<Statement>();
                result->kind = StatementKind::Print;
                result->line = start.line;
                if (symbol("("))
                {
                    take();
                    result->expression = expression();
                    expectValue(")", "esperado ')' após valor de saída.");
                }
                else
                    result->expression = expression();
                return result;
            }

            std::vector<std::unique_ptr<Statement>> block()
            {
                expectValue("{", "esperado '{' para iniciar bloco.");
                skipSeparators();
                std::vector<std::unique_ptr<Statement>> result;
                while (!symbol("}") && !is("eof"))
                {
                    result.push_back(statement());
                    skipSeparators();
                }
                expectValue("}", "esperado '}' para terminar bloco.");
                return result;
            }

            std::unique_ptr<Statement> ifStatement()
            {
                const TokenInfo start = take();
                auto result = std::make_unique<Statement>();
                result->kind = StatementKind::If;
                result->line = start.line;
                const bool parenthesized = symbol("(");
                if (parenthesized)
                    take();
                result->expression = expression();
                if (parenthesized)
                    expectValue(")", "esperado ')' após condição.");
                skipSeparators();
                result->body = block();
                skipSeparators();
                if (keyword("else"))
                {
                    take();
                    skipSeparators();
                    result->alternate = block();
                }
                return result;
            }

            std::unique_ptr<Statement> functionStatement()
            {
                const TokenInfo start = take();
                const TokenInfo name = expectType("identifier", "esperado nome da função.");
                expectValue("(", "esperado '(' após nome da função.");
                auto result = std::make_unique<Statement>();
                result->kind = StatementKind::Function;
                result->line = start.line;
                result->name = name.value;
                if (!symbol(")"))
                {
                    do
                    {
                        result->parameters.push_back(expectType("identifier", "esperado parâmetro.").value);
                        if (!symbol(","))
                            break;
                        take();
                    } while (true);
                }
                expectValue(")", "esperado ')' após parâmetros.");
                skipSeparators();
                result->body = block();
                return result;
            }

            std::unique_ptr<Statement> returnStatement()
            {
                const TokenInfo start = take();
                auto result = std::make_unique<Statement>();
                result->kind = StatementKind::Return;
                result->line = start.line;
                result->expression = expression();
                return result;
            }

            std::unique_ptr<Expr> expression(int minimumPrecedence = 0)
            {
                auto left = primary();
                while (is("operator"))
                {
                    const auto found = definition.operators.find(peek().value);
                    if (found == definition.operators.end() || found->second.type != "binary" ||
                        found->second.precedence < minimumPrecedence)
                        break;
                    const TokenInfo operation = take();
                    const int next = found->second.precedence + (found->second.associativity == "right" ? 0 : 1);
                    auto node = std::make_unique<Expr>();
                    node->kind = ExprKind::Binary;
                    node->text = operation.value;
                    node->line = operation.line;
                    node->left = std::move(left);
                    node->right = expression(next);
                    left = std::move(node);
                }
                return left;
            }

            std::unique_ptr<Expr> primary()
            {
                const TokenInfo token = take();
                auto result = std::make_unique<Expr>();
                result->line = token.line;
                if (token.type == "number")
                    result->literal = std::stod(token.value);
                else if (token.type == "string")
                    result->literal = token.value;
                else if (token.type == "identifier")
                {
                    result->kind = ExprKind::Identifier;
                    result->text = token.value;
                    if (symbol("("))
                    {
                        take();
                        result->kind = ExprKind::Call;
                        if (!symbol(")"))
                        {
                            do
                            {
                                result->arguments.push_back(expression());
                                if (!symbol(","))
                                    break;
                                take();
                            } while (true);
                        }
                        expectValue(")", "esperado ')' após argumentos.");
                    }
                }
                else if (token.value == "(")
                {
                    result = expression();
                    expectValue(")", "esperado ')' após expressão.");
                }
                else
                    fail("esperada expressão.");
                return result;
            }
        };

        enum class Op
        {
            Push,
            Load,
            Store,
            Add,
            Subtract,
            Multiply,
            Divide,
            Equal,
            NotEqual,
            Less,
            LessEqual,
            Greater,
            GreaterEqual,
            Print,
            Pop,
            JumpIfFalse,
            Jump,
            Call,
            Return,
            Halt
        };
        struct Instruction
        {
            Op op = Op::Halt;
            RuntimeValue value;
            std::string text;
            int argument = 0;
            int line = 1;
        };
        struct FunctionCode
        {
            std::vector<std::string> parameters;
            std::vector<Instruction> code;
        };
        struct Program
        {
            std::vector<Instruction> code;
            std::map<std::string, FunctionCode> functions;
        };

        class BytecodeBuilder
        {
        public:
            Program build(const std::vector<std::unique_ptr<Statement>> &statements)
            {
                Program program;
                for (const auto &statement : statements)
                {
                    if (statement->kind == StatementKind::Function)
                    {
                        FunctionCode function;
                        function.parameters = statement->parameters;
                        compileStatements(statement->body, function.code);
                        function.code.push_back({Op::Push, std::monostate{}, {}, 0, statement->line});
                        function.code.push_back({Op::Return, {}, {}, 0, statement->line});
                        if (!program.functions.emplace(statement->name, std::move(function)).second)
                            throw std::runtime_error("ML301 linha " + std::to_string(statement->line) +
                                                     ": função duplicada '" + statement->name + "'.");
                    }
                    else
                        compileStatement(*statement, program.code);
                }
                program.code.push_back({Op::Halt, {}, {}, 0, 1});
                return program;
            }

        private:
            void compileStatements(const std::vector<std::unique_ptr<Statement>> &statements,
                                   std::vector<Instruction> &code)
            {
                for (const auto &statement : statements)
                    compileStatement(*statement, code);
            }

            void compileStatement(const Statement &statement, std::vector<Instruction> &code)
            {
                switch (statement.kind)
                {
                case StatementKind::Variable:
                    compileExpression(*statement.expression, code);
                    code.push_back({Op::Store, {}, statement.name, 0, statement.line});
                    break;
                case StatementKind::Print:
                    compileExpression(*statement.expression, code);
                    code.push_back({Op::Print, {}, {}, 0, statement.line});
                    break;
                case StatementKind::Expression:
                    compileExpression(*statement.expression, code);
                    code.push_back({Op::Pop, {}, {}, 0, statement.line});
                    break;
                case StatementKind::Return:
                    compileExpression(*statement.expression, code);
                    code.push_back({Op::Return, {}, {}, 0, statement.line});
                    break;
                case StatementKind::If:
                {
                    compileExpression(*statement.expression, code);
                    const std::size_t falseJump = code.size();
                    code.push_back({Op::JumpIfFalse, {}, {}, 0, statement.line});
                    compileStatements(statement.body, code);
                    const std::size_t endJump = code.size();
                    code.push_back({Op::Jump, {}, {}, 0, statement.line});
                    code[falseJump].argument = static_cast<int>(code.size());
                    compileStatements(statement.alternate, code);
                    code[endJump].argument = static_cast<int>(code.size());
                    break;
                }
                case StatementKind::Function:
                    break;
                }
            }

            void compileExpression(const Expr &expression, std::vector<Instruction> &code)
            {
                if (expression.kind == ExprKind::Literal)
                {
                    code.push_back({Op::Push, expression.literal, {}, 0, expression.line});
                    return;
                }
                if (expression.kind == ExprKind::Identifier)
                {
                    code.push_back({Op::Load, {}, expression.text, 0, expression.line});
                    return;
                }
                if (expression.kind == ExprKind::Call)
                {
                    for (const auto &argument : expression.arguments)
                        compileExpression(*argument, code);
                    code.push_back({Op::Call, {}, expression.text, static_cast<int>(expression.arguments.size()), expression.line});
                    return;
                }
                compileExpression(*expression.left, code);
                compileExpression(*expression.right, code);
                static const std::map<std::string, Op> operations = {
                    {"+", Op::Add}, {"-", Op::Subtract}, {"*", Op::Multiply}, {"/", Op::Divide}, {"==", Op::Equal}, {"!=", Op::NotEqual}, {"<", Op::Less}, {"<=", Op::LessEqual}, {">", Op::Greater}, {">=", Op::GreaterEqual}};
                const auto found = operations.find(expression.text);
                if (found == operations.end())
                    throw std::runtime_error("ML302 linha " + std::to_string(expression.line) +
                                             ": operador sem bytecode '" + expression.text + "'.");
                code.push_back({found->second, {}, {}, 0, expression.line});
            }
        };

        class VirtualMachine
        {
        public:
            VirtualMachine(const Program &program, std::ostream &output) : program(program), output(output) {}
            void run()
            {
                std::unordered_map<std::string, RuntimeValue> globals;
                execute(program.code, globals, globals, false);
            }

        private:
            const Program &program;
            std::ostream &output;

            RuntimeValue execute(const std::vector<Instruction> &code,
                                 std::unordered_map<std::string, RuntimeValue> &locals,
                                 std::unordered_map<std::string, RuntimeValue> &globals,
                                 bool function)
            {
                std::vector<RuntimeValue> stack;
                auto pop = [&](int line)
                {
                    if (stack.empty())
                        throw std::runtime_error("ML401 linha " + std::to_string(line) + ": pilha vazia.");
                    RuntimeValue value = stack.back();
                    stack.pop_back();
                    return value;
                };
                for (std::size_t ip = 0; ip < code.size(); ++ip)
                {
                    const Instruction &instruction = code[ip];
                    switch (instruction.op)
                    {
                    case Op::Push:
                        stack.push_back(instruction.value);
                        break;
                    case Op::Load:
                    {
                        auto local = locals.find(instruction.text);
                        auto global = globals.find(instruction.text);
                        if (local != locals.end())
                            stack.push_back(local->second);
                        else if (global != globals.end())
                            stack.push_back(global->second);
                        else
                            throw std::runtime_error("ML202 linha " + std::to_string(instruction.line) +
                                                     ": símbolo '" + instruction.text + "' não encontrado.");
                        break;
                    }
                    case Op::Store:
                        locals[instruction.text] = pop(instruction.line);
                        break;
                    case Op::Print:
                        output << valueText(pop(instruction.line)) << '\n';
                        break;
                    case Op::Pop:
                        pop(instruction.line);
                        break;
                    case Op::JumpIfFalse:
                        if (!truthy(pop(instruction.line)))
                            ip = static_cast<std::size_t>(instruction.argument) - 1;
                        break;
                    case Op::Jump:
                        ip = static_cast<std::size_t>(instruction.argument) - 1;
                        break;
                    case Op::Call:
                    {
                        const auto found = program.functions.find(instruction.text);
                        if (found == program.functions.end())
                            throw std::runtime_error("ML203 linha " + std::to_string(instruction.line) +
                                                     ": função '" + instruction.text + "' não encontrada.");
                        if (instruction.argument != static_cast<int>(found->second.parameters.size()))
                            throw std::runtime_error("ML204 linha " + std::to_string(instruction.line) +
                                                     ": quantidade de argumentos inválida em '" + instruction.text + "'.");
                        std::vector<RuntimeValue> arguments(static_cast<std::size_t>(instruction.argument));
                        for (int i = instruction.argument - 1; i >= 0; --i)
                            arguments[static_cast<std::size_t>(i)] = pop(instruction.line);
                        std::unordered_map<std::string, RuntimeValue> functionLocals;
                        for (std::size_t i = 0; i < arguments.size(); ++i)
                            functionLocals[found->second.parameters[i]] = arguments[i];
                        stack.push_back(execute(found->second.code, functionLocals, globals, true));
                        break;
                    }
                    case Op::Return:
                        return stack.empty() ? RuntimeValue{} : pop(instruction.line);
                    case Op::Halt:
                        return {};
                    default:
                    {
                        const RuntimeValue right = pop(instruction.line);
                        const RuntimeValue left = pop(instruction.line);
                        if (instruction.op == Op::Add &&
                            (std::holds_alternative<std::string>(left) || std::holds_alternative<std::string>(right)))
                            stack.push_back(valueText(left) + valueText(right));
                        else if (instruction.op == Op::Add)
                            stack.push_back(number(left, instruction.line) + number(right, instruction.line));
                        else if (instruction.op == Op::Subtract)
                            stack.push_back(number(left, instruction.line) - number(right, instruction.line));
                        else if (instruction.op == Op::Multiply)
                            stack.push_back(number(left, instruction.line) * number(right, instruction.line));
                        else if (instruction.op == Op::Divide)
                        {
                            const double divisor = number(right, instruction.line);
                            if (divisor == 0)
                                throw std::runtime_error("ML205 linha " + std::to_string(instruction.line) + ": divisão por zero.");
                            stack.push_back(number(left, instruction.line) / divisor);
                        }
                        else if (instruction.op == Op::Equal)
                            stack.push_back(valueText(left) == valueText(right));
                        else if (instruction.op == Op::NotEqual)
                            stack.push_back(valueText(left) != valueText(right));
                        else if (instruction.op == Op::Less)
                            stack.push_back(number(left, instruction.line) < number(right, instruction.line));
                        else if (instruction.op == Op::LessEqual)
                            stack.push_back(number(left, instruction.line) <= number(right, instruction.line));
                        else if (instruction.op == Op::Greater)
                            stack.push_back(number(left, instruction.line) > number(right, instruction.line));
                        else if (instruction.op == Op::GreaterEqual)
                            stack.push_back(number(left, instruction.line) >= number(right, instruction.line));
                        break;
                    }
                    }
                }
                if (function)
                    return {};
                return {};
            }
        };

        fs::path findDefinition(const std::string &name, fs::path start)
        {
            std::error_code error;
            start = fs::absolute(start, error);
            if (fs::is_regular_file(start, error))
                start = start.parent_path();
            while (!start.empty())
            {
                const fs::path candidate = start / ".jls-languages" / (name + ".jlc");
                if (fs::is_regular_file(candidate))
                    return candidate;
                if (start == start.root_path())
                    break;
                start = start.parent_path();
            }
            throw std::runtime_error("JL901: linguagem '" + name + "' não foi construída. Execute lang.build() no projeto.");
        }
    }

    FeatureStatus featureStatus(const std::string &feature)
    {
        static const std::set<std::string> ready{"variables", "expressions", "conditions", "functions"};
        static const std::set<std::string> partial{};
        if (ready.count(feature))
            return FeatureStatus::Ready;
        if (partial.count(feature))
            return FeatureStatus::Partial;
        return FeatureStatus::Planned;
    }

    std::string featureStatusName(FeatureStatus status)
    {
        if (status == FeatureStatus::Ready)
            return "READY";
        if (status == FeatureStatus::Partial)
            return "PARTIAL";
        return "PLANNED";
    }

    std::map<std::string, FeatureStatus> featureMatrix()
    {
        std::map<std::string, FeatureStatus> result;
        for (const std::string feature : {"variables", "expressions", "conditions", "functions", "constants",
                                          "loops", "arrays", "maps", "objects", "classes", "interfaces", "enums", "generics",
                                          "exceptions", "modules", "async", "lambda", "patternMatching"})
            result[feature] = featureStatus(feature);
        return result;
    }

    void applyDefaults(Definition &definition)
    {
        if (definition.keywords.empty())
        {
            definition.keywords["variable"] = {"var", "make"};
            definition.keywords["print"] = {"print", "show"};
            definition.keywords["if"] = {"if"};
            definition.keywords["else"] = {"else"};
            definition.keywords["function"] = {"func"};
            definition.keywords["return"] = {"return"};
        }
        if (definition.operators.empty())
        {
            for (const auto &item : std::vector<std::pair<std::string, int>>{
                     {"==", 5}, {"!=", 5}, {"<", 6}, {"<=", 6}, {">", 6}, {">=", 6}, {"+", 10}, {"-", 10}, {"*", 20}, {"/", 20}})
                definition.operators[item.first] = {item.first, "binary", item.second, "left"};
        }
    }

    void validate(const Definition &definition)
    {
        if (definition.name.empty())
            throw std::runtime_error("JL902: nome da linguagem não informado.");
        if (definition.extension.empty() || definition.extension.front() != '.')
            throw std::runtime_error("JL902: extension deve começar com '.'.");
        if (definition.syntax != "brace")
            throw std::runtime_error("JL903: somente syntax='brace' está READY nesta fase.");
        if (definition.typing != "dynamic")
            throw std::runtime_error("JL903: somente typing='dynamic' está READY nesta fase.");
        if (definition.execution != "bytecode")
            throw std::runtime_error("JL903: somente execution='bytecode' está READY nesta fase.");
        for (const std::string &feature : definition.features)
            if (featureStatus(feature) != FeatureStatus::Ready)
                throw std::runtime_error("JL904: feature '" + feature + "' está " +
                                         featureStatusName(featureStatus(feature)) + ", não READY.");
        for (const auto &entry : definition.operators)
        {
            static const std::set<std::string> supported{"+", "-", "*", "/", "==", "!=", "<", "<=", ">", ">="};
            if (!supported.count(entry.first))
                throw std::runtime_error("JL905: operador '" + entry.first + "' não possui bytecode nesta fase.");
            if (entry.second.type != "binary" || entry.second.precedence < 1)
                throw std::runtime_error("JL905: definição inválida do operador '" + entry.first + "'.");
        }
    }

    fs::path save(const Definition &source, const fs::path &root)
    {
        Definition definition = source;
        applyDefaults(definition);
        validate(definition);
        const fs::path folder = root / ".jls-languages";
        std::error_code error;
        fs::create_directories(folder, error);
        if (error)
            throw std::runtime_error("JL906: não foi possível criar " + folder.string() + ": " + error.message());
        const fs::path destination = folder / (definition.name + ".jlc");
        std::ofstream output(destination, std::ios::binary | std::ios::trunc);
        if (!output)
            throw std::runtime_error("JL906: não foi possível gravar " + destination.string());
        output << "JLSLANG 1\n";
        output << "name " << std::quoted(definition.name) << '\n';
        output << "extension " << std::quoted(definition.extension) << '\n';
        output << "version " << std::quoted(definition.version) << '\n';
        output << "syntax " << std::quoted(definition.syntax) << '\n';
        output << "typing " << std::quoted(definition.typing) << '\n';
        output << "execution " << std::quoted(definition.execution) << '\n';
        output << "comment " << std::quoted(definition.lineComment) << '\n';
        for (const auto &feature : definition.features)
            output << "feature " << std::quoted(feature) << '\n';
        for (const auto &group : definition.keywords)
            for (const auto &keyword : group.second)
                output << "keyword " << std::quoted(group.first) << ' ' << std::quoted(keyword) << '\n';
        for (const auto &entry : definition.operators)
            output << "operator " << std::quoted(entry.first) << ' ' << std::quoted(entry.second.type) << ' '
                   << entry.second.precedence << ' ' << std::quoted(entry.second.associativity) << '\n';
        for (const auto &delimiter : definition.stringDelimiters)
            output << "string " << std::quoted(delimiter) << '\n';
        if (!output)
            throw std::runtime_error("JL906: falha ao finalizar " + destination.string());
        return destination;
    }

    Definition load(const std::string &name, const fs::path &start)
    {
        const fs::path path = findDefinition(name, start);
        std::ifstream input(path, std::ios::binary);
        std::string magic;
        int version = 0;
        input >> magic >> version;
        if (magic != "JLSLANG" || version != 1)
            throw std::runtime_error("JL907: definição de linguagem inválida: " + path.string());
        Definition definition;
        definition.stringDelimiters.clear();
        std::string key;
        while (input >> key)
        {
            if (key == "name")
                input >> std::quoted(definition.name);
            else if (key == "extension")
                input >> std::quoted(definition.extension);
            else if (key == "version")
                input >> std::quoted(definition.version);
            else if (key == "syntax")
                input >> std::quoted(definition.syntax);
            else if (key == "typing")
                input >> std::quoted(definition.typing);
            else if (key == "execution")
                input >> std::quoted(definition.execution);
            else if (key == "comment")
                input >> std::quoted(definition.lineComment);
            else if (key == "feature")
            {
                std::string value;
                input >> std::quoted(value);
                definition.features.insert(value);
            }
            else if (key == "keyword")
            {
                std::string canonical, value;
                input >> std::quoted(canonical) >> std::quoted(value);
                definition.keywords[canonical].push_back(value);
            }
            else if (key == "operator")
            {
                OperatorDefinition value;
                input >> std::quoted(value.symbol) >> std::quoted(value.type) >> value.precedence >> std::quoted(value.associativity);
                definition.operators[value.symbol] = value;
            }
            else if (key == "string")
            {
                std::string value;
                input >> std::quoted(value);
                definition.stringDelimiters.push_back(value);
            }
            else
                throw std::runtime_error("JL907: campo desconhecido na definição: " + key);
        }
        validate(definition);
        return definition;
    }

    std::vector<TokenInfo> tokenize(const Definition &sourceDefinition, const std::string &source,
                                    const std::string &file)
    {
        Definition definition = sourceDefinition;
        applyDefaults(definition);
        std::vector<TokenInfo> result;
        std::size_t index = 0;
        int line = 1;
        int column = 1;
        auto emit = [&](const std::string &type, const std::string &value, std::size_t start,
                        int tokenLine, int tokenColumn, std::size_t end)
        {
            result.push_back({type, value, file, tokenLine, tokenColumn, start, end});
        };
        std::vector<std::string> operators;
        for (const auto &entry : definition.operators)
            operators.push_back(entry.first);
        std::sort(operators.begin(), operators.end(), [](const auto &a, const auto &b)
                  { return a.size() > b.size(); });
        while (index < source.size())
        {
            const char current = source[index];
            if (current == '\r')
            {
                ++index;
                continue;
            }
            if (current == '\n' || current == ';')
            {
                emit("separator", std::string(1, current), index, line, column, index + 1);
                ++index;
                if (current == '\n')
                {
                    ++line;
                    column = 1;
                }
                else
                    ++column;
                continue;
            }
            if (std::isspace(static_cast<unsigned char>(current)))
            {
                ++index;
                ++column;
                continue;
            }
            if (!definition.lineComment.empty() && source.compare(index, definition.lineComment.size(), definition.lineComment) == 0)
            {
                while (index < source.size() && source[index] != '\n')
                {
                    ++index;
                    ++column;
                }
                continue;
            }
            const std::size_t start = index;
            const int tokenLine = line;
            const int tokenColumn = column;
            if (std::isalpha(static_cast<unsigned char>(current)) || current == '_')
            {
                while (index < source.size() && (std::isalnum(static_cast<unsigned char>(source[index])) || source[index] == '_'))
                {
                    ++index;
                    ++column;
                }
                const std::string word = source.substr(start, index - start);
                emit(canonicalKeyword(definition, word).empty() ? "identifier" : "keyword", word, start, tokenLine, tokenColumn, index);
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(current)))
            {
                while (index < source.size() && (std::isdigit(static_cast<unsigned char>(source[index])) || source[index] == '.'))
                {
                    ++index;
                    ++column;
                }
                emit("number", source.substr(start, index - start), start, tokenLine, tokenColumn, index);
                continue;
            }
            const std::string delimiter(1, current);
            if (contains(definition.stringDelimiters, delimiter))
            {
                ++index;
                ++column;
                std::string value;
                while (index < source.size() && source[index] != current)
                {
                    if (source[index] == '\n')
                        throw std::runtime_error("ML001 " + file + ":" + std::to_string(line) + ": string não finalizada.");
                    if (source[index] == '\\' && index + 1 < source.size())
                    {
                        ++index;
                        ++column;
                        const char escaped = source[index];
                        value += escaped == 'n' ? '\n' : escaped;
                    }
                    else
                        value += source[index];
                    ++index;
                    ++column;
                }
                if (index >= source.size())
                    throw std::runtime_error("ML001 " + file + ":" + std::to_string(tokenLine) + ": string não finalizada.");
                ++index;
                ++column;
                emit("string", value, start, tokenLine, tokenColumn, index);
                continue;
            }
            bool matched = false;
            for (const std::string &operation : operators)
                if (source.compare(index, operation.size(), operation) == 0)
                {
                    index += operation.size();
                    column += static_cast<int>(operation.size());
                    emit("operator", operation, start, tokenLine, tokenColumn, index);
                    matched = true;
                    break;
                }
            if (matched)
                continue;
            if (std::string("=(){} ,").find(current) != std::string::npos)
            {
                ++index;
                ++column;
                emit("symbol", std::string(1, current), start, tokenLine, tokenColumn, index);
                continue;
            }
            throw std::runtime_error("ML001 " + file + ":" + std::to_string(line) + ":" + std::to_string(column) +
                                     ": caractere inesperado '" + std::string(1, current) + "'.");
        }
        result.push_back({"eof", "<eof>", file, line, column, index, index});
        return result;
    }

    int run(const Definition &sourceDefinition, const fs::path &sourceFile, std::ostream &output)
    {
        Definition definition = sourceDefinition;
        applyDefaults(definition);
        validate(definition);
        if (sourceFile.extension() != definition.extension)
            throw std::runtime_error("JL908: extensão esperada '" + definition.extension + "', recebida '" + sourceFile.extension().string() + "'.");
        std::ifstream input(sourceFile, std::ios::binary);
        if (!input)
            throw std::runtime_error("JL908: arquivo não encontrado: " + sourceFile.string());
        const std::string source((std::istreambuf_iterator<char>(input)), {});
        Parser parser(definition, tokenize(definition, source, sourceFile.string()));
        BytecodeBuilder builder;
        const Program program = builder.build(parser.parse());
        VirtualMachine vm(program, output);
        vm.run();
        return 0;
    }
}
