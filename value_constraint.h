//
// Created by Salvo Passaro on 02/12/26.
//

#ifndef SOAPP_VALUE_CONSTRAINT_H
#define SOAPP_VALUE_CONSTRAINT_H

#include <optional>
#include <string>

namespace soapp::xml {
class node_view;
}

namespace soapp::xsd {

// https://www.w3.org/TR/xmlschema-1/#cAttribute_Declarations (§ 3.2.1)
// "{value constraint} reproduces the functions of XML 1.0 default and #FIXED attribute values.
// default specifies that the attribute is to appear unconditionally with the supplied value used whenever
// the attribute is not actually present;
// fixed indicates that the attribute value if present must equal the supplied constraint value,
// and if absent receives the supplied value as for default.
// Note that it is values that are supplied and/or checked, not strings"
// TODO: last sentence....

// https://www.w3.org/TR/xmlschema-1/#cElement_Declarations (§ 3.3.1)
// {value constraint} establishes a default or fixed value for an element.
// If default is specified, and if the element is empty, then the canonical form of the supplied constraint value
// becomes the [schema normalized value] of the ·validated· element in the ·post-schema-validation infoset·.
// If fixed is specified, then the element's content must either be empty, in which case fixed behaves as default,
// or its value must match the supplied constraint value.
struct ValueConstraint {
    enum class Kind { default_, fixed };

    Kind kind;
    std::string value;

    // Parse @default or @fixed on an XSD declaration, preserving empty values.
    [[nodiscard]] static std::optional<ValueConstraint> from_node(const xml::node_view& node);
};

} // namespace soapp::xsd

#endif //SOAPP_VALUE_CONSTRAINT_H
