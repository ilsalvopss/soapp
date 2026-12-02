//
// Created by Salvo Passaro on 01/12/26.
//

#include "attribute_table.h"

#include "type_table.h"
#include "xsd_types.h"

#include <fmt/format.h>

#include <string_view>
#include <utility>

namespace soapp::xsd {

Attribute::Attribute(xml::qname name, const TypeRef type, std::optional<ValueConstraint> value_constraint) :
                     name_{std::move(name)}, type_{type}, value_constraint_{std::move(value_constraint)} {}

// "the <attribute> element information item has <complexType> or <attributeGroup> as an ancestor"
Attribute Attribute::from_local_node(const node_view& attribute, const SchemaContext& context) {
    const auto name = attribute.attribute("name");
    const auto ref = attribute.attribute("ref");

    if (name.has_value() == ref.has_value())
        throw error{ "xs:attribute must contain exactly one of @name or @ref" };

    if (ref) {
        // ..  and the ref [attribute] is present
        if (attribute.attribute("type") ||
            attribute.attribute("form") ||
            attribute.child("simpleType", ns_uri) ||
            attribute.child("complexType", ns_uri))
            throw error{ "xs:attribute/@ref cannot have @type, @form, or an inline type" };

        const auto referenced_name = attribute.resolve_qname(ref->view());
        const auto found = context.attributes.find(referenced_name);

        if (found == context.attributes.end()) {
            throw error{
                fmt::format("Unknown XSD attribute: {}:{}", referenced_name.ns_uri(), referenced_name.local_name())
            };
        }

        return found->second;
    }

    // .. and the ref [attribute] is absent
    auto attr_name = attribute.local_attribute_name(name->view());
    return Attribute {
        std::move(attr_name),
        declaration_type(attribute, false, context.types)
    };
}

// "the <attribute> element information item has <schema> as its parent"
Attribute Attribute::from_global_node(const node_view& attribute, const SchemaContext& context) {
    const auto name = attribute.attribute("name");
    const auto ref = attribute.attribute("ref");
    auto value_constraint = ValueConstraint::from_node(attribute);

    if (!name)
        throw error{ "Missing required xs:attribute/@name on global attribute" };
    if (ref)
        throw error{ "Unexpected @ref on global xs:attribute" };
    if (attribute.attribute("use"))
        throw error{ "Unexpected @use on global xs:attribute" };

    auto attr_name = xml::qname{ name->view(), attribute.schema().target_namespace() };
    return Attribute{
        std::move(attr_name),
        declaration_type(attribute, false, context.types),
        std::move(value_constraint)
    };
}

AttributeUse AttributeUse::from_node(const node_view& attribute, SchemaContext& context) {
    const auto use = attribute.attribute("use");
    if (use && !use->is("optional") && !use->is("required") && !use->is("prohibited"))
        throw error{ fmt::format("Invalid xs:attribute @use value '{}'", use->view()) };

    auto value_constraint = ValueConstraint::from_node(attribute);
    if (use && value_constraint && value_constraint->kind == ValueConstraint::Kind::default_ && !use->is("optional"))
        throw error{ "xs:attribute @use must be 'optional' when a default value is present" };

    auto declaration = Attribute::from_local_node(attribute, context);
    define_inline_type(attribute, declaration.type(), context);

    return AttributeUse {
        .declaration = std::move(declaration),
        .required = use && use->is("required"),
        .prohibited = use && use->is("prohibited"),
        .value_constraint = std::move(value_constraint)
    };
}

// https://www.w3.org/TR/xmlschema-1/
// § 3.2.7 Built-in Attribute Declarations
AttributeTable::AttributeTable(wsdl::TypeTable& types) {
    const auto any_uri = types.resolve({ "anyURI", ns_uri });
    const auto schema_location = types.add_anonymous();
    types.define(schema_location, SimpleParsedType::make_list(any_uri));

    const std::pair<std::string_view, TypeRef> builtins[] = {
        { "type", types.resolve({ "QName", ns_uri }) },
        { "nil", types.resolve({ "boolean", ns_uri }) },
        { "schemaLocation", schema_location },
        { "noNamespaceSchemaLocation", any_uri }
    };

    // Prefill with the 4 built-in attributes defined in the spec
    for (const auto& [name, type] : builtins) {
        const xml::qname attribute_name{ name, "http://www.w3.org/2001/XMLSchema-instance" };
        emplace(attribute_name, Attribute{ attribute_name, type });
    }
}

} // namespace soapp::xsd
