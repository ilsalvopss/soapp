//
// Created by Salvo Passaro on 01/12/26.
//

#ifndef SOAPP_ATTRIBUTE_TABLE_H
#define SOAPP_ATTRIBUTE_TABLE_H

#include "type_ids.h"
#include "xml.h"

#include <unordered_map>

namespace soapp::wsdl {
class TypeTable;
}

namespace soapp::xsd {

class node_view;
struct SchemaContext;

// https://www.w3.org/TR/xmlschema-1/#cAttribute_Declarations
class Attribute {
public:
    enum class Scope {
        global,
        local
    };

    // Resolve a declaration or reference, reserving an ID for an inline type.
    [[nodiscard]] static Attribute from_node(const node_view& attribute, Scope scope, SchemaContext& context);

    [[nodiscard]] const xml::qname& name() const noexcept { return name_; }
    [[nodiscard]] TypeRef type() const noexcept { return type_; }

private:
    friend class AttributeTable;

    Attribute(xml::qname name, TypeRef type);

    xml::qname name_;
    TypeRef type_;
};

struct AttributeUse {
    Attribute declaration;
    bool required = false;
    bool prohibited = false;

    [[nodiscard]] static AttributeUse from_node(const node_view& attribute, SchemaContext& context);
};

class AttributeTable : public std::unordered_map<xml::qname, Attribute, xml::qname::hash> {
public:
    explicit AttributeTable(wsdl::TypeTable& types);
};

} // namespace soapp::xsd

#endif //SOAPP_ATTRIBUTE_TABLE_H
