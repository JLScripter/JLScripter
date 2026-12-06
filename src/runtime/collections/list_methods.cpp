#include "runtime/collections/collection_internal.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace Collections
{
    namespace
    {
        bool contains(const std::vector<Value> &values, const Value &value)
        {
            return std::any_of(values.begin(), values.end(), [&](const Value &other)
                               { return equal(other, value); });
        }
        void flatten(const std::vector<Value> &values, std::size_t level, std::vector<Value> &output)
        {
            for (const auto &value : values)
                if (level && value.tipo == ValueType::LISTA)
                    flatten(list(value).valores, level - 1, output);
                else
                    output.push_back(value);
        }
        std::mt19937 &randomEngine()
        {
            static thread_local std::mt19937 engine(std::random_device{}());
            return engine;
        }
    }
    Value callList(const Value &receiver, const Method &method, const std::vector<Value> &args, const Callback &callback)
    {
        auto &values = list(receiver).valores;
        using O = Operation;
        const auto op = method.operation;
        // User callbacks may mutate the original list. Snapshot iteration prevents
        // invalidated vector references and guarantees one visit per original item.
        const auto apply = [&](const Value &value, std::size_t i)
        {
            return callback(args[0], {value, Value::fromNumber(static_cast<double>(i)), receiver});
        };
        switch (op)
        {
        case O::LISTA_length:
            return Value::fromNumber(static_cast<double>(values.size()));
        case O::LISTA_empty:
            return Value::fromBoolean(values.empty());
        case O::LISTA_append:
        case O::LISTA_prepend:
        {
            for (const auto &value : args) checkLink(receiver, value);
            auto changed = values;
            changed.insert(op == O::LISTA_append ? changed.end() : changed.begin(), args.begin(), args.end());
            values.swap(changed);
            return Value::null();
        }
        case O::LISTA_extend:
        {
            const auto additions = list(args[0]).valores;
            for (const auto &value : additions)
                checkLink(receiver, value);
            values.insert(values.end(), additions.begin(), additions.end());
            return Value::null();
        }
        case O::LISTA_insert:
        {
            auto i = index(args[0], values.size(), true);
            for (std::size_t item = 1; item < args.size(); ++item) checkLink(receiver, args[item]);
            auto changed = values;
            changed.insert(changed.begin() + i, args.begin() + 1, args.end());
            values.swap(changed);
            return Value::null();
        }
        case O::LISTA_remove:
        {
            auto changed = values;
            bool removed = false;
            for (const auto &value : args) {
                const auto found = std::find_if(changed.begin(), changed.end(), [&](const Value &item) { return equal(item, value); });
                if (found != changed.end()) { changed.erase(found); removed = true; }
            }
            values.swap(changed);
            return Value::fromBoolean(removed);
        }
        case O::LISTA_removeAt:
        {
            std::vector<std::size_t> positions;
            for (const auto &value : args) positions.push_back(index(value, values.size()));
            std::sort(positions.begin(), positions.end());
            positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
            auto changed = values;
            for (auto it = positions.rbegin(); it != positions.rend(); ++it) changed.erase(changed.begin() + *it);
            values.swap(changed);
            return Value::null();
        }
        case O::LISTA_splice:
        {
            const auto start=index(args[0],values.size(),true);
            const auto count=std::min(integer(args[1],"Quantidade","CollectionSpliceError"),values.size()-start);
            for(std::size_t i=2;i<args.size();++i)checkLink(receiver,args[i]);
            // Produce both transaction buffers before committing. Value copies retain
            // object/list references; the receiver identity is never replaced.
            const auto removed=newList(std::vector<Value>(values.begin()+start,values.begin()+start+count));
            auto changed=values;
            changed.erase(changed.begin()+start,changed.begin()+start+count);
            changed.insert(changed.begin()+start,args.begin()+2,args.end());
            values.swap(changed);
            return removed;
        }
        case O::LISTA_updateAt:
        {
            const auto &updates=list(args[0]).valores;
            if(updates.size()>65536)fail("CollectionUpdateError","Lote excede 65536 pares.",JLErrorCode::ARGUMENT);
            std::vector<std::pair<std::size_t,Value>> validated;
            validated.reserve(updates.size());
            for(const auto &entry:updates) {
                const auto &pair=list(entry).valores;
                if(pair.size()!=2)fail("CollectionUpdateError","Cada alteracao deve ser um par [indice,valor].",JLErrorCode::ARGUMENT);
                const auto position=index(pair[0],values.size());
                checkLink(receiver,pair[1]);
                validated.emplace_back(position,pair[1]);
            }
            auto changed=values;
            for(const auto &[position,value]:validated)changed[position]=value;
            values.swap(changed);
            return Value::null();
        }
        case O::LISTA_removeAll:
        {
            auto changed=values;
            changed.erase(std::remove_if(changed.begin(),changed.end(),[&](const Value &value){return equal(value,args[0]);}),changed.end());
            const auto removed=values.size()-changed.size();
            values.swap(changed);
            return Value::fromNumber(static_cast<double>(removed));
        }
        case O::LISTA_concat:
        {
            auto result=values;
            for(const auto &value:args) {
                const auto &other=list(value).valores;
                result.insert(result.end(),other.begin(),other.end());
            }
            return newList(result);
        }
        case O::LISTA_pop:
        case O::LISTA_shift:
        {
            if (values.empty())
                fail("ListIndexError", "Nao e possivel retirar de uma lista vazia.", JLErrorCode::ARGUMENT);
            auto i = op == O::LISTA_shift ? 0 : args.empty() ? values.size() - 1
                                                             : index(args[0], values.size());
            const Value removed = values[i];
            values.erase(values.begin() + i);
            return removed;
        }
        case O::LISTA_clear:
            values.clear();
            return Value::null();
        case O::LISTA_contains:
        case O::LISTA_has:
            return Value::fromBoolean(contains(values, args[0]));
        case O::LISTA_indexOf:
        case O::LISTA_lastIndexOf:
        case O::LISTA_count:
        {
            double result = op == O::LISTA_count ? 0 : -1;
            for (std::size_t i = 0; i < values.size(); ++i)
                if (equal(values[i], args[0]))
                {
                    if (op == O::LISTA_count)
                        ++result;
                    else
                    {
                        result = static_cast<double>(i);
                        if (op == O::LISTA_indexOf)
                            break;
                    }
                }
            return Value::fromNumber(result);
        }
        case O::LISTA_first:
        case O::LISTA_last:
        case O::LISTA_random:
            if (values.empty())
                fail("ListIndexError", "A operacao exige uma lista nao vazia.", JLErrorCode::ARGUMENT);
            return values[op == O::LISTA_first ? 0 : op == O::LISTA_last ? values.size() - 1
                                                                         : std::uniform_int_distribution<std::size_t>(0, values.size() - 1)(randomEngine())];
        case O::LISTA_get:
            return at(receiver, args[0]);
        case O::LISTA_set:
            assign(receiver, args[0], args[1]);
            return args[1];
        case O::LISTA_slice:
        {
            auto start = index(args[0], values.size(), true), end = index(args[1], values.size(), true);
            if (start > end)
                fail("ListIndexError", "Inicio deve ser menor ou igual ao fim.", JLErrorCode::ARGUMENT);
            return newList(std::vector<Value>(values.begin() + start, values.begin() + end));
        }
        case O::LISTA_copy:
        case O::LISTA_clone:
            return copy(receiver, false);
        case O::LISTA_reverse:
            std::reverse(values.begin(), values.end());
            return Value::null();
        case O::LISTA_shuffle:
            std::shuffle(values.begin(), values.end(), randomEngine());
            return Value::null();
        case O::LISTA_sort:
        case O::LISTA_sortBy:
        {
            const auto snapshot = values;
            std::vector<std::pair<Value, Value>> decorated;
            for (std::size_t i = 0; i < snapshot.size(); ++i)
            {
                auto sortKey = op == O::LISTA_sort ? snapshot[i] : apply(snapshot[i], i);
                compare(sortKey, sortKey);
                if (!decorated.empty())
                    compare(decorated.front().first, sortKey);
                decorated.emplace_back(sortKey, snapshot[i]);
            }
            std::stable_sort(decorated.begin(), decorated.end(), [](const auto &a, const auto &b)
                             { return compare(a.first, b.first) < 0; });
            std::vector<Value> sorted;
            for (const auto &item : decorated)
                sorted.push_back(item.second);
            values = std::move(sorted);
            return Value::null();
        }
        case O::LISTA_join:
        case O::LISTA_toString:
        {
            if (!args.empty() && args[0].tipo != ValueType::STRING)
                fail("ListTypeError", "Separador deve ser texto.");
            std::string separator = args.empty() ? "," : args[0].texto, result;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                if (i)
                    result += separator;
                result += values[i].toString();
            }
            return Value::fromString(result);
        }
        case O::LISTA_map:
        case O::LISTA_flatMap:
        case O::LISTA_filter:
        case O::LISTA_reduce:
        case O::LISTA_find:
        case O::LISTA_findIndex:
        case O::LISTA_some:
        case O::LISTA_every:
        case O::LISTA_forEach:
        case O::LISTA_groupBy:
        {
            const auto snapshot = values;
            std::vector<Value> output;
            const bool seedFirst=op==O::LISTA_reduce&&args.size()==1;
            if(seedFirst&&snapshot.empty())fail("ListValueError","reduzir sem valor inicial exige lista nao vazia.",JLErrorCode::ARGUMENT);
            Value accumulated = op == O::LISTA_reduce ? (seedFirst?snapshot[0]:args[1]) : Value::null();
            Value groups = op == O::LISTA_groupBy ? Value::fromOwnedObject(std::make_shared<Object>()) : Value::null();
            for (std::size_t i = seedFirst?1:0; i < snapshot.size(); ++i)
            {
                const auto result = op == O::LISTA_reduce ? callback(args[0], {accumulated, snapshot[i], Value::fromNumber(static_cast<double>(i)), receiver}) : apply(snapshot[i], i);
                if (op == O::LISTA_map)
                    output.push_back(result);
                else if(op == O::LISTA_flatMap)
                    flatten({result},1,output);
                else if (op == O::LISTA_filter && result.verdadeiro())
                    output.push_back(snapshot[i]);
                else if (op == O::LISTA_reduce)
                    accumulated = result;
                else if (op == O::LISTA_find && result.verdadeiro())
                    return snapshot[i];
                else if (op == O::LISTA_findIndex && result.verdadeiro())
                    return Value::fromNumber(static_cast<double>(i));
                else if (op == O::LISTA_some && result.verdadeiro())
                    return Value::fromBoolean(true);
                else if (op == O::LISTA_every && !result.verdadeiro())
                    return Value::fromBoolean(false);
                else if (op == O::LISTA_groupBy)
                {
                    if (result.tipo != ValueType::STRING && (result.tipo != ValueType::NUMBER || !std::isfinite(result.numero)))
                        fail("ObjectKeyError", "agruparPor() exige uma chave de texto ou numero finito.");
                    const auto name = result.toString();
                    if (!groups.objeto->existe(name))
                        groups.objeto->definir(name, newList());
                    groups.objeto->obter(name).lista->adicionar(snapshot[i]);
                }
            }
            if (op == O::LISTA_map || op == O::LISTA_flatMap || op == O::LISTA_filter)
                return newList(output);
            if (op == O::LISTA_reduce)
                return accumulated;
            if (op == O::LISTA_findIndex)
                return Value::fromNumber(-1);
            if (op == O::LISTA_some || op == O::LISTA_every)
                return Value::fromBoolean(op == O::LISTA_every);
            if (op == O::LISTA_groupBy)
                return groups;
            return Value::null();
        }
        case O::LISTA_unique:
        case O::LISTA_duplicates:
        case O::LISTA_intersection:
        case O::LISTA_union:
        case O::LISTA_difference:
        {
            std::vector<Value> output;
            const bool binary = op == O::LISTA_intersection || op == O::LISTA_union || op == O::LISTA_difference;
            const auto others = binary ? list(args[0]).valores : std::vector<Value>{};
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                bool include = true;
                if (op == O::LISTA_duplicates)
                    include = std::any_of(values.begin() + i + 1, values.end(), [&](const Value &v)
                                          { return equal(v, values[i]); });
                if (op == O::LISTA_intersection)
                    include = contains(others, values[i]);
                if (op == O::LISTA_difference)
                    include = !contains(others, values[i]);
                if (include && !contains(output, values[i]))
                    output.push_back(values[i]);
            }
            if (op == O::LISTA_union)
                for (const auto &value : others)
                    if (!contains(output, value))
                        output.push_back(value);
            return newList(output);
        }
        case O::LISTA_flatten:
        {
            const auto level = args.empty() ? 1 : integer(args[0], "Nivel");
            if (level > 128)
                fail("CollectionDepthError", "Nivel maximo de achatar e 128.", JLErrorCode::ARGUMENT);
            std::vector<Value> result;
            flatten(values, level, result);
            return newList(result);
        }
        case O::LISTA_compact:
        {
            std::vector<Value> result;
            for (const auto &value : values)
                if (value.tipo != ValueType::NULL_VALUE && value.tipo != ValueType::VOID &&
                    !(value.tipo == ValueType::BOOLEAN && !value.booleano) &&
                    !(value.tipo == ValueType::NUMBER && value.numero == 0) &&
                    !(value.tipo == ValueType::STRING && value.texto.empty()))
                    result.push_back(value);
            return newList(result);
        }
        case O::LISTA_zip:
        case O::LISTA_enumerate:
        case O::LISTA_pairwise:
        case O::LISTA_windows:
        {
            constexpr std::size_t limit = 2000000;
            std::vector<Value> result;
            if (op == O::LISTA_zip) {
                const auto &other = list(args[0]).valores;
                const auto count = std::min(values.size(), other.size());
                if(count>limit/2) fail("CollectionLimitError", "Resultado excede 2 milhoes de elementos.", JLErrorCode::ARGUMENT);
                result.reserve(count);
                for(std::size_t i=0;i<count;++i)result.push_back(newList({values[i],other[i]}));
            } else if (op == O::LISTA_enumerate) {
                const auto start=args.empty()?0:integer(args[0],"Inicio");
                if(values.size()>limit/2)fail("CollectionLimitError", "Resultado excede 2 milhoes de elementos.", JLErrorCode::ARGUMENT);
                result.reserve(values.size());
                for(std::size_t i=0;i<values.size();++i)result.push_back(newList({Value::fromNumber(static_cast<double>(start)+i),values[i]}));
            } else {
                const auto width=op==O::LISTA_pairwise?2:integer(args[0],"Tamanho");
                const auto step=op==O::LISTA_pairwise||args.size()==1?1:integer(args[1],"Passo");
                if(!width||!step)fail("ArgumentError", "Tamanho e passo devem ser positivos.", JLErrorCode::ARGUMENT);
                if(width>values.size())return newList();
                const auto count=1+(values.size()-width)/step;
                if(count>limit/width)fail("CollectionLimitError", "Resultado excede 2 milhoes de elementos.", JLErrorCode::ARGUMENT);
                result.reserve(count);
                for(std::size_t i=0;i<count;++i){const auto start=i*step;result.push_back(newList(std::vector<Value>(values.begin()+start,values.begin()+start+width)));}
            }
            return newList(result);
        }
        case O::LISTA_chunk:
        {
            auto size = integer(args[0], "Tamanho");
            if (!size)
                fail("ArgumentError", "Tamanho da particao deve ser positivo.", JLErrorCode::ARGUMENT);
            std::vector<Value> result;
            for (std::size_t start = 0; start < values.size(); start += size)
                result.push_back(newList(std::vector<Value>(values.begin() + start, values.begin() + std::min(start + size, values.size()))));
            return newList(result);
        }
        case O::LISTA_sum:
        case O::LISTA_average:
        case O::LISTA_min:
        case O::LISTA_max:
        {
            if (values.empty() && op != O::LISTA_sum)
                fail("ListTypeError", "A operacao numerica exige lista nao vazia.");
            double total = 0;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                const auto &value = values[i];
                if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero))
                    fail("ListTypeError", "Todos os elementos devem ser numeros finitos.");
                if (op == O::LISTA_min)
                    total = i ? std::min(total, value.numero) : value.numero;
                else if (op == O::LISTA_max)
                    total = i ? std::max(total, value.numero) : value.numero;
                else
                    total += value.numero;
                if (!std::isfinite(total))
                    fail("ListTypeError", "Resultado numerico fora do intervalo finito.");
            }
            return Value::fromNumber(op == O::LISTA_average ? total / static_cast<double>(values.size()) : total);
        }
        case O::LISTA_swap:
        {
            const auto i = index(args[0], values.size()), j = index(args[1], values.size());
            std::swap(values[i], values[j]);
            return Value::null();
        }
        case O::LISTA_fill:
        {
            if (args.size() == 2)
                fail("ArgumentError", "preencher() aceita valor ou valor, inicio, fim.", JLErrorCode::ARGUMENT);
            const auto start = args.size() == 1 ? 0 : index(args[1], values.size(), true);
            const auto end = args.size() == 1 ? values.size() : index(args[2], values.size(), true);
            if (start > end)
                fail("ListIndexError", "Inicio maior que fim.", JLErrorCode::ARGUMENT);
            checkLink(receiver, args[0]);
            std::fill(values.begin() + start, values.begin() + end, args[0]);
            return Value::null();
        }
        case O::LISTA_equals:
            list(args[0]);
            return Value::fromBoolean(equal(receiver, args[0]));
        case O::LISTA_toObject:
        {
            auto result = std::make_shared<Object>();
            for (const auto &value : values)
            {
                const auto &pair = list(value).valores;
                if (pair.size() != 2)
                    fail("ListTypeError", "paraObjeto() exige pares [chave, valor].");
                result->definir(key(pair[0]), pair[1]);
            }
            return Value::fromOwnedObject(std::move(result));
        }
        default:
            fail("MethodError", "Operacao de lista desconhecida.");
        }
    }
}
