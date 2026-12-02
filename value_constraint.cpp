//
// Created by Salvo Passaro on 02/12/26.
//

#include "value_constraint.h"

#include "xml.h"
#include "xsd_types.h"

#include <fmt/format.h>

namespace soapp::xsd {

std::optional<ValueConstraint> ValueConstraint::from_node(const xml::node_view& node) {
    const auto default_ = node.attribute("default");
    const auto fixed = node.attribute("fixed");

    if (default_ && fixed)
        throw error{ fmt::format("xs:{} must contain at most one of @default and @fixed", node.name()) };

    if (default_)
        return ValueConstraint{ ValueConstraint::Kind::default_, std::string{ default_->view() } };

    if (fixed)
        return ValueConstraint{ ValueConstraint::Kind::fixed, std::string{ fixed->view() } };

    return std::nullopt;
}

} // namespace soapp::xsd
