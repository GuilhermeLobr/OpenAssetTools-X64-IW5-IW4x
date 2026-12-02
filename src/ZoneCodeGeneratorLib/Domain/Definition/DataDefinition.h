#pragma once

#include <string>

enum class DataDefinitionType
{
    STRUCT,
    UNION,
    ENUM,
    TYPEDEF,
    BASE_TYPE,
    FORWARD_DECLARATION
};

class DataDefinition
{
public:
    DataDefinition() = default;
    DataDefinition(std::string _namespace, std::string name);

    virtual ~DataDefinition() = default;
    DataDefinition(const DataDefinition& other) = default;
    DataDefinition(DataDefinition&& other) noexcept = default;
    DataDefinition& operator=(const DataDefinition& other) = default;
    DataDefinition& operator=(DataDefinition&& other) noexcept = default;

    [[nodiscard]] virtual DataDefinitionType GetType() const = 0;
    [[nodiscard]] virtual unsigned GetAlignment() const = 0;
    [[nodiscard]] virtual bool GetForceAlignment() const = 0;
    [[nodiscard]] virtual unsigned GetSize() const = 0;
    // MW3 x64 fork: the alignment used when allocating this type in a zone block. It equals GetAlignment() except for
    // MW3 x64, which lays structs out naturally (8-byte pointers) but allocates them with the alignments of the
    // original x86 build (pointer alignment 4). See sp_intro.ff virtual block size.
    [[nodiscard]] virtual unsigned GetBlockAlignment() const
    {
        return GetAlignment();
    }

    [[nodiscard]] std::string GetFullName() const;

    std::string m_namespace;
    std::string m_name;
};
