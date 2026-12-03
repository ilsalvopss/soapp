//
// Created by Salvo Passaro on 21/09/26.
//

#ifndef SOAPP_ELEMENT_TABLE_H
#define SOAPP_ELEMENT_TABLE_H

#include "type_ids.h"
#include "value_constraint.h"
#include "xml.h"

#include <optional>
#include <unordered_map>
#include <vector>

namespace soapp::xsd {

class node_view;
struct SchemaContext;

// https://www.w3.org/TR/xmlschema-1/#cElement_Declarations
// § 3.3.2
// "an <element> element information item specifies a type definition for an element either by reference or explicitly,
// and may provide occurrence and default information"
class Element {
public:
    // Resolve a declaration or reference, reserving an ID for an inline type.
    [[nodiscard]] static Element from_global_node(const node_view& element, const SchemaContext& context);
    [[nodiscard]] static Element from_local_node(const node_view& element, const SchemaContext& context);

    [[nodiscard]] const xml::qname& name() const noexcept { return name_; }
    [[nodiscard]] TypeRef type() const noexcept { return type_; }
    [[nodiscard]] const std::optional<ValueConstraint>& value_constraint() const noexcept {
        return value_constraint_;
    }

private:
    Element(xml::qname name, TypeRef type, std::optional<ValueConstraint> value_constraint = std::nullopt);

    xml::qname name_;
    TypeRef type_;
    std::optional<ValueConstraint> value_constraint_;
};

struct Occurs {
    std::size_t min = 1;
    std::optional<std::size_t> max = 1; // nullopt means unbounded
};

// https://www.w3.org/TR/xmlschema-1/#Particle_details
struct ElementParticle {
    Element declaration;
    Occurs occurs;

    [[nodiscard]] static ElementParticle from_node(const node_view& element, SchemaContext& context);
};

class ElementTable {
public:
    using ElementId = std::uint32_t;

    ElementTable() = default;

    [[nodiscard]] ElementId declare(const xml::qname& name);

    void define(ElementId id, Element declaration);

    [[nodiscard]] std::optional<ElementId> find(const xml::qname& name) const noexcept;

    [[nodiscard]] const Element& resolve(const xml::qname& name) const;

    [[nodiscard]] std::size_t size() const noexcept;

private:
    [[nodiscard]] std::optional<Element>& get(ElementId id);

    [[nodiscard]] const std::optional<Element>& get(ElementId id) const;

    ElementId next_id_ = 0;
    std::vector<std::optional<Element>> declarations_;
    std::unordered_map<xml::qname, ElementId, xml::qname::hash> names_;
};

}

#endif //SOAPP_ELEMENT_TABLE_H
