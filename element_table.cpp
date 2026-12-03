//
// Created by Salvo Passaro on 21/09/26.
//

#include "element_table.h"

#include "xsd_types.h"

#include <fmt/format.h>

#include <charconv>
#include <stdexcept>
#include <utility>

namespace soapp::xsd {
namespace {

// given a node, try to parse its @minOccurs and @maxOccurs attributes
// TODO: this should be probably eventually factored out
Occurs parse_occurs(const xml::node_view& element) {
    Occurs occurs;

    auto parse_non_negative = [](const xml::owned_string& value) {
        std::size_t result = 0;
        const auto text = value.view();
        const auto [end, status] =
            std::from_chars(text.data(), text.data() + text.size(), result);

        if (status != std::errc{} || end != text.data() + text.size())
            throw error{ fmt::format("Invalid non-negative value '{}'", text) };

        return result;
    };

    if (const auto min = element.attribute("minOccurs"))
        occurs.min = parse_non_negative(*min);

    if (const auto max = element.attribute("maxOccurs")) {
        if (max->is("unbounded"))
            occurs.max = std::nullopt;
        else
            occurs.max = parse_non_negative(*max);
    }

    if (occurs.max && occurs.min > *occurs.max)
        throw error{ "xs:element minOccurs greater than maxOccurs" };

    return occurs;
}

} // namespace

Element::Element(xml::qname name, const TypeRef type, std::optional<ValueConstraint> value_constraint) :
    name_{std::move(name)}, type_{type}, value_constraint_{std::move(value_constraint)} {}

// § 3.3.2
// "the <element> element information item has <schema> as its parent"...
Element Element::from_global_node(const node_view& element, const SchemaContext& context) {
    const auto name = element.attribute("name");

    if (!name)
        throw error{ "Missing required xs:element/@name on global element" };

    if (element.attribute("ref"))
        throw error{ "Unexpected @ref on global xs:element" };

    if (element.attribute("form"))
        throw error{ "Unexpected @form on global xs:element" };

    if (element.attribute("minOccurs") || element.attribute("maxOccurs"))
        throw error{ "Unexpected occurrence bounds on global xs:element" };

    // TODO: we're currently ignoring @substitutionGroup which could affect the resolved type
    if (element.attribute("substitutionGroup"))
        throw error{ "@substitutionGroup on global xs:element is unsupported yet :(" };

    return Element {
        xml::qname{ name->view(), element.schema().target_namespace() },
        declaration_type(element, true, context.types),
        ValueConstraint::from_node(element)
    };
}

// "the <element> element information item has <complexType> or <group> as an ancestor"
Element Element::from_local_node(const node_view& element, const SchemaContext& context) {
    const auto name = element.attribute("name");
    const auto ref = element.attribute("ref");

    if (name.has_value() == ref.has_value())
        throw error{ "xs:element must contain exactly one of @name or @ref" };

    // "and the ref [attribute] is present"
    if (ref) {
        if (element.attribute("type") ||
            element.attribute("form") ||
            element.attribute("default") ||
            element.attribute("fixed") ||
            element.child("simpleType", ns_uri) ||
            element.child("complexType", ns_uri))
            throw error{ "xs:element/@ref cannot have @type, @form, @default, @fixed, or an inline type" };

        return context.elements.resolve(element.resolve_qname(ref->view()));
    }

    return Element {
        element.local_element_name(name->view()),
        declaration_type(element, true, context.types),
        ValueConstraint::from_node(element)
    };
}

ElementParticle ElementParticle::from_node(const node_view& element, SchemaContext& context) {
    auto declaration = Element::from_local_node(element, context);
    define_inline_type(element, declaration.type(), context);

    return ElementParticle {
        .declaration = std::move(declaration),
        .occurs = parse_occurs(element)
    };
}

ElementTable::ElementId ElementTable::declare(const xml::qname& name) {
    if (names_.contains(name))
        throw error {
            fmt::format("Duplicate XSD element declaration: {}:{}", name.ns_uri(), name.local_name())
        };

    const auto id = next_id_++;
    names_.emplace(name, id);
    declarations_.emplace_back(std::nullopt);
    return id;
}

void ElementTable::define(const ElementId id, Element declaration) {
    auto& element = get(id);
    if (element)
        throw error{fmt::format("Element {} is already defined", id)};

    element = std::move(declaration);
}

const Element& ElementTable::resolve(const xml::qname& name) const {
    if (const auto id = find(name)) {
        if (const auto& element = get(*id))
            return *element;

        throw error{ fmt::format("Element {}:{} is not defined", name.ns_uri(), name.local_name()) };
    }

    throw error{
        fmt::format("Unknown XSD element: {}:{}", name.ns_uri(), name.local_name())
    };
}

std::optional<ElementTable::ElementId> ElementTable::find(const xml::qname& name) const noexcept {
    if (const auto it = names_.find(name); it != names_.end())
        return it->second;

    return std::nullopt;
}

std::size_t ElementTable::size() const noexcept {
    return declarations_.size();
}

std::optional<Element>& ElementTable::get(const ElementId id) {
    if (id >= declarations_.size())
        throw std::out_of_range{"Invalid XSD ElementId"};

    return declarations_[id];
}

const std::optional<Element>& ElementTable::get(const ElementId id) const {
    if (id >= declarations_.size())
        throw std::out_of_range{"Invalid XSD ElementId"};

    return declarations_[id];
}

} // namespace soapp::xsd
