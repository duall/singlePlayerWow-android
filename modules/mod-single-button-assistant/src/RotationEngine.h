#pragma once

#include "Player.h"
#include "Pet.h"
#include "Item.h"
#include "ObjectMgr.h"
#include "DBCStores.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellMgr.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace BygdokSBA
{
    struct JsonValue
    {
        enum class Type
        {
            Null,
            Boolean,
            Number,
            String,
            Array,
            Object
        };

        Type type = Type::Null;
        bool boolean = false;
        double number = 0;
        std::string string;
        std::vector<JsonValue> array;
        std::map<std::string, JsonValue> object;
    };

    class JsonParser
    {
    public:
        explicit JsonParser(std::string const& input) : input(input) {}

        JsonValue Parse()
        {
            JsonValue value = ParseValue(0);
            SkipWhitespace();
            if (position != input.size())
                Fail("Unexpected trailing content");
            return value;
        }

    private:
        static constexpr size_t MAX_DEPTH = 64;

        [[noreturn]] void Fail(char const* message) const
        {
            throw std::runtime_error(std::string(message) + " at byte " + std::to_string(position));
        }

        void SkipWhitespace()
        {
            while (position < input.size() &&
                   (input[position] == ' ' || input[position] == '\t' ||
                    input[position] == '\r' || input[position] == '\n'))
                ++position;
        }

        bool Consume(char value)
        {
            SkipWhitespace();
            if (position >= input.size() || input[position] != value)
                return false;
            ++position;
            return true;
        }

        JsonValue ParseValue(size_t depth)
        {
            if (depth > MAX_DEPTH)
                Fail("Maximum JSON nesting depth exceeded");
            SkipWhitespace();
            if (position >= input.size())
                Fail("Expected a JSON value");

            switch (input[position])
            {
                case '{':
                    return ParseObject(depth + 1);
                case '[':
                    return ParseArray(depth + 1);
                case '"':
                {
                    JsonValue value;
                    value.type = JsonValue::Type::String;
                    value.string = ParseString();
                    return value;
                }
                case 't':
                    return ParseLiteral("true", JsonValue::Type::Boolean, true);
                case 'f':
                    return ParseLiteral("false", JsonValue::Type::Boolean, false);
                case 'n':
                    return ParseLiteral("null", JsonValue::Type::Null, false);
                default:
                    if (input[position] == '-' || (input[position] >= '0' && input[position] <= '9'))
                        return ParseNumber();
                    Fail("Invalid JSON value");
            }
        }

        JsonValue ParseLiteral(char const* literal, JsonValue::Type type, bool boolean)
        {
            size_t length = std::char_traits<char>::length(literal);
            if (input.compare(position, length, literal) != 0)
                Fail("Invalid JSON literal");
            position += length;
            JsonValue value;
            value.type = type;
            value.boolean = boolean;
            return value;
        }

        JsonValue ParseObject(size_t depth)
        {
            JsonValue value;
            value.type = JsonValue::Type::Object;
            ++position;
            if (Consume('}'))
                return value;
            do
            {
                SkipWhitespace();
                if (position >= input.size() || input[position] != '"')
                    Fail("Expected an object key");
                std::string key = ParseString();
                if (!Consume(':'))
                    Fail("Expected ':' after object key");
                if (!value.object.emplace(key, ParseValue(depth)).second)
                    Fail("Duplicate object key");
                if (Consume('}'))
                    return value;
            } while (Consume(','));
            Fail("Expected ',' or '}'");
        }

        JsonValue ParseArray(size_t depth)
        {
            JsonValue value;
            value.type = JsonValue::Type::Array;
            ++position;
            if (Consume(']'))
                return value;
            do
            {
                value.array.push_back(ParseValue(depth));
                if (Consume(']'))
                    return value;
            } while (Consume(','));
            Fail("Expected ',' or ']'");
        }

        static void AppendUtf8(std::string& output, uint32_t codePoint)
        {
            if (codePoint <= 0x7f)
                output.push_back(static_cast<char>(codePoint));
            else if (codePoint <= 0x7ff)
            {
                output.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
                output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
            }
            else if (codePoint <= 0xffff)
            {
                output.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
                output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
                output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
            }
            else
            {
                output.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
                output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
                output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
                output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
            }
        }

        uint32_t ParseHexQuad()
        {
            if (position + 4 > input.size())
                Fail("Incomplete Unicode escape");
            uint32_t value = 0;
            for (size_t i = 0; i < 4; ++i)
            {
                char digit = input[position++];
                value <<= 4;
                if (digit >= '0' && digit <= '9')
                    value |= digit - '0';
                else if (digit >= 'a' && digit <= 'f')
                    value |= digit - 'a' + 10;
                else if (digit >= 'A' && digit <= 'F')
                    value |= digit - 'A' + 10;
                else
                    Fail("Invalid Unicode escape");
            }
            return value;
        }

        std::string ParseString()
        {
            if (position >= input.size() || input[position++] != '"')
                Fail("Expected a string");
            std::string output;
            while (position < input.size())
            {
                unsigned char value = static_cast<unsigned char>(input[position++]);
                if (value == '"')
                    return output;
                if (value < 0x20)
                    Fail("Unescaped control character in string");
                if (value != '\\')
                {
                    output.push_back(static_cast<char>(value));
                    continue;
                }
                if (position >= input.size())
                    Fail("Incomplete string escape");
                switch (input[position++])
                {
                    case '"': output.push_back('"'); break;
                    case '\\': output.push_back('\\'); break;
                    case '/': output.push_back('/'); break;
                    case 'b': output.push_back('\b'); break;
                    case 'f': output.push_back('\f'); break;
                    case 'n': output.push_back('\n'); break;
                    case 'r': output.push_back('\r'); break;
                    case 't': output.push_back('\t'); break;
                    case 'u':
                    {
                        uint32_t codePoint = ParseHexQuad();
                        if (codePoint >= 0xd800 && codePoint <= 0xdbff)
                        {
                            if (position + 2 > input.size() || input[position] != '\\' || input[position + 1] != 'u')
                                Fail("Unpaired high surrogate");
                            position += 2;
                            uint32_t low = ParseHexQuad();
                            if (low < 0xdc00 || low > 0xdfff)
                                Fail("Invalid low surrogate");
                            codePoint = 0x10000 + ((codePoint - 0xd800) << 10) + (low - 0xdc00);
                        }
                        else if (codePoint >= 0xdc00 && codePoint <= 0xdfff)
                            Fail("Unpaired low surrogate");
                        AppendUtf8(output, codePoint);
                        break;
                    }
                    default:
                        Fail("Invalid string escape");
                }
            }
            Fail("Unterminated string");
        }

        JsonValue ParseNumber()
        {
            size_t start = position;
            if (input[position] == '-')
                ++position;
            if (position >= input.size())
                Fail("Incomplete number");
            if (input[position] == '0')
                ++position;
            else
            {
                if (input[position] < '1' || input[position] > '9')
                    Fail("Invalid number");
                while (position < input.size() && input[position] >= '0' && input[position] <= '9')
                    ++position;
            }
            if (position < input.size() && input[position] == '.')
            {
                ++position;
                size_t fraction = position;
                while (position < input.size() && input[position] >= '0' && input[position] <= '9')
                    ++position;
                if (position == fraction)
                    Fail("Invalid number fraction");
            }
            if (position < input.size() && (input[position] == 'e' || input[position] == 'E'))
            {
                ++position;
                if (position < input.size() && (input[position] == '+' || input[position] == '-'))
                    ++position;
                size_t exponent = position;
                while (position < input.size() && input[position] >= '0' && input[position] <= '9')
                    ++position;
                if (position == exponent)
                    Fail("Invalid number exponent");
            }
            std::string text = input.substr(start, position - start);
            char* end = nullptr;
            double number = std::strtod(text.c_str(), &end);
            if (!end || *end || !std::isfinite(number))
                Fail("Invalid number");
            JsonValue value;
            value.type = JsonValue::Type::Number;
            value.number = number;
            return value;
        }

        std::string const& input;
        size_t position = 0;
    };

    inline JsonValue const& Required(JsonValue const& object, char const* key)
    {
        auto it = object.object.find(key);
        if (object.type != JsonValue::Type::Object || it == object.object.end())
            throw std::runtime_error(std::string("Missing required property: ") + key);
        return it->second;
    }

    inline JsonValue const& Required(JsonValue const& object, std::string const& key)
    {
        return Required(object, key.c_str());
    }

    inline void CheckProperties(JsonValue const& object, std::set<std::string> const& allowed, std::string const& path)
    {
        if (object.type != JsonValue::Type::Object)
            throw std::runtime_error(path + " must be an object");
        for (auto const& property : object.object)
            if (!allowed.count(property.first))
                throw std::runtime_error(path + " contains unsupported property: " + property.first);
    }

    inline std::string StringValue(JsonValue const& value, std::string const& name)
    {
        if (value.type != JsonValue::Type::String || value.string.empty())
            throw std::runtime_error(name + " must be a non-empty string");
        return value.string;
    }

    inline std::string IdentifierValue(JsonValue const& value, std::string const& name)
    {
        std::string identifier = StringValue(value, name);
        if (identifier.size() > 64 ||
            !std::all_of(identifier.begin(), identifier.end(), [](unsigned char character) {
                return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                    (character >= '0' && character <= '9') || character == '_' || character == '-' || character == '.';
            }))
            throw std::runtime_error(name + " must be an identifier of at most 64 ASCII characters");
        return identifier;
    }

    inline uint32 NumberValue(JsonValue const& value, std::string const& name, uint32 maximum = UINT32_MAX)
    {
        if (value.type != JsonValue::Type::Number || value.number < 0 ||
            value.number > maximum || std::floor(value.number) != value.number)
            throw std::runtime_error(name + " must be a non-negative integer");
        return static_cast<uint32>(value.number);
    }

    inline bool BooleanValue(JsonValue const& value, std::string const& name)
    {
        if (value.type != JsonValue::Type::Boolean)
            throw std::runtime_error(name + " must be a boolean");
        return value.boolean;
    }

    struct Condition
    {
        bool isGroup = true;
        bool all = true;
        std::string type;
        std::string subject;
        std::string comparison;
        uint32 referenceId = 0;
        double value = 0;
        std::vector<Condition> children;
    };

    struct ConditionParameterMetadata
    {
        std::string name;
        std::string dataType;
        std::string referenceCatalog;
        bool hasRange = false;
        double minimum = 0;
        double maximum = 0;
    };

    struct ConditionMetadata
    {
        ConditionMetadata(std::string const& type, std::string const& displayName,
            std::string const& description, std::vector<std::string> const& subjects,
            std::vector<std::string> const& operators)
            : type(type), displayName(displayName), description(description),
              subjects(subjects), operators(operators)
        {
        }

        std::string type;
        std::string displayName;
        std::string description;
        std::vector<std::string> subjects;
        std::vector<std::string> operators;
        std::vector<ConditionParameterMetadata> parameters;
    };

    inline std::vector<ConditionMetadata> const& GetConditionMetadata()
    {
        static std::vector<ConditionMetadata> const metadata = []()
        {
            std::vector<ConditionMetadata> result = {
            {"auraPresent", "Aura present", "Check whether a subject has an aura.",
                {"self", "currentTarget", "pet"}, {"present", "absent"}},
            {"auraStacks", "Aura stacks", "Compare the stack count of an aura on a subject.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"auraCharges", "Aura charges", "Compare the charge count of an aura on a subject.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"auraRemaining", "Aura remaining duration", "Compare an aura's remaining duration in milliseconds.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"cooldownRemaining", "Cooldown remaining", "Compare a character ability's remaining cooldown in milliseconds.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"isCasting", "Casting", "Check whether a subject is casting a non-melee spell.",
                {"self", "currentTarget", "pet"}, {"true", "false"}},
            {"isChanneling", "Channeling", "Check whether a subject is channeling a spell.",
                {"self", "currentTarget", "pet"}, {"true", "false"}},
            {"isHostile", "Hostile target", "Check whether a subject is hostile to the character.",
                {"currentTarget"}, {"true", "false"}},
            {"targetInFront", "Target in front", "Check whether the character is facing the current target.",
                {"currentTarget"}, {"true", "false"}},
            {"targetBehind", "Target behind", "Check whether the current target is behind the character.",
                {"currentTarget"}, {"true", "false"}},
            {"isMoving", "Moving", "Check whether a subject is currently moving.",
                {"self", "currentTarget", "pet"}, {"true", "false"}},
            {"targetCreatureType", "Target creature type", "Compare the current target's creature type identifier.",
                {"currentTarget"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"targetDistance", "Target distance", "Compare the current target's distance in yards.",
                {"currentTarget"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"targetInMeleeRange", "Target in melee range", "Check whether the current target is in melee range.",
                {"currentTarget"}, {"true", "false"}},
            {"itemEquipped", "Item equipped", "Check whether the character has an item equipped by item ID.",
                {"self"}, {"present", "absent"}},
            {"itemSetBonus", "Equipment set bonus", "Check whether an equipment set has an active set bonus.",
                {"self"}, {"present", "absent"}},
            {"weaponSubclass", "Weapon type", "Compare the equipped main-hand weapon subclass identifier.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"glyphEquipped", "Glyph equipped", "Check whether the character has a glyph equipped.",
                {"self"}, {"present", "absent"}},
            {"spellLearned", "Ability learned", "Check whether the character has learned an ability.",
                {"self"}, {"present", "absent"}},
            {"lastSuccessfulCast", "Last successful cast", "Check whether the most recently cast ability matches.",
                {"self"}, {"present", "absent"}},
            {"timeSinceSuccessfulCast", "Time since successful cast", "Compare time since an ability was last successfully cast in milliseconds.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"combatDuration", "Combat duration", "Compare the time spent in the current combat in milliseconds.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"talentLearned", "Talent learned", "Check whether the character has learned the referenced talent spell.",
                {"self"}, {"present", "absent"}},
            {"talentRank", "Talent rank", "Compare the learned rank of a talent in the active specialization.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"healthPercent", "Health percentage", "Compare a subject's health percentage.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"health", "Current health", "Compare a subject's current health points.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"missingHealth", "Missing health", "Compare a subject's missing health points.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"maxHealth", "Maximum health", "Compare a subject's maximum health points.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"resource", "Current resource", "Compare a subject's current power.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"missingResource", "Missing resource", "Compare a subject's missing power points.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"maxResource", "Maximum resource", "Compare a subject's maximum power.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"resourcePercent", "Resource percentage", "Compare a subject's current power percentage.",
                {"self", "currentTarget", "pet"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"shapeshiftForm", "Stance or form", "Compare the character's active stance or shapeshift form ID.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"level", "Character level", "Compare the character's level.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"classId", "Character class", "Compare the character's class identifier.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"specialisationIndex", "Specialisation", "Compare the detected dominant talent tree.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"enemyCount", "Enemy count", "Compare the actual number of relevant enemies.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"comboPoints", "Combo points", "Compare the character's current combo points.",
                {"self"}, {"==", "!=", ">", ">=", "<", "<="}},
            {"inCombat", "In combat", "Check whether a subject is in combat.",
                {"self", "currentTarget", "pet"}, {"true", "false"}},
            {"targetExists", "Target exists", "Check whether a current target exists in the world.",
                {"currentTarget"}, {"true", "false"}},
            {"targetValid", "Target valid", "Check whether the current target is alive and attackable.",
                {"currentTarget"}, {"true", "false"}},
            {"petAlive", "Pet alive", "Check whether the character's pet is alive.",
                {}, {"true", "false"}},
            {"petPresent", "Pet present", "Check whether the character has an active pet.",
                {"self"}, {"true", "false"}}
            };

            for (ConditionMetadata& condition : result)
            {
                std::string referenceParameter;
                std::string referenceCatalog;
                if (condition.type == "auraPresent" || condition.type == "auraStacks" ||
                    condition.type == "auraCharges" || condition.type == "auraRemaining" ||
                    condition.type == "cooldownRemaining" || condition.type == "spellLearned" ||
                    condition.type == "lastSuccessfulCast" || condition.type == "timeSinceSuccessfulCast" ||
                    condition.type == "talentLearned")
                {
                    referenceParameter = "spellId";
                    referenceCatalog = "spells";
                }
                else if (condition.type == "glyphEquipped")
                {
                    referenceParameter = "glyphId";
                    referenceCatalog = "glyphs";
                }
                else if (condition.type == "itemEquipped")
                {
                    referenceParameter = "itemId";
                    referenceCatalog = "items";
                }
                else if (condition.type == "itemSetBonus")
                {
                    referenceParameter = "itemSetId";
                    referenceCatalog = "itemSets";
                }
                else if (condition.type == "talentRank" || condition.type == "comboPoints")
                {
                    referenceParameter = "talentId";
                    referenceCatalog = "talents";
                }
                if (!referenceParameter.empty())
                    condition.parameters.push_back({
                        referenceParameter, "reference", referenceCatalog, true, 1, 4294967295.0});

                if (condition.operators.size() == 6 && condition.operators[0] == "==")
                {
                    bool integer = condition.type != "healthPercent" && condition.type != "resourcePercent" &&
                        condition.type != "targetDistance";
                    double minimum = 0;
                    double maximum = 4294967295.0;
                    if (condition.type == "healthPercent" || condition.type == "resourcePercent")
                        maximum = 100;
                    else if (condition.type == "targetDistance")
                    {
                        maximum = 100;
                        integer = false;
                    }
                    else if (condition.type == "auraStacks" || condition.type == "auraCharges" ||
                        condition.type == "targetCreatureType" || condition.type == "weaponSubclass" ||
                        condition.type == "shapeshiftForm")
                        maximum = 255;
                    else if (condition.type == "talentRank")
                        maximum = 5;
                    else if (condition.type == "level" || condition.type == "classId")
                    {
                        minimum = 1;
                        maximum = 255;
                    }
                    else if (condition.type == "specialisationIndex")
                        maximum = 2;
                    else if (condition.type == "enemyCount")
                    {
                        minimum = 1;
                        maximum = 4294967295.0;
                    }

                    condition.parameters.push_back({
                        "value", integer ? "integer" : "number", "", true, minimum, maximum});
                }
            }
            return result;
        }();
        return metadata;
    }

    inline Condition ParseCondition(JsonValue const& value, std::string const& path, size_t depth = 0)
    {
        if (depth > 32 || value.type != JsonValue::Type::Object)
            throw std::runtime_error(path + " must be a condition object with nesting depth at most 32");

        auto rulesIt = value.object.find("rules");
        if (rulesIt != value.object.end())
        {
            CheckProperties(value, {"operator", "rules"}, path);
            Condition group;
            std::string operation = StringValue(Required(value, "operator"), path + ".operator");
            if (operation != "AND" && operation != "OR")
                throw std::runtime_error(path + ".operator must be AND or OR");
            group.all = operation == "AND";
            JsonValue const& rules = Required(value, "rules");
            if (rules.type != JsonValue::Type::Array)
                throw std::runtime_error(path + ".rules must be an array");
            if (rules.array.empty() && depth != 0)
                throw std::runtime_error(path + ".rules cannot be empty in a nested group");
            if (rules.array.empty())
                group.all = true;
            for (size_t i = 0; i < rules.array.size(); ++i)
                group.children.push_back(ParseCondition(rules.array[i], path + ".rules[" + std::to_string(i) + "]", depth + 1));
            return group;
        }

        Condition rule;
        rule.isGroup = false;
        rule.type = StringValue(Required(value, "type"), path + ".type");
        auto supportedType = std::find_if(GetConditionMetadata().begin(), GetConditionMetadata().end(),
            [&](ConditionMetadata const& metadata) { return metadata.type == rule.type; });
        if (supportedType == GetConditionMetadata().end())
            throw std::runtime_error(path + " has unsupported condition type: " + rule.type);
        rule.subject = supportedType->subjects.empty() ? "" : supportedType->subjects.front();

        if (rule.type == "inCombat" || rule.type == "isCasting" || rule.type == "isChanneling" ||
            rule.type == "isHostile" || rule.type == "isMoving" || rule.type == "targetInMeleeRange" ||
            rule.type == "targetInFront" || rule.type == "targetBehind" ||
            rule.type == "targetExists" || rule.type == "targetValid")
        {
            CheckProperties(value, {"type", "subject", "operator"}, path);
            auto subjectIt = value.object.find("subject");
            rule.subject = subjectIt == value.object.end() ? supportedType->subjects.front() :
                StringValue(subjectIt->second, path + ".subject");
            if (rule.subject != "self" && rule.subject != "currentTarget" && rule.subject != "pet")
                throw std::runtime_error(path + ".subject is not supported");
            if ((rule.type == "isHostile" || rule.type == "targetInFront" || rule.type == "targetBehind" ||
                rule.type == "targetExists" || rule.type == "targetValid") &&
                rule.subject != "currentTarget")
                throw std::runtime_error(path + ".subject must be currentTarget");
            rule.comparison = StringValue(Required(value, "operator"), path + ".operator");
            if (rule.comparison != "true" && rule.comparison != "false")
                throw std::runtime_error(path + ".operator must be true or false");
        }
        else if (rule.type == "petPresent" || rule.type == "petAlive")
        {
            CheckProperties(value, {"type", "operator"}, path);
            rule.comparison = StringValue(Required(value, "operator"), path + ".operator");
            if (rule.comparison != "true" && rule.comparison != "false")
                throw std::runtime_error(path + ".operator must be true or false");
        }
        else if (rule.type == "auraPresent" || rule.type == "spellLearned" ||
            rule.type == "lastSuccessfulCast" ||
            rule.type == "talentLearned" || rule.type == "glyphEquipped" ||
            rule.type == "itemEquipped" || rule.type == "itemSetBonus")
        {
            CheckProperties(value, {"type", "subject", "spellId", "glyphId", "itemId", "itemSetId", "operator"}, path);
            char const* idName = rule.type == "glyphEquipped" ? "glyphId" :
                (rule.type == "itemEquipped" ? "itemId" :
                    (rule.type == "itemSetBonus" ? "itemSetId" : "spellId"));
            rule.referenceId = NumberValue(Required(value, idName), path + "." + idName);
            if (!rule.referenceId)
                throw std::runtime_error(path + "." + idName + " must be greater than zero");
            rule.comparison = "present";
            auto comparisonIt = value.object.find("operator");
            if (comparisonIt != value.object.end())
            {
                rule.comparison = StringValue(comparisonIt->second, path + ".operator");
                if (rule.comparison != "present" && rule.comparison != "absent")
                    throw std::runtime_error(path + ".operator must be present or absent");
            }
            auto subjectIt = value.object.find("subject");
            rule.subject = subjectIt == value.object.end() ? supportedType->subjects.front() :
                StringValue(subjectIt->second, path + ".subject");
            if (rule.type != "auraPresent")
            {
                if (subjectIt != value.object.end() && rule.subject != "self")
                    throw std::runtime_error(path + ".subject must be self for this condition type");
                rule.subject = "self";
            }
            if (rule.subject != "self" && rule.subject != "currentTarget" && rule.subject != "pet")
                throw std::runtime_error(path + ".subject is not supported");
        }
        else
        {
            bool auraValue = rule.type == "auraStacks" || rule.type == "auraCharges" || rule.type == "auraRemaining";
            bool cooldownValue = rule.type == "cooldownRemaining" ||
                rule.type == "timeSinceSuccessfulCast";
            CheckProperties(value, auraValue || cooldownValue || rule.type == "talentRank" ?
                (rule.type == "talentRank" ?
                    std::set<std::string>{"type", "subject", "talentId", "operator", "value"} :
                    std::set<std::string>{"type", "subject", "spellId", "operator", "value"}) :
                std::set<std::string>{"type", "subject", "operator", "value"}, path);
            auto subjectIt = value.object.find("subject");
            rule.subject = subjectIt == value.object.end() ? supportedType->subjects.front() :
                StringValue(subjectIt->second, path + ".subject");
            bool subjectSupported = rule.type == "healthPercent" || rule.type == "health" ||
                rule.type == "missingHealth" || rule.type == "maxHealth" || rule.type == "resource" ||
                rule.type == "missingResource" || rule.type == "maxResource" ||
                rule.type == "resourcePercent" || auraValue ||
                rule.type == "targetCreatureType" || rule.type == "targetDistance";
            if (auraValue || cooldownValue)
            {
                rule.referenceId = NumberValue(Required(value, "spellId"), path + ".spellId");
                if (!rule.referenceId)
                    throw std::runtime_error(path + ".spellId must be greater than zero");
            }
            if (rule.type == "talentRank")
            {
                rule.referenceId = NumberValue(Required(value, "talentId"), path + ".talentId");
                if (!rule.referenceId)
                    throw std::runtime_error(path + ".talentId must be greater than zero");
            }
            if (!subjectSupported && rule.subject != "self")
                throw std::runtime_error(path + ".subject is only supported for subject-specific conditions");
            if (rule.subject != "self" && rule.subject != "currentTarget" && rule.subject != "pet")
                throw std::runtime_error(path + ".subject is not supported");
            if ((rule.type == "targetCreatureType" || rule.type == "targetDistance") &&
                rule.subject != "currentTarget")
                throw std::runtime_error(path + ".subject must be currentTarget");
            rule.comparison = StringValue(Required(value, "operator"), path + ".operator");
            if (rule.comparison != "==" && rule.comparison != "!=" && rule.comparison != ">" &&
                rule.comparison != ">=" && rule.comparison != "<" && rule.comparison != "<=")
                throw std::runtime_error(path + ".operator is not a numeric comparison");
            JsonValue const& parameter = Required(value, "value");
            if (parameter.type != JsonValue::Type::Number)
                throw std::runtime_error(path + ".value must be numeric");
            rule.value = parameter.number;
            if (rule.type == "targetDistance" && (rule.value < 0 || rule.value > 100))
                throw std::runtime_error(path + ".value must be between 0 and 100 yards");
            if (rule.type == "healthPercent" && (rule.value < 0 || rule.value > 100))
                throw std::runtime_error(path + ".value must be between 0 and 100");
            if (rule.type == "resourcePercent" && (rule.value < 0 || rule.value > 100))
                throw std::runtime_error(path + ".value must be between 0 and 100");
            if ((rule.type == "auraStacks" || rule.type == "auraCharges") &&
                (rule.value < 0 || rule.value > 255 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a stack or charge count between 0 and 255");
            if (rule.type == "talentRank" && (rule.value < 0 || rule.value > 5 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be an integer talent rank between 0 and 5");
            if (rule.type == "comboPoints" && (rule.value < 0 || rule.value > 5 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be an integer combo point count between 0 and 5");
            if ((rule.type == "auraRemaining" || rule.type == "cooldownRemaining" ||
                 rule.type == "timeSinceSuccessfulCast" || rule.type == "combatDuration") &&
                (rule.value < 0 || rule.value > 4294967295.0 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a non-negative duration in milliseconds");
            if ((rule.type == "health" || rule.type == "missingHealth" || rule.type == "maxHealth" ||
                 rule.type == "resource" || rule.type == "missingResource" || rule.type == "maxResource") &&
                (rule.value < 0 || rule.value > 4294967295.0 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a non-negative integer value");
            if (rule.type == "level" && (rule.value < 1 || rule.value > 255 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be an integer between 1 and 255");
            if (rule.type == "classId" && (rule.value < 1 || rule.value > 255 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a class ID between 1 and 255");
            if (rule.type == "specialisationIndex" &&
                (rule.value < 0 || rule.value > 2 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a specialisation index between 0 and 2");
            if (rule.type == "targetCreatureType" &&
                (rule.value < 0 || rule.value > 255 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a creature type ID between 0 and 255");
            if (rule.type == "weaponSubclass" &&
                (rule.value < 0 || rule.value > 255 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a weapon subclass ID between 0 and 255");
            if (rule.type == "enemyCount" &&
                (rule.value < 0 || rule.value > 4294967295.0 || std::floor(rule.value) != rule.value))
                throw std::runtime_error(path + ".value must be a non-negative integer enemy count");
        }
        auto subjectIt = value.object.find("subject");
        if (!supportedType->subjects.empty() && subjectIt != value.object.end() &&
            std::find(supportedType->subjects.begin(), supportedType->subjects.end(), rule.subject) ==
                supportedType->subjects.end())
            throw std::runtime_error(path + ".subject is not supported for " + rule.type);
        if (!supportedType->subjects.empty() &&
            std::find(supportedType->subjects.begin(), supportedType->subjects.end(), rule.subject) ==
            supportedType->subjects.end())
            throw std::runtime_error(path + ".subject must be one of the supported subjects for " + rule.type);
        return rule;
    }

    struct AbilityEntry
    {
        std::string id;
        uint32 spellId = 0;
        uint32 explicitRank = 0;
        bool enabled = true;
        bool highestLearned = true;
        std::string target = "currentTarget";
        Condition conditions;
    };

    struct RotationProfile
    {
        std::string id;
        std::string name;
        std::string description;
        bool enabled = true;
        bool fallback = false;
        Condition activation;
        std::array<std::vector<AbilityEntry>, 3> rotations;
    };

    struct RotationConfiguration
    {
        uint32 schemaVersion = 0;
        uint32 classId = 0;
        uint32 specialisationIndex = 0;
        std::string revision;
        std::vector<RotationProfile> profiles;
    };

    inline AbilityEntry ParseAbility(JsonValue const& value, std::string const& path)
    {
        if (value.type != JsonValue::Type::Object)
            throw std::runtime_error(path + " must be an object");
        CheckProperties(value,
            {"id", "spellId", "enabled", "rankSelection", "explicitRank", "target", "conditions"}, path);
        AbilityEntry entry;
        entry.id = IdentifierValue(Required(value, "id"), path + ".id");
        entry.spellId = NumberValue(Required(value, "spellId"), path + ".spellId");
        if (!entry.spellId)
            throw std::runtime_error(path + ".spellId must be greater than zero");
        auto enabledIt = value.object.find("enabled");
        if (enabledIt != value.object.end())
            entry.enabled = BooleanValue(enabledIt->second, path + ".enabled");
        auto rankIt = value.object.find("rankSelection");
        if (rankIt != value.object.end())
        {
            std::string rankMode = StringValue(rankIt->second, path + ".rankSelection");
            if (rankMode == "highestLearned")
                entry.highestLearned = true;
            else if (rankMode == "explicit")
            {
                entry.highestLearned = false;
                entry.explicitRank = NumberValue(Required(value, "explicitRank"), path + ".explicitRank");
                if (!entry.explicitRank)
                    throw std::runtime_error(path + ".explicitRank must be greater than zero");
            }
            else
                throw std::runtime_error(path + ".rankSelection must be highestLearned or explicit");
        }
        else if (value.object.count("explicitRank"))
            throw std::runtime_error(path + ".explicitRank requires rankSelection=explicit");
        auto targetIt = value.object.find("target");
        if (targetIt != value.object.end())
            entry.target = StringValue(targetIt->second, path + ".target");
        if (entry.target != "currentTarget" && entry.target != "self" && entry.target != "pet")
            throw std::runtime_error(path + ".target must be currentTarget, self or pet");
        auto conditionsIt = value.object.find("conditions");
        if (conditionsIt != value.object.end())
            entry.conditions = ParseCondition(conditionsIt->second, path + ".conditions");
        return entry;
    }

    inline RotationConfiguration ParseRotationConfiguration(std::string const& json, uint32 expectedClass, uint32 expectedSpecialisation)
    {
        if (json.size() > 1024 * 1024)
            throw std::runtime_error("Rotation configuration exceeds 1 MiB");
        JsonValue root = JsonParser(json).Parse();
        if (root.type != JsonValue::Type::Object)
            throw std::runtime_error("Rotation configuration root must be an object");
        CheckProperties(root, {"schemaVersion", "revision", "classId", "specialisationIndex", "profiles"}, "root");

        RotationConfiguration config;
        config.schemaVersion = NumberValue(Required(root, "schemaVersion"), "schemaVersion");
        if (config.schemaVersion != 1)
            throw std::runtime_error("Unsupported rotation schemaVersion: " + std::to_string(config.schemaVersion));
        config.classId = NumberValue(Required(root, "classId"), "classId", 255);
        config.specialisationIndex = NumberValue(Required(root, "specialisationIndex"), "specialisationIndex", 2);
        auto revisionIt = root.object.find("revision");
        if (revisionIt != root.object.end())
        {
            if (revisionIt->second.type != JsonValue::Type::String || revisionIt->second.string.size() > 128)
                throw std::runtime_error("revision must be a string of at most 128 characters");
            config.revision = revisionIt->second.string;
        }
        if (config.classId != expectedClass || config.specialisationIndex != expectedSpecialisation)
            throw std::runtime_error("Rotation file classId or specialisationIndex does not match its path");
        if (!config.classId)
            throw std::runtime_error("classId must be greater than zero");

        JsonValue const& profiles = Required(root, "profiles");
        if (profiles.type != JsonValue::Type::Array || profiles.array.empty())
            throw std::runtime_error("profiles must be a non-empty array");
        std::set<std::string> profileIds;
        std::set<std::string> entryIds;
        for (size_t profileIndex = 0; profileIndex < profiles.array.size(); ++profileIndex)
        {
            JsonValue const& value = profiles.array[profileIndex];
            std::string path = "profiles[" + std::to_string(profileIndex) + "]";
            if (value.type != JsonValue::Type::Object)
                throw std::runtime_error(path + " must be an object");
            CheckProperties(value,
                {"id", "name", "description", "enabled", "fallback", "activationConditions", "rotations"}, path);
            RotationProfile profile;
            profile.id = IdentifierValue(Required(value, "id"), path + ".id");
            profile.name = StringValue(Required(value, "name"), path + ".name");
            auto descriptionIt = value.object.find("description");
            if (descriptionIt != value.object.end())
            {
                if (descriptionIt->second.type != JsonValue::Type::String)
                    throw std::runtime_error(path + ".description must be a string");
                profile.description = descriptionIt->second.string;
            }
            auto enabledIt = value.object.find("enabled");
            if (enabledIt != value.object.end())
                profile.enabled = BooleanValue(enabledIt->second, path + ".enabled");
            auto fallbackIt = value.object.find("fallback");
            if (fallbackIt != value.object.end())
                profile.fallback = BooleanValue(fallbackIt->second, path + ".fallback");
            auto activationIt = value.object.find("activationConditions");
            if (activationIt != value.object.end())
                profile.activation = ParseCondition(activationIt->second, path + ".activationConditions");
            if (!profileIds.insert(profile.id).second)
                throw std::runtime_error("Duplicate profile id: " + profile.id);

            JsonValue const& rotations = Required(value, "rotations");
            if (rotations.type != JsonValue::Type::Object)
                throw std::runtime_error(path + ".rotations must be an object");
            CheckProperties(rotations, {"singleTarget", "cleave", "aoe"}, path + ".rotations");
            std::array<std::string, 3> const stackNames = {"singleTarget", "cleave", "aoe"};
            for (size_t stackIndex = 0; stackIndex < stackNames.size(); ++stackIndex)
            {
                auto stackIt = rotations.object.find(stackNames[stackIndex]);
                if (stackIt == rotations.object.end() || stackIt->second.type != JsonValue::Type::Array)
                    throw std::runtime_error(path + ".rotations." + stackNames[stackIndex] + " must be an array");
                for (size_t entryIndex = 0; entryIndex < stackIt->second.array.size(); ++entryIndex)
                {
                    std::string entryPath = path + ".rotations." + stackNames[stackIndex] +
                        "[" + std::to_string(entryIndex) + "]";
                    AbilityEntry entry = ParseAbility(stackIt->second.array[entryIndex], entryPath);
                    if (!entryIds.insert(entry.id).second)
                        throw std::runtime_error("Duplicate ability entry id: " + entry.id);
                    profile.rotations[stackIndex].push_back(std::move(entry));
                }
            }
            config.profiles.push_back(std::move(profile));
        }

        size_t fallbackCount = 0;
        for (size_t index = 0; index < config.profiles.size(); ++index)
        {
            RotationProfile const& profile = config.profiles[index];
            if (profile.fallback)
            {
                ++fallbackCount;
                if (index + 1 != config.profiles.size() || !profile.enabled || !profile.activation.children.empty())
                    throw std::runtime_error("The enabled unconditional fallback profile must be last");
            }
            else if (profile.activation.children.empty())
                throw std::runtime_error("Only the fallback profile may have unconditional activation");
        }
        if (fallbackCount != 1)
            throw std::runtime_error("Exactly one fallback profile is required");
        return config;
    }

    inline void ValidateSpellReferences(RotationConfiguration const& config)
    {
        auto validateCondition = [&](auto&& self, Condition const& condition, std::string const& profileId) -> void
        {
            if (condition.isGroup)
            {
                for (Condition const& child : condition.children)
                    self(self, child, profileId);
                return;
            }
            if ((condition.type == "auraPresent" || condition.type == "auraStacks" ||
                 condition.type == "auraCharges" ||
                 condition.type == "auraRemaining" || condition.type == "cooldownRemaining" ||
                 condition.type == "spellLearned" || condition.type == "lastSuccessfulCast" ||
                 condition.type == "timeSinceSuccessfulCast" || condition.type == "talentLearned") &&
                !sSpellMgr->GetSpellInfo(condition.referenceId))
                throw std::runtime_error("Profile " + profileId + " references unknown spell " +
                    std::to_string(condition.referenceId));
            if (condition.type == "talentRank" && !sTalentStore.LookupEntry(condition.referenceId))
                throw std::runtime_error("Profile " + profileId + " references unknown talent " +
                    std::to_string(condition.referenceId));
            if (condition.type == "glyphEquipped" && !sGlyphPropertiesStore.LookupEntry(condition.referenceId))
                throw std::runtime_error("Profile " + profileId + " references unknown glyph " +
                    std::to_string(condition.referenceId));
            if (condition.type == "itemEquipped" && !sObjectMgr->GetItemTemplate(condition.referenceId))
                throw std::runtime_error("Profile " + profileId + " references unknown item " +
                    std::to_string(condition.referenceId));
            if (condition.type == "itemSetBonus" && !sItemSetStore.LookupEntry(condition.referenceId))
                throw std::runtime_error("Profile " + profileId + " references unknown item set " +
                    std::to_string(condition.referenceId));
        };
        for (RotationProfile const& profile : config.profiles)
        {
            validateCondition(validateCondition, profile.activation, profile.id);
            for (std::vector<AbilityEntry> const& stack : profile.rotations)
                for (AbilityEntry const& entry : stack)
                {
                    if (!sSpellMgr->GetSpellInfo(entry.spellId))
                        throw std::runtime_error("Profile " + profile.id + ", ability " + entry.id +
                            " references unknown spell " + std::to_string(entry.spellId));
                    if (entry.explicitRank && !sSpellMgr->GetSpellInfo(entry.explicitRank))
                        throw std::runtime_error("Profile " + profile.id + ", ability " + entry.id +
                            " references unknown explicit rank " + std::to_string(entry.explicitRank));
                    if (entry.explicitRank)
                    {
                        uint32 rank = sSpellMgr->GetFirstSpellInChain(entry.spellId);
                        std::set<uint32> visited;
                        bool belongsToChain = false;
                        while (rank && visited.insert(rank).second)
                        {
                            if (rank == entry.explicitRank)
                            {
                                belongsToChain = true;
                                break;
                            }
                            rank = sSpellMgr->GetNextSpellInChain(rank);
                        }
                        if (!belongsToChain)
                            throw std::runtime_error("Profile " + profile.id + ", ability " + entry.id +
                                " explicit rank " + std::to_string(entry.explicitRank) +
                                " is not in the spell's rank chain");
                    }
                    validateCondition(validateCondition, entry.conditions, profile.id);
                }
        }
    }

    inline uint32 DetectSpecialisation(Player* player)
    {
        uint8 points[3] = {0, 0, 0};
        player->GetTalentTreePoints(points);
        uint32 result = 0;
        for (uint32 index = 1; index < 3; ++index)
            if (points[index] > points[result])
                result = index;
        return result;
    }

    inline Unit* ResolveSubject(Player* player, Unit* target, std::string const& subject)
    {
        if (subject == "self")
            return player;
        if (subject == "currentTarget")
            return target;
        if (subject == "pet")
            return player->GetPet();
        return nullptr;
    }

    struct PlayerAbilityHistory
    {
        uint32 lastSpellId = 0;
        std::chrono::steady_clock::time_point lastUpdated;
        std::optional<std::chrono::steady_clock::time_point> combatStarted;
        std::unordered_map<uint32, std::chrono::steady_clock::time_point> lastCastBySpell;
    };

    inline constexpr size_t MAX_ABILITY_HISTORY_PLAYERS = 8192;
    inline constexpr size_t MAX_ABILITY_HISTORY_SPELLS_PER_PLAYER = 256;
    inline std::mutex abilityHistoryMutex;
    inline std::unordered_map<uint64, PlayerAbilityHistory> abilityHistory;

    inline PlayerAbilityHistory& GetOrCreateAbilityHistory(uint64 playerGuid)
    {
        auto playerIt = abilityHistory.find(playerGuid);
        if (playerIt != abilityHistory.end())
            return playerIt->second;
        if (abilityHistory.size() >= MAX_ABILITY_HISTORY_PLAYERS)
        {
            auto oldest = std::min_element(abilityHistory.begin(), abilityHistory.end(),
                [](auto const& left, auto const& right)
                {
                    return left.second.lastUpdated < right.second.lastUpdated;
                });
            abilityHistory.erase(oldest);
        }
        return abilityHistory.emplace(playerGuid, PlayerAbilityHistory{}).first->second;
    }

    inline void RecordSuccessfulCast(Player* player, uint32 spellId)
    {
        if (!player || !spellId)
            return;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        uint64 playerGuid = player->GetGUID().GetCounter();
        PlayerAbilityHistory& history = GetOrCreateAbilityHistory(playerGuid);
        auto now = std::chrono::steady_clock::now();
        history.lastSpellId = spellId;
        history.lastUpdated = now;
        history.lastCastBySpell[spellId] = now;
        if (history.lastCastBySpell.size() > MAX_ABILITY_HISTORY_SPELLS_PER_PLAYER)
        {
            auto oldest = std::min_element(history.lastCastBySpell.begin(), history.lastCastBySpell.end(),
                [](auto const& left, auto const& right)
                {
                    return left.second < right.second;
                });
            history.lastCastBySpell.erase(oldest);
        }
    }

    inline void RecordCombatState(Player* player, bool inCombat)
    {
        if (!player)
            return;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        uint64 playerGuid = player->GetGUID().GetCounter();
        auto playerIt = abilityHistory.find(playerGuid);
        if (!inCombat)
        {
            if (playerIt == abilityHistory.end())
                return;
            playerIt->second.combatStarted.reset();
            playerIt->second.lastUpdated = std::chrono::steady_clock::now();
            if (!playerIt->second.lastSpellId && playerIt->second.lastCastBySpell.empty())
                abilityHistory.erase(playerIt);
            return;
        }

        PlayerAbilityHistory& history = GetOrCreateAbilityHistory(playerGuid);
        auto now = std::chrono::steady_clock::now();
        if (!history.combatStarted)
            history.combatStarted = now;
        history.lastUpdated = now;
    }

    inline void ClearAbilityHistory(Player* player)
    {
        if (!player)
            return;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        abilityHistory.erase(player->GetGUID().GetCounter());
    }

    inline std::optional<uint32> GetLastSuccessfulCast(Player* player)
    {
        if (!player)
            return std::nullopt;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        auto it = abilityHistory.find(player->GetGUID().GetCounter());
        if (it == abilityHistory.end() || !it->second.lastSpellId)
            return std::nullopt;
        return it->second.lastSpellId;
    }

    inline std::optional<uint64> GetTimeSinceSuccessfulCast(Player* player, uint32 spellId)
    {
        if (!player || !spellId)
            return std::nullopt;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        auto playerIt = abilityHistory.find(player->GetGUID().GetCounter());
        if (playerIt == abilityHistory.end())
            return std::nullopt;
        auto spellIt = playerIt->second.lastCastBySpell.find(spellId);
        if (spellIt == playerIt->second.lastCastBySpell.end())
            return std::nullopt;
        return static_cast<uint64>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - spellIt->second).count());
    }

    inline std::optional<uint64> GetCombatDuration(Player* player)
    {
        if (!player)
            return std::nullopt;
        std::lock_guard<std::mutex> lock(abilityHistoryMutex);
        auto playerIt = abilityHistory.find(player->GetGUID().GetCounter());
        if (playerIt == abilityHistory.end() || !playerIt->second.combatStarted)
            return std::nullopt;
        return static_cast<uint64>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - *playerIt->second.combatStarted).count());
    }

    inline bool Compare(double left, std::string const& operation, double right)
    {
        if (operation == "==") return left == right;
        if (operation == "!=") return left != right;
        if (operation == ">") return left > right;
        if (operation == ">=") return left >= right;
        if (operation == "<") return left < right;
        if (operation == "<=") return left <= right;
        return false;
    }

    struct ConditionTrace
    {
        std::string path;
        std::string type;
        bool matched = false;
        std::string expression;
        std::string observed;
    };

    inline std::string ConditionObservedValue(Condition const& condition, Player* player, Unit* target,
                                               uint32 enemyCount)
    {
        if (condition.isGroup)
            return {};

        Unit* subject = ResolveSubject(player, target, condition.subject);
        auto numeric = [](double value)
        {
            std::ostringstream result;
            result << value;
            return result.str();
        };
        auto boolean = [](bool value) { return value ? "true" : "false"; };

        if (condition.type == "glyphEquipped" || condition.type == "itemEquipped" ||
            condition.type == "itemSetBonus" || condition.type == "spellLearned" ||
            condition.type == "talentLearned" || condition.type == "lastSuccessfulCast" ||
            condition.type == "auraPresent")
        {
            bool present = false;
            if (condition.type == "glyphEquipped")
            {
                for (uint8 slot = 0; slot < 6; ++slot)
                    present = present || player->GetGlyph(slot) == condition.referenceId;
            }
            else if (condition.type == "itemEquipped")
            {
                for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
                {
                    Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                    present = present || (item && item->GetTemplate() &&
                        item->GetTemplate()->ItemId == condition.referenceId);
                }
            }
            else if (condition.type == "itemSetBonus")
            {
                present = std::any_of(player->ItemSetEff.begin(), player->ItemSetEff.end(),
                    [&](ItemSetEffect const* effect)
                    {
                        return effect && effect->setid == condition.referenceId &&
                            std::any_of(std::begin(effect->spells), std::end(effect->spells),
                                [](SpellInfo const* spell) { return spell != nullptr; });
                    });
            }
            else if (condition.type == "spellLearned" || condition.type == "talentLearned")
                present = player->HasSpell(condition.referenceId);
            else if (condition.type == "lastSuccessfulCast")
            {
                std::optional<uint32> lastSpell = GetLastSuccessfulCast(player);
                present = lastSpell && *lastSpell == condition.referenceId;
            }
            else
                present = subject && subject->HasAura(condition.referenceId);
            return boolean(present);
        }

        if (condition.type == "petPresent")
            return boolean(player->GetPet() != nullptr);
        if (condition.type == "petAlive")
            return boolean(player->GetPet() && player->GetPet()->IsAlive());
        if (condition.type == "targetExists")
            return boolean(target && target->IsInWorld());
        if (condition.type == "targetValid")
            return boolean(target && target->IsInWorld() && target->IsAlive() &&
                target->GetMap() == player->GetMap() && player->IsValidAttackTarget(target));
        if (condition.type == "inCombat" || condition.type == "isCasting" ||
            condition.type == "isChanneling" || condition.type == "isHostile" ||
            condition.type == "isMoving" || condition.type == "targetInFront" ||
            condition.type == "targetBehind" || condition.type == "targetInMeleeRange")
        {
            if (!subject)
                return "unavailable";
            bool value = condition.type == "inCombat" ? subject->IsInCombat() :
                (condition.type == "isCasting" ? subject->IsNonMeleeSpellCast(false) :
                (condition.type == "isChanneling" ?
                    subject->GetCurrentSpell(CURRENT_CHANNELED_SPELL) != nullptr :
                (condition.type == "isHostile" ? subject->IsHostileTo(player) :
                (condition.type == "isMoving" ? subject->isMoving() :
                (condition.type == "targetInFront" ? player->isInFront(subject, M_PI) :
                (condition.type == "targetBehind" ? player->isInBack(subject, M_PI) :
                    player->IsWithinMeleeRange(subject)))))));
            return boolean(value);
        }

        if (condition.type == "timeSinceSuccessfulCast")
        {
            std::optional<uint64> elapsed = GetTimeSinceSuccessfulCast(player, condition.referenceId);
            return elapsed ? numeric(static_cast<double>(*elapsed)) : "unavailable";
        }
        if (condition.type == "combatDuration")
        {
            std::optional<uint64> elapsed = GetCombatDuration(player);
            return elapsed ? numeric(static_cast<double>(*elapsed)) : "unavailable";
        }
        if (condition.type == "talentRank")
        {
            TalentEntry const* talent = sTalentStore.LookupEntry(condition.referenceId);
            uint32 rank = 0;
            if (talent)
                for (size_t index = 0; index < talent->RankID.size(); ++index)
                    if (talent->RankID[index] && player->HasTalent(talent->RankID[index], player->GetActiveSpec()))
                        rank = static_cast<uint32>(index + 1);
            return numeric(rank);
        }
        if (condition.type == "weaponSubclass")
        {
            Item* weapon = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
            ItemTemplate const* itemTemplate = weapon ? weapon->GetTemplate() : nullptr;
            return itemTemplate && itemTemplate->Class == ITEM_CLASS_WEAPON ?
                numeric(itemTemplate->SubClass) : "unavailable";
        }
        if (condition.type == "cooldownRemaining")
            return numeric(player->GetSpellCooldownDelay(condition.referenceId));
        if (condition.type == "enemyCount")
            return numeric(enemyCount);
        if (condition.type == "comboPoints")
            return numeric(player->GetComboPoints());
        if (condition.type == "level")
            return numeric(player->GetLevel());
        if (condition.type == "classId")
            return numeric(player->getClass());
        if (condition.type == "specialisationIndex")
            return numeric(DetectSpecialisation(player));
        if (condition.type == "targetCreatureType")
            return subject ? numeric(subject->GetCreatureType()) : "unavailable";
        if (condition.type == "targetDistance")
            return subject ? numeric(player->GetDistance(subject)) : "unavailable";
        if (condition.type == "healthPercent")
            return subject ? numeric(subject->GetHealthPct()) : "unavailable";
        if (condition.type == "health")
            return subject ? numeric(subject->GetHealth()) : "unavailable";
        if (condition.type == "missingHealth")
            return subject ? numeric(subject->GetMaxHealth() > subject->GetHealth() ?
                subject->GetMaxHealth() - subject->GetHealth() : 0) : "unavailable";
        if (condition.type == "maxHealth")
            return subject ? numeric(subject->GetMaxHealth()) : "unavailable";
        if (condition.type == "resource")
            return subject ? numeric(subject->GetPower(subject->getPowerType())) : "unavailable";
        if (condition.type == "missingResource")
        {
            if (subject)
            {
                uint32 maxPower = subject->GetMaxPower(subject->getPowerType());
                uint32 power = subject->GetPower(subject->getPowerType());
                return numeric(maxPower > power ? maxPower - power : 0);
            }
            else
                return "unavailable";
        }
        if (condition.type == "maxResource")
            return subject ? numeric(subject->GetMaxPower(subject->getPowerType())) : "unavailable";
        if (condition.type == "resourcePercent")
        {
            if (!subject)
                return "unavailable";
            Powers powerType = subject->getPowerType();
            uint32 maxPower = subject->GetMaxPower(powerType);
            return maxPower > 0 ? numeric(100.0 * subject->GetPower(powerType) / maxPower) : "unavailable";
        }
        if (condition.type == "shapeshiftForm")
            return numeric(subject ? subject->GetShapeshiftForm() : 0);
        if (condition.type == "auraStacks" || condition.type == "auraCharges" ||
            condition.type == "auraRemaining")
        {
            if (!subject)
                return "unavailable";
            Aura const* aura = subject->GetAura(condition.referenceId);
            if (!aura)
                return numeric(0);
            if (condition.type == "auraStacks")
                return numeric(aura->GetStackAmount());
            if (condition.type == "auraCharges")
                return numeric(aura->GetCharges());
            return numeric(std::max<int32>(0, aura->GetDuration()));
        }
        return {};
    }

    inline std::string ConditionExpression(Condition const& condition)
    {
        if (condition.isGroup)
            return condition.all ? "AND" : "OR";

        std::ostringstream expression;
        if (!condition.subject.empty())
            expression << condition.subject << ' ';
        if (condition.type == "auraPresent" || condition.type == "auraStacks" ||
            condition.type == "auraCharges" || condition.type == "auraRemaining" ||
            condition.type == "cooldownRemaining" || condition.type == "spellLearned" ||
            condition.type == "lastSuccessfulCast" || condition.type == "timeSinceSuccessfulCast" ||
            condition.type == "talentLearned")
            expression << "spellId=" << condition.referenceId << ' ';
        else if (condition.type == "talentRank")
            expression << "talentId=" << condition.referenceId << ' ';
        else if (condition.type == "itemEquipped")
            expression << "itemId=" << condition.referenceId << ' ';
        else if (condition.type == "itemSetBonus")
            expression << "itemSetId=" << condition.referenceId << ' ';
        else if (condition.type == "glyphEquipped")
            expression << "glyphId=" << condition.referenceId << ' ';

        expression << condition.comparison;
        if (condition.comparison != "present" && condition.comparison != "absent" &&
            condition.comparison != "true" && condition.comparison != "false")
            expression << ' ' << condition.value;
        return expression.str();
    }

    inline bool EvaluateCondition(Condition const& condition, Player* player, Unit* target, uint32 enemyCount = 1,
                                  std::vector<ConditionTrace>* trace = nullptr, std::string const& path = "conditions")
    {
        if (condition.isGroup)
        {
            bool result = condition.all;
            for (size_t index = 0; index < condition.children.size(); ++index)
            {
                bool child = EvaluateCondition(condition.children[index], player, target, enemyCount, trace,
                    path + ".rules[" + std::to_string(index) + "]");
                if (condition.all)
                    result = result && child;
                else
                    result = result || child;
            }
            if (trace)
                trace->push_back({path, condition.all ? "AND" : "OR", result,
                    ConditionExpression(condition), ConditionObservedValue(condition, player, target, enemyCount)});
            return result;
        }

        Unit* subject = ResolveSubject(player, target, condition.subject);
        bool result = false;
        if (condition.type == "glyphEquipped")
        {
            bool present = false;
            for (uint8 slot = 0; slot < 6; ++slot)
                if (player->GetGlyph(slot) == condition.referenceId)
                {
                    present = true;
                    break;
                }
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "weaponSubclass")
        {
            Item* weapon = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
            ItemTemplate const* itemTemplate = weapon ? weapon->GetTemplate() : nullptr;
            result = itemTemplate && itemTemplate->Class == ITEM_CLASS_WEAPON &&
                Compare(itemTemplate->SubClass, condition.comparison, condition.value);
        }
        else if (condition.type == "itemEquipped")
        {
            bool present = false;
            for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
            {
                Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                if (item && item->GetTemplate() && item->GetTemplate()->ItemId == condition.referenceId)
                {
                    present = true;
                    break;
                }
            }
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "itemSetBonus")
        {
            bool present = std::any_of(player->ItemSetEff.begin(), player->ItemSetEff.end(),
                [&](ItemSetEffect const* effect)
                {
                    if (!effect || effect->setid != condition.referenceId)
                        return false;
                    return std::any_of(std::begin(effect->spells), std::end(effect->spells),
                        [](SpellInfo const* spell) { return spell != nullptr; });
                });
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "spellLearned" || condition.type == "talentLearned")
        {
            bool present = player->HasSpell(condition.referenceId);
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "lastSuccessfulCast")
        {
            std::optional<uint32> lastSpell = GetLastSuccessfulCast(player);
            bool present = lastSpell && *lastSpell == condition.referenceId;
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "timeSinceSuccessfulCast")
        {
            std::optional<uint64> elapsed = GetTimeSinceSuccessfulCast(player, condition.referenceId);
            result = elapsed && Compare(static_cast<double>(*elapsed), condition.comparison, condition.value);
        }
        else if (condition.type == "combatDuration")
        {
            std::optional<uint64> elapsed = GetCombatDuration(player);
            result = elapsed && Compare(static_cast<double>(*elapsed), condition.comparison, condition.value);
        }
        else if (condition.type == "talentRank")
        {
            TalentEntry const* talent = sTalentStore.LookupEntry(condition.referenceId);
            uint32 rank = 0;
            if (talent)
                for (size_t index = 0; index < talent->RankID.size(); ++index)
                    if (talent->RankID[index] && player->HasTalent(talent->RankID[index], player->GetActiveSpec()))
                        rank = static_cast<uint32>(index + 1);
            result = Compare(rank, condition.comparison, condition.value);
        }
        else if (condition.type == "auraPresent")
        {
            bool present = subject && subject->HasAura(condition.referenceId);
            result = condition.comparison == "present" ? present : !present;
        }
        else if (condition.type == "auraStacks" || condition.type == "auraCharges" || condition.type == "auraRemaining")
        {
            Aura const* aura = subject ? subject->GetAura(condition.referenceId) : nullptr;
            double actual = 0;
            if (aura)
                actual = condition.type == "auraStacks" ? aura->GetStackAmount() :
                    (condition.type == "auraCharges" ? aura->GetCharges() : std::max<int32>(0, aura->GetDuration()));
            result = Compare(actual, condition.comparison, condition.value);
        }
        else if (condition.type == "cooldownRemaining")
            result = Compare(player->GetSpellCooldownDelay(condition.referenceId), condition.comparison, condition.value);
        else if (condition.type == "targetCreatureType")
            result = subject && Compare(subject->GetCreatureType(), condition.comparison, condition.value);
        else if (condition.type == "targetDistance")
            result = subject && Compare(player->GetDistance(subject), condition.comparison, condition.value);
        else if (condition.type == "healthPercent")
            result = subject && Compare(subject->GetHealthPct(), condition.comparison, condition.value);
        else if (condition.type == "health")
            result = subject && Compare(subject->GetHealth(), condition.comparison, condition.value);
        else if (condition.type == "missingHealth")
            result = subject && Compare(subject->GetMaxHealth() - subject->GetHealth(),
                condition.comparison, condition.value);
        else if (condition.type == "maxHealth")
            result = subject && Compare(subject->GetMaxHealth(), condition.comparison, condition.value);
        else if (condition.type == "resource")
            result = subject && Compare(subject->GetPower(subject->getPowerType()), condition.comparison, condition.value);
        else if (condition.type == "missingResource")
        {
            if (subject)
            {
                uint32 maxPower = subject->GetMaxPower(subject->getPowerType());
                uint32 power = subject->GetPower(subject->getPowerType());
                result = Compare(maxPower > power ? maxPower - power : 0,
                    condition.comparison, condition.value);
            }
        }
        else if (condition.type == "maxResource")
            result = subject && Compare(subject->GetMaxPower(subject->getPowerType()), condition.comparison, condition.value);
        else if (condition.type == "resourcePercent")
        {
            if (subject)
            {
                Powers powerType = subject->getPowerType();
                uint32 maxPower = subject->GetMaxPower(powerType);
                result = maxPower > 0 && Compare(
                    100.0 * subject->GetPower(powerType) / maxPower, condition.comparison, condition.value);
            }
        }
        else if (condition.type == "level")
            result = Compare(player->GetLevel(), condition.comparison, condition.value);
        else if (condition.type == "classId")
            result = Compare(player->getClass(), condition.comparison, condition.value);
        else if (condition.type == "specialisationIndex")
            result = Compare(DetectSpecialisation(player), condition.comparison, condition.value);
        else if (condition.type == "shapeshiftForm")
            result = Compare(subject ? subject->GetShapeshiftForm() : 0, condition.comparison, condition.value);
        else if (condition.type == "enemyCount")
            result = Compare(enemyCount, condition.comparison, condition.value);
        else if (condition.type == "comboPoints")
            result = Compare(player->GetComboPoints(), condition.comparison, condition.value);
        else if (condition.type == "inCombat")
            result = subject && subject->IsInCombat() == (condition.comparison == "true");
        else if (condition.type == "targetExists")
            result = (target && target->IsInWorld()) == (condition.comparison == "true");
        else if (condition.type == "targetValid")
            result = (target && target->IsInWorld() && target->IsAlive() &&
                target->GetMap() == player->GetMap() && player->IsValidAttackTarget(target)) ==
                (condition.comparison == "true");
        else if (condition.type == "petAlive")
            result = (player->GetPet() && player->GetPet()->IsAlive()) == (condition.comparison == "true");
        else if (condition.type == "isCasting")
            result = subject && subject->IsNonMeleeSpellCast(false) == (condition.comparison == "true");
        else if (condition.type == "isChanneling")
            result = subject && (subject->GetCurrentSpell(CURRENT_CHANNELED_SPELL) != nullptr) ==
                (condition.comparison == "true");
        else if (condition.type == "isHostile")
            result = subject && subject->IsHostileTo(player) == (condition.comparison == "true");
        else if (condition.type == "targetInFront")
            result = subject && player->isInFront(subject, M_PI) == (condition.comparison == "true");
        else if (condition.type == "targetBehind")
            result = subject && player->isInBack(subject, M_PI) == (condition.comparison == "true");
        else if (condition.type == "isMoving")
            result = subject && subject->isMoving() == (condition.comparison == "true");
        else if (condition.type == "targetInMeleeRange")
            result = subject && player->IsWithinMeleeRange(subject) == (condition.comparison == "true");
        else if (condition.type == "petPresent")
            result = (player->GetPet() != nullptr) == (condition.comparison == "true");
        if (trace)
            trace->push_back({path, condition.type, result, ConditionExpression(condition),
                ConditionObservedValue(condition, player, target, enemyCount)});
        return result;
    }

    struct SpellChoice
    {
        uint32 spellId = 0;
        Unit* target = nullptr;
        explicit operator bool() const { return spellId != 0 && target != nullptr; }
    };

    struct RotationEvaluation
    {
        bool configured = false;
        SpellChoice choice;
    };

    struct ProfileTrace
    {
        std::string id;
        std::string name;
        bool enabled = true;
        bool matched = false;
        std::string result;
        std::vector<ConditionTrace> conditions;
    };

    struct AbilityTrace
    {
        std::string id;
        uint32 spellId = 0;
        uint32 resolvedSpellId = 0;
        uint32 castResult = SPELL_CAST_OK;
        std::string result;
        std::vector<ConditionTrace> conditions;
        uint32 cooldownRemainingMs = 0;
    };

    struct RotationTrace
    {
        std::string characterName;
        std::string revision;
        uint32 classId = 0;
        uint32 specialisationIndex = 0;
        uint32 enemyCount = 1;
        uint32 health = 0;
        uint32 maxHealth = 0;
        uint32 power = 0;
        uint32 maxPower = 0;
        std::string scenario;
        std::string selectedProfile;
        std::string selectedAbility;
        std::vector<ProfileTrace> profiles;
        std::vector<AbilityTrace> abilities;
    };

    inline std::string SpellCastFailureResult(SpellCastResult result)
    {
        switch (result)
        {
            case SPELL_FAILED_NO_POWER: return "insufficientResources";
            case SPELL_FAILED_NOT_READY: return "onCooldown";
            case SPELL_FAILED_OUT_OF_RANGE: return "outOfRange";
            case SPELL_FAILED_LINE_OF_SIGHT: return "lineOfSight";
            case SPELL_FAILED_MOVING: return "movementRestricted";
            case SPELL_FAILED_BAD_TARGETS:
            case SPELL_FAILED_TARGETS_DEAD: return "invalidTarget";
            case SPELL_FAILED_NOT_INFRONT: return "targetNotInFront";
            case SPELL_FAILED_NOT_BEHIND: return "targetNotBehind";
            case SPELL_FAILED_SPELL_IN_PROGRESS: return "casting";
            default: return "spellIneligible";
        }
    }

    RotationEvaluation EvaluatePlayerRotation(Player* player, Unit* target, bool preview = false);

    inline uint32 ResolveSpellRank(Player* player, AbilityEntry const& entry)
    {
        uint32 spellId = entry.highestLearned ? entry.spellId : entry.explicitRank;
        SpellInfo const* info = spellId ? sSpellMgr->GetSpellInfo(spellId) : nullptr;
        if (!info)
            return 0;
        if (!entry.highestLearned)
            return player->HasSpell(spellId) ? spellId : 0;

        uint32 first = sSpellMgr->GetFirstSpellInChain(spellId);
        std::set<uint32> visited;
        uint32 highest = 0;
        for (uint32 next = first; next; next = sSpellMgr->GetNextSpellInChain(next))
        {
            if (!visited.insert(next).second)
                break;
            if (player->HasSpell(next) && sSpellMgr->GetSpellInfo(next))
                highest = next;
        }
        return highest;
    }

    inline size_t StackIndexForEnemyCount(uint32 enemyCount)
    {
        return enemyCount <= 1 ? 0 : (enemyCount == 2 ? 1 : 2);
    }

    inline SpellChoice EvaluateRotation(Player* player, Unit* target, RotationConfiguration const& config,
                                         uint32 enemyCount = 1, RotationTrace* trace = nullptr, bool preview = false)
    {
        if (trace)
        {
            trace->characterName = player->GetName();
            trace->revision = config.revision;
            trace->classId = player->getClass();
            trace->specialisationIndex = DetectSpecialisation(player);
            trace->enemyCount = enemyCount;
            trace->health = player->GetHealth();
            trace->maxHealth = player->GetMaxHealth();
            trace->power = player->GetPower(player->getPowerType());
            trace->maxPower = player->GetMaxPower(player->getPowerType());
            trace->scenario = StackIndexForEnemyCount(enemyCount) == 0 ? "singleTarget" :
                (StackIndexForEnemyCount(enemyCount) == 1 ? "cleave" : "aoe");
        }
        if (player->getClass() != config.classId || DetectSpecialisation(player) != config.specialisationIndex)
            return {};

        RotationProfile const* selected = nullptr;
        for (RotationProfile const& profile : config.profiles)
        {
            ProfileTrace profileTrace;
            profileTrace.id = profile.id;
            profileTrace.name = profile.name;
            profileTrace.enabled = profile.enabled;
            if (selected)
                profileTrace.result = "notEvaluatedAfterSelection";
            else if (!profile.enabled)
                profileTrace.result = "disabled";
            else
            {
                profileTrace.matched = EvaluateCondition(profile.activation, player, target, enemyCount,
                    trace ? &profileTrace.conditions : nullptr, "activationConditions");
                profileTrace.result = profileTrace.matched ? "selected" : "conditionsNotMet";
            }
            if (trace)
                trace->profiles.push_back(profileTrace);
            if (profileTrace.matched)
            {
                selected = &profile;
            }
        }
        if (!selected)
            return {};
        if (trace)
        {
            trace->selectedProfile = selected->id;
            trace->abilities.clear();
        }

        std::vector<AbilityEntry> const& stack = selected->rotations[StackIndexForEnemyCount(enemyCount)];
        SpellChoice cooldownFallback;
        std::string cooldownFallbackId;
        for (size_t index = 0; index < stack.size(); ++index)
        {
            AbilityEntry const& entry = stack[index];
            AbilityTrace abilityTrace{entry.id, entry.spellId, 0, SPELL_CAST_OK, "", {}};
            auto record = [&]()
            {
                if (trace)
                    trace->abilities.push_back(abilityTrace);
            };
            if (!entry.enabled)
            {
                abilityTrace.result = "disabled";
                record();
                continue;
            }
            Unit* castTarget = ResolveSubject(player, target, entry.target);
            bool missingPreviewTarget = preview && !target && entry.target == "currentTarget";
            if (!missingPreviewTarget && (!castTarget || !castTarget->IsInWorld() || !castTarget->IsAlive() ||
                castTarget->GetMap() != player->GetMap()))
            {
                abilityTrace.result = "invalidTarget";
                record();
                continue;
            }
            if (!missingPreviewTarget && entry.target == "currentTarget" && !player->IsValidAttackTarget(castTarget))
            {
                abilityTrace.result = "invalidTarget";
                record();
                continue;
            }
            if (!EvaluateCondition(entry.conditions, player, target, enemyCount,
                    trace ? &abilityTrace.conditions : nullptr, "conditions"))
            {
                abilityTrace.result = "conditionNotMet";
                record();
                continue;
            }
            uint32 spellId = ResolveSpellRank(player, entry);
            abilityTrace.resolvedSpellId = spellId;
            if (!spellId)
            {
                abilityTrace.result = "notLearned";
                record();
                continue;
            }
            bool onCooldown = player->HasSpellCooldown(spellId);
            if (trace)
                abilityTrace.cooldownRemainingMs = player->GetSpellCooldownDelay(spellId);
            if (onCooldown && !preview)
            {
                abilityTrace.result = "onCooldown";
                record();
                continue;
            }
            std::string eligibilityResult;
            if (preview && !missingPreviewTarget && trace)
            {
                Spell spell(player, sSpellMgr->GetSpellInfo(spellId), TRIGGERED_SILENT_NORMAL_CAST);
                spell.m_targets.SetUnitTarget(castTarget);
                bool ignoreGlobalCooldown = player->GetGlobalCooldownMgr().HasGlobalCooldown(spell.GetSpellInfo());
                SpellCastResult castResult = spell.CheckCast(true, nullptr, nullptr, ignoreGlobalCooldown, onCooldown && preview);
                abilityTrace.castResult = static_cast<uint32>(castResult);
                if (castResult != SPELL_CAST_OK)
                    eligibilityResult = SpellCastFailureResult(castResult);
            }
            if (onCooldown)
            {
                if (!cooldownFallback.spellId)
                {
                    cooldownFallback = {spellId, castTarget};
                    cooldownFallbackId = entry.id;
                }
                abilityTrace.result = missingPreviewTarget ? "previewNoTargetOnCooldown" : "onCooldown";
                record();
                continue;
            }
            abilityTrace.result = missingPreviewTarget ? "previewNoTarget" :
                (eligibilityResult.empty() ? "selected" : eligibilityResult);
            if (trace)
            {
                trace->selectedAbility = entry.id;
                trace->abilities.push_back(abilityTrace);
                for (size_t later = index + 1; later < stack.size(); ++later)
                    trace->abilities.push_back(
                        {stack[later].id, stack[later].spellId, 0, SPELL_CAST_OK, "higherPrioritySelected", {}});
            }
            return {spellId, castTarget};
        }
        if (cooldownFallback.spellId && trace)
        {
            trace->selectedAbility = cooldownFallbackId;
            for (auto& ability : trace->abilities)
                if (ability.id == cooldownFallbackId)
                    ability.result = ability.result == "previewNoTargetOnCooldown" ?
                        "previewNoTargetOnCooldown" : "previewOnCooldown";
        }
        return cooldownFallback;
    }

    inline RotationConfiguration LoadRotationConfiguration(std::string const& path, uint32 classId, uint32 specialisationIndex)
    {
        std::ifstream input(path);
        if (!input)
            throw std::runtime_error("Could not open rotation configuration: " + path);
        std::ostringstream contents;
        contents << input.rdbuf();
        if (input.bad())
            throw std::runtime_error("Could not read rotation configuration: " + path);
        RotationConfiguration config = ParseRotationConfiguration(contents.str(), classId, specialisationIndex);
        ValidateSpellReferences(config);
        return config;
    }
}
