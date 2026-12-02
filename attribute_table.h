//
// Created by Salvo Passaro on 01/12/26.
//

#ifndef SOAPP_ATTRIBUTE_TABLE_H
#define SOAPP_ATTRIBUTE_TABLE_H

#include "type_ids.h"
#include "value_constraint.h"
#include "xml.h"

#include <optional>
#include <unordered_map>

namespace soapp::wsdl {
class TypeTable;
}

namespace soapp::xsd {

class node_view;
struct SchemaContext;

// https://www.w3.org/TR/xmlschema-1/#cAttribute_Declarations
// § 3.2.2
// An attribute "specifies a simple type definition for an attribute either by reference or explicitly,
// and may provide default information."
class Attribute {
public:
    // § 3.2.2
    // "Attribute declarations can appear at the top level of a schema document,
    // or within complex type definitions, either as complete (local) declarations,
    // or by reference to top-level declarations, or within attribute group definitions"
    [[nodiscard]] static Attribute from_global_node(const node_view& attribute, const SchemaContext& context);
    [[nodiscard]] static Attribute from_local_node(const node_view& attribute, const SchemaContext& context);

    [[nodiscard]] const xml::qname& name() const noexcept { return name_; }
    [[nodiscard]] TypeRef type() const noexcept { return type_; }
    [[nodiscard]] const std::optional<ValueConstraint>& value_constraint() const noexcept {
        return value_constraint_;
    }

private:
    friend class AttributeTable;

    Attribute(xml::qname name, TypeRef type,
              std::optional<ValueConstraint> value_constraint = std::nullopt);

    xml::qname name_;
    TypeRef type_;
    std::optional<ValueConstraint> value_constraint_;
};

struct AttributeUse {
    Attribute declaration;
    bool required = false;

    // "the <attribute> element [...] with @use='prohibited', in which case the item corresponds to nothing at all"
    bool prohibited = false;

    std::optional<ValueConstraint> value_constraint;

    [[nodiscard]] static AttributeUse from_node(const node_view& attribute, SchemaContext& context);
};

class AttributeTable : public std::unordered_map<xml::qname, Attribute, xml::qname::hash> {
public:
    explicit AttributeTable(wsdl::TypeTable& types);
};

} // namespace soapp::xsd

#endif //SOAPP_ATTRIBUTE_TABLE_H
