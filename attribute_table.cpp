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

Attribute::Attribute(xml::qname name, const TypeRef type) : name_{std::move(name)}, type_{type} {}

// https://www.w3.org/TR/xmlschema-1/#cAttribute_Declarations
// § 3.2.2
// "Attribute declarations can appear at the top level of a schema document,
// or within complex type definitions, either as complete (local) declarations,
// or by reference to top-level declarations, or within attribute group definitions"
Attribute Attribute::from_node(const node_view& attribute, const Scope scope, SchemaContext& context) {
    const auto name = attribute.attribute("name");
    const auto ref = attribute.attribute("ref");

    if (scope == Scope::global) {
        if (!name)
            throw error{ "Missing required xs:attribute/@name on global attribute" };
        if (ref)
            throw error{ "Unexpected @ref on global xs:attribute" };
    } else {
        if (!name && !ref)
            throw error{ "xs:attribute must contain exactly one of @name or @ref" };
    }

    if (ref) {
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

    auto attribute_name = scope == Scope::global
                            ? xml::qname{ name->view(), attribute.schema().target_namespace() }
                            : attribute.local_attribute_name(name->view());

    return Attribute{ std::move(attribute_name), declaration_type(attribute, false, context.types) };
}

AttributeUse AttributeUse::from_node(const node_view& attribute, SchemaContext& context) {
    const auto use = attribute.attribute("use");
    if (use && !use->is("optional") && !use->is("required") && !use->is("prohibited"))
        throw error{ fmt::format("Invalid xs:attribute @use value '{}'", use->view()) };

    auto declaration = Attribute::from_node(attribute, Attribute::Scope::local, context);
    define_inline_type(attribute, declaration.type(), context);

    return AttributeUse {
        .declaration = std::move(declaration),
        .required = use && use->view() == "required",
        .prohibited = use && use->view() == "prohibited"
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
