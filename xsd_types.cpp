//
// Created by Salvo Passaro on 15/09/26.
//

#include "xsd_types.h"

#include "element_table.h"
#include "io.h"
#include "type_table.h"

#include <fmt/format.h>

#include <charconv>
#include <iostream>
#include <span>
#include <utility>

namespace soapp::xsd {
namespace {

// https://www.w3.org/TR/xmlschema-1/#Attribute_Declaration_details
// https://www.w3.org/TR/xmlschema-1/#Element_Declaration_details
bool parse_qualified_attr(const xml::node_view& node, const xml::zstring_view attribute, const bool default_qualified) {
    if (const auto form = node.attribute(attribute)) {
        if (form->view() == "qualified")
            return true;
        if (form->view() == "unqualified")
            return false;

        throw error{ "Invalid @form value" };
    }

    return default_qualified;
}

} // namespace

std::vector<node_view> node_view::children() const {
    const auto children = xml::node_view::children();
    std::vector<node_view> result;
    result.reserve(children.size());

    for (const auto child : children)
        result.emplace_back(child, schema());

    return result;
}

std::vector<node_view> node_view::children(const std::string_view local_name, const std::string_view namespace_uri) const {
    const auto children = xml::node_view::children(local_name, namespace_uri);
    std::vector<node_view> result;
    result.reserve(children.size());

    for (const auto child : children)
        result.emplace_back(child, schema());

    return result;
}

std::optional<node_view> node_view::child(const std::string_view local_name,
                                          const std::string_view namespace_uri) const noexcept {
    if (const auto child = xml::node_view::child(local_name, namespace_uri))
        return node_view{ *child, schema() };

    return std::nullopt;
}

xml::qname node_view::resolve_qname(const std::string_view value) const {
    auto name = xml::node_view::resolve_qname(value);

    if (schema().namespace_adopted() && name.ns_uri().empty())
        return xml::qname{ name.local_name(), schema().target_namespace() };

    return name;
}

xml::qname node_view::local_element_name(const std::string_view name) const {
    const auto ns = parse_qualified_attr(*this, "form", schema().elements_qualified())
                        ? schema().target_namespace() : std::string_view{};

    return xml::qname{ name, ns };
}

xml::qname node_view::local_attribute_name(const std::string_view name) const {
    const auto ns = parse_qualified_attr(*this, "form", schema().attributes_qualified())
                        ? schema().target_namespace() : std::string_view{};

    return xml::qname{ name, ns };
}

SimpleParsedType::SimpleParsedType(Definition definition) : definition_{std::move(definition)} {}

const SimpleParsedType::Definition& SimpleParsedType::definition() const noexcept {
    return definition_;
}

std::vector<TypeRef> SimpleParsedType::dependencies(const wsdl::TypeTable& type_table) const {
    std::vector<TypeRef> dependencies;
    std::string_view role;

    if (const auto* restriction = std::get_if<Restriction>(&definition())) {
        dependencies.push_back(restriction->base);
        role = "restriction base";
    } else if (const auto* list = std::get_if<List>(&definition())) {
        dependencies.push_back(list->item_type);
        role = "list item type";
    } else if (const auto* union_ = std::get_if<Union>(&definition())) {
        dependencies = union_->member_types;
        role = "union member type";
    }

    // Builtins are already complete; every other dependency must itself be simple.
    std::erase_if(dependencies, [&](const TypeRef dependency) {
        const auto& required = type_table.get(dependency).definition();
        if (std::holds_alternative<BuiltinType>(required))
            return true;
        if (!std::holds_alternative<SimpleParsedType>(required))
            throw std::runtime_error{"Simple-type " + std::string{ role } + " is not a simple type"};
        return false;
    });

    return dependencies;
}

std::vector<TypeRef> ComplexParsedType::dependencies(const wsdl::TypeTable& type_table) const {
    std::vector<TypeRef> dependencies;
    const auto content = ComplexParsedType::content();

    if (content.base) // This type derives from a base type, so that base type is a dependency.
        dependencies.push_back(*content.base);

    if (!content.base || content.derivation == Derivation::extension) {
        for (const auto& element : content.elements) {
            if (element.occurs.max != 0)
                dependencies.push_back(element.type);
        }

        for (const auto& attribute : content.attributes) {
            if (!attribute.prohibited)
                dependencies.push_back(attribute.type);
        }
    }

    std::erase_if(dependencies, [&](const TypeRef dependency) {
        const auto& required = type_table.get(dependency).definition();
        if (std::holds_alternative<xsd::BuiltinType>(required))
            return true;
        if (std::holds_alternative<std::monostate>(required))
            throw std::runtime_error{"Undefined type dependency: " + std::to_string(dependency)};
        return false;
    });
    return dependencies;
}

std::string SimpleParsedType::print() const {
    if (const auto* restriction = std::get_if<Restriction>(&definition_))
        return fmt::format("SimpleParsedType(restriction of ={})", restriction->base);

    if (const auto* list = std::get_if<List>(&definition_))
        return fmt::format("SimpleParsedType(list of ={})", list->item_type);

    const auto& union_ = std::get<Union>(definition_);
    return fmt::format("SimpleParsedType(union_members={})", union_.member_types.size());
}

ComplexParsedType::ComplexParsedType(Definition definition) : definition_{std::move(definition)} {}

const ComplexParsedType::Definition& ComplexParsedType::definition() const noexcept {
    return definition_;
}

ComplexParsedType::ContentView ComplexParsedType::content() const {
    if (const auto* content = std::get_if<DirectContent>(&definition_)) {
        std::span<const Element> elements;

        if (content->sequence) // we support only sequences for now :)
            elements = std::span{ content->sequence->elements };

        return { .elements = elements, .attributes = content->attributes };
    }

    if (const auto* content = std::get_if<SimpleContent>(&definition_)) {
        return { .base = content->base, .derivation = content->derivation, .attributes = content->attributes };
    }

    const auto& content = std::get<ComplexContent>(definition_);

    std::span<const Element> elements;

    if (content.sequence) // we support only sequences for now :)
        elements = std::span{ content.sequence->elements };

    return { .base = content.base,
                .derivation = content.derivation,
                .elements = elements,
                .attributes = content.attributes
    };
}

XSDSchema::XSDSchema(xml::document&& doc, const std::optional<std::string_view>& base_ns) :
    XSDSchema(doc.root().value(), doc.base(), base_ns) {
    document_ = std::make_unique<xml::document>(std::move(doc));
}

XSDSchema::XSDSchema(const xml::node_view schema, xml::uri&& base, const std::optional<std::string_view>& base_ns) :
    XSDSchema(schema, std::move(base), find_target_namespace(schema, base_ns)) {}

XSDSchema::XSDSchema(const xml::node_view schema, xml::uri&& base, NsInfo ns_info) :
                     schema_{schema},
                     target_namespace_{std::move(ns_info.first)},
                     namespace_adopted_{ns_info.second},
                     elements_qualified_{parse_qualified_attr(schema_, "elementFormDefault", false)},
                     attributes_qualified_{parse_qualified_attr(schema_, "attributeFormDefault", false)},
                     base_{base} {
    if (!schema_.is("schema", ns_uri))
        throw error{"Expected xs:schema"};

    const auto declared_namespace = namespace_adopted_ ? std::string_view{} : std::string_view{target_namespace_};

    // As far as I understood, <import> and <include> both allow to "include" other schemas, but:
    // - include is for schemas in the same namespace (targetNamespace), so definitions are merged into this schema
    // - import is for schemas in a different namespace (targetNamespace)

    // https://www.w3.org/TR/xmlschema-1/#layer2
    // § 4.2.1
    for (const auto include : schema_.children("include", ns_uri)) {
        const auto schemaLocation_attr = include.attribute("schemaLocation");
        if (!schemaLocation_attr) {
            // "It is not an error for the ·actual value· of the schemaLocation [attribute] to fail
            // to resolve it all, in which case no corresponding inclusion is performed"
            continue;
        }

        xml::uri resolved_uri = base_.resolve(schemaLocation_attr->zview());
        if (!base_.local() && resolved_uri.local()) {
            std::cerr << "Remote schema wants to import local file... smelly?? Skipping" << std::endl;
            continue;
        }

        const auto schema_content = io::fetch(resolved_uri.string());

        auto candidate = XSDSchema {
            xml::document::parse(schema_content, std::move(resolved_uri)), target_namespace_
        };

        // "Such included schema documents must either have the same targetNamespace as the <include>ing schema
        // document, or no targetNamespace at all, in which case the <include>d schema document is converted
        // to the <include>ing schema document's targetNamespace"
        if (!candidate.namespace_adopted() && !candidate.target_namespace().empty()) {
            if (candidate.target_namespace() != declared_namespace)
                throw error{ "Included schema targetNamespace does not match including schema" };
        }

        imported_schemas.push_back(std::move(candidate));
    }

    // https://www.w3.org/TR/xmlschema-1/#layer2
    // § 4.2.3
    for (const auto import : schema_.children("import", ns_uri)) {
        const auto namespace_attr = import.attribute("namespace");
        const auto schemaLocation_attr = import.attribute("schemaLocation");

        // When no schemaLocation [attribute] is present, the schema author is leaving the identification of
        // that schema to the instance, application or user, via the mechanisms described [...] in §4.3"
        if (!schemaLocation_attr)
            throw error{ "Missing required xs:import/@schemaLocation" };

        xml::uri resolved_uri = base_.resolve(schemaLocation_attr->zview());
        if (!base_.local() && resolved_uri.local()) {
            std::cerr << "Remote schema wants to import local file... smelly?? Skipping" << std::endl;
            continue;
        }

        const auto schema_content = io::fetch(resolved_uri.string());

        auto imported_schema = XSDSchema{ xml::document::parse(schema_content, std::move(resolved_uri)) };
        if (namespace_attr) {
            // 1.1 If the namespace [attribute] is present, then its ·actual value· must not match
            // the ·actual value· of the enclosing <schema>'s targetNamespace [attribute].
            if (declared_namespace == namespace_attr->view())
                throw error{ "Imported schema has same targetNamespace as importing schema" };

            // 3.1 If there is a namespace [attribute], then its ·actual value· must be identical to
            // the ·actual value· of the targetNamespace [attribute] of SII.
            if (imported_schema.target_namespace() != namespace_attr->view())
                throw error{ "Imported schema targetNamespace does not match xs:import/@namespace" };
        } else {
            // 1.2 "If the namespace attribute is not present, then the enclosing <schema> must have a targetNamespace"
            if (declared_namespace.empty())
                throw error{ "Missing required xs:import/@namespace" };
        }

        imported_schemas.push_back(std::move(imported_schema));
    }
}

XSDSchema::NsInfo XSDSchema::find_target_namespace(const xml::node_view& schema,
                                                   const std::optional<std::string_view>& base_ns) {
    if (const auto target_ns = schema.attribute("targetNamespace"))
        return { std::string{ target_ns->view() }, false };

    if (base_ns)
        return { std::string{ *base_ns }, !base_ns->empty() };

    return {};
}

xml::qname XSDSchema::declared_name(const std::string_view name) const {
    return xml::qname{ name, target_namespace_ };
}

bool XSDSchema::mark_visited(SchemaContext& context) const {
    // https://en.cppreference.com/cpp/container/unordered_set/emplace

    auto id = std::string { base_.string() };
    id += "@" + target_namespace_ ;

    if (document_)
        return context.visited_documents.emplace(std::hash<std::string>{}(id)).second;

    return true;
}

SimpleParsedType SimpleParsedType::from_node(const node_view& simple_type, wsdl::TypeTable& type_table) {
    const auto restriction = simple_type.child("restriction", ns_uri);
    const auto list = simple_type.child("list", ns_uri);
    const auto union_ = simple_type.child("union", ns_uri);

    const auto variety_count = static_cast<unsigned>(restriction.has_value())
                                     + static_cast<unsigned>(list.has_value())
                                     + static_cast<unsigned>(union_.has_value());
    if (variety_count != 1)
        throw error{ "xs:simpleType must contain exactly one of xs:restriction, xs:list, or xs:union" };

    if (restriction)
        return parse_restriction(*restriction, type_table);

    if (list)
        return parse_list(*list, type_table);

    if (union_)
        return parse_union(*union_, type_table);

    throw error{ "Unsupported xs:simpleType variety" };
}

// https://www.w3.org/TR/xmlschema-1/#element-restriction
SimpleParsedType SimpleParsedType::parse_restriction(const node_view& restriction, wsdl::TypeTable& type_table) {
    const auto base = restriction.attribute("base");
    const auto inline_simple_type = restriction.child("simpleType", ns_uri);

    // The spec says there must be exactly one xs:restriction/@base or xs:restriction/xs:simpleType child, not both.
    if (base.has_value() == inline_simple_type.has_value())
        throw error{ "xs:restriction must contain exactly one of @base or xs:simpleType" };

    if (!base) {
        auto inline_type = from_node(*inline_simple_type, type_table);
        const auto base_id = type_table.add_anonymous();

        type_table.define(base_id, std::move(inline_type));

        return SimpleParsedType{ Restriction{ base_id } };
    }

    const auto base_name = restriction.resolve_qname(base->view());
    const auto base_id = type_table.resolve(base_name);

    return SimpleParsedType{ Restriction{ base_id } };
}

// https://www.w3.org/TR/xmlschema-1/#element-list
SimpleParsedType SimpleParsedType::parse_list(const node_view& list, wsdl::TypeTable& type_table) {
    TypeRef item_id;

    if (const auto item_type_attr = list.attribute("itemType")) {
        const auto item_name = list.resolve_qname(item_type_attr->view());
        item_id = type_table.resolve(item_name);
    } else if (const auto inline_simple_type = list.child("simpleType", ns_uri)) {
        auto inline_type = from_node(*inline_simple_type, type_table);

        item_id = type_table.add_anonymous();
        type_table.define(item_id, std::move(inline_type));
    } else {
        throw error{ "Missing required xs:list/@itemType or xs:list/xs:simpleType" };
    }

    return SimpleParsedType{ List{ item_id } };
}

// https://www.w3.org/TR/xmlschema-1/#element-union
SimpleParsedType SimpleParsedType::parse_union(const node_view& union_, wsdl::TypeTable& type_table) {
    std::vector<TypeRef> member_types;

    if (const auto member_types_attr = union_.attribute("memberTypes")) {
        constexpr std::string_view whitespace = " \t\r\n";
        auto names = member_types_attr->view();

        for (auto start = names.find_first_not_of(whitespace); start != std::string_view::npos;
             start = names.find_first_not_of(whitespace)) {
            names.remove_prefix(start);
            const auto end = names.find_first_of(whitespace);
            const auto member_name = union_.resolve_qname(names.substr(0, end));
            member_types.push_back(type_table.resolve(member_name));
            if (end == std::string_view::npos)
                break;
            names.remove_prefix(end);
        }
    }

    // Explicit references precede inline definitions by the spec;

    for (const auto simple_type : union_.children("simpleType", ns_uri)) {
        auto inline_type = from_node(simple_type, type_table);
        const auto member_id = type_table.add_anonymous();
        type_table.define(member_id, std::move(inline_type));
        member_types.push_back(member_id);
    }

    if (member_types.empty())
        throw error{ "xs:union must contain at least one member type" };

    return SimpleParsedType{ Union{ std::move(member_types) } };
}

ComplexParsedType ComplexParsedType::from_node(const node_view& complex_type, SchemaContext& context) {
    const auto simple_content = complex_type.child("simpleContent", ns_uri);
    const auto complex_content = complex_type.child("complexContent", ns_uri);

    if (simple_content && complex_content)
        throw error{ "xs:complexType contains both xs:simpleContent and xs:complexContent" };

    if (simple_content)
        return parse_simple_content(*simple_content, context);

    if (complex_content)
        return parse_complex_content(*complex_content, context);

    return parse_direct_content(complex_type, context);
}

ComplexParsedType::Occurs ComplexParsedType::parse_occurs(const xml::node_view& element) {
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
        if (max->view() == "unbounded")
            occurs.max = std::nullopt;
        else
            occurs.max = parse_non_negative(*max);
    }

    if (occurs.max && occurs.min > *occurs.max)
        throw error{ "xs:element minOccurs greater than maxOccurs" };

    return occurs;
}

TypeRef ComplexParsedType::declaration_type(const node_view& declaration,
                                            const bool allow_complex,
                                            wsdl::TypeTable& type_table) {
    const auto type_attr = declaration.attribute("type");
    const auto simple_type = declaration.child("simpleType", ns_uri);
    const auto complex_type = declaration.child("complexType", ns_uri);

    const auto inline_count = static_cast<unsigned>(simple_type.has_value())
                                    + static_cast<unsigned>(complex_type.has_value());

    if (type_attr && inline_count != 0)
        throw error{ "An XSD declaration cannot have both @type and an inline type" };

    if (inline_count > 1)
        throw error{ "An XSD declaration cannot contain both xs:simpleType and xs:complexType" };

    if (complex_type && !allow_complex)
        throw error{ "Unexpected inline xs:complexType found" };

    if (type_attr)
        return type_table.resolve(declaration.resolve_qname(type_attr->view()));

    if (inline_count != 0)
        return type_table.add_anonymous();

    const auto default_type = allow_complex ? "anyType" : "anySimpleType";
    return type_table.resolve(xml::qname{ default_type, ns_uri });
}

void ComplexParsedType::define_inline_type(const node_view& declaration, const TypeRef id, SchemaContext& context) {
    if (const auto simple_type = declaration.child("simpleType", ns_uri))
        context.types.define(id, SimpleParsedType::from_node(*simple_type, context.types));
    else if (const auto complex_type = declaration.child("complexType", ns_uri))
        context.types.define(id, from_node(*complex_type, context));
}

TypeRef ComplexParsedType::parse_declaration_type(const node_view& declaration,
                                                  const bool allow_complex,
                                                  SchemaContext& context) {
    const auto id = declaration_type(declaration, allow_complex, context.types);
    define_inline_type(declaration, id, context);
    return id;
}

ComplexParsedType::Element ComplexParsedType::parse_element(const node_view& element, SchemaContext& context) {
    const auto name = element.attribute("name");
    const auto ref = element.attribute("ref");

    if (name.has_value() == ref.has_value())
        throw error{ "xs:element must contain exactly one of @name or @ref" };

    if (ref) {
        if (element.attribute("type") ||
            element.attribute("form") ||
            element.child("simpleType", ns_uri) ||
            element.child("complexType", ns_uri))
            throw error{ "xs:element/@ref cannot have @type, @form, or an inline type" };

        const auto referenced_name = element.resolve_qname(ref->view());

        return Element {
            .name = referenced_name,
            .type = context.elements.resolve(referenced_name),
            .occurs = parse_occurs(element)
        };
    }

    return Element {
        .name = element.local_element_name(name->view()),
        .type = parse_declaration_type(element, true, context),
        .occurs = parse_occurs(element)
    };
}

ComplexParsedType::Attribute ComplexParsedType::parse_attribute(const node_view& attribute,
                                                                SchemaContext& context) {
    const auto name = attribute.attribute("name");
    const auto ref = attribute.attribute("ref");
    const auto use = attribute.attribute("use");

    if (use && use->view() != "optional" && use->view() != "required" && use->view() != "prohibited")
        throw error{ fmt::format("Invalid xs:attribute @use value '{}'", use->view()) };

    if (name.has_value() == ref.has_value())
        throw error{ "xs:attribute must contain exactly one of @name or @ref" };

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

        return Attribute{
            .name = referenced_name,
            .type = found->second,
            .required = use && use->view() == "required",
            .prohibited = use && use->view() == "prohibited"
        };
    }

    return Attribute {
        .name = attribute.local_attribute_name(name->view()),
        .type = parse_declaration_type(attribute, false, context),
        .required = use && use->view() == "required",
        .prohibited = use && use->view() == "prohibited"
    };
}

std::vector<ComplexParsedType::Attribute> ComplexParsedType::parse_attributes(const node_view& container,
                                                                              SchemaContext& context) {
    std::vector<Attribute> attributes;
    for (const auto attribute : container.children("attribute", ns_uri))
        attributes.push_back(parse_attribute(attribute, context));

    return attributes;
}

ComplexParsedType::Sequence ComplexParsedType::parse_sequence(const node_view& sequence, SchemaContext& context) {
    Sequence result;

    for (const auto element : sequence.children("element", ns_uri))
        result.elements.push_back(parse_element(element, context));

    return result;
}

ComplexParsedType ComplexParsedType::parse_direct_content(const node_view& complex_type, SchemaContext& context) {
    if (complex_type.child("choice", ns_uri) || complex_type.child("all", ns_uri)) {
        std::cerr << "Warning: xs:choice and xs:all are not supported yet; doing a fake parse" << std::endl;

        return ComplexParsedType { DirectContent {
                .sequence = std::nullopt,
                .attributes = parse_attributes(complex_type, context)
            }
        };
    }

    const auto sequences = complex_type.children("sequence", ns_uri);
    if (sequences.size() > 1)
        throw error{ "xs:complexType contains multiple xs:sequence elements" };

    std::optional<Sequence> sequence;
    if (!sequences.empty())
        sequence = parse_sequence(sequences.front(), context);

    return ComplexParsedType{ DirectContent {
        .sequence = std::move(sequence),
        .attributes = parse_attributes(complex_type, context)
    }};
}

ComplexParsedType ComplexParsedType::parse_simple_content(const node_view& simple_content, SchemaContext& context) {
    const auto extension = simple_content.child("extension", ns_uri);
    const auto restriction = simple_content.child("restriction", ns_uri);

    if (extension && restriction)
        throw error{ "xs:simpleContent contains both xs:extension and xs:restriction" };

    const auto derivation = extension ? extension : restriction;
    if (!derivation)
        throw error{ "Missing xs:extension or xs:restriction in xs:simpleContent" };

    const auto base = derivation->attribute("base");
    if (!base)
        throw error{ "Missing required @base on xs:simpleContent derivation" };

    return ComplexParsedType{ SimpleContent {
        .base = context.types.resolve(derivation->resolve_qname(base->view())),
        .derivation = extension ? Derivation::extension : Derivation::restriction,
        .attributes = parse_attributes(*derivation, context)
    }};
}

ComplexParsedType ComplexParsedType::parse_complex_content(const node_view& complex_content, SchemaContext& context) {
    const auto extension = complex_content.child("extension", ns_uri);
    const auto restriction = complex_content.child("restriction", ns_uri);

    if (extension && restriction)
        throw error{ "xs:complexContent contains both xs:extension and xs:restriction" };

    const auto derivation = extension ? extension : restriction;
    if (!derivation)
        throw error{ "Missing xs:extension or xs:restriction in xs:complexContent" };

    const auto base = derivation->attribute("base");
    if (!base)
        throw error{ "Missing required @base on xs:complexContent derivation" };

    //TODO: implement xs:choice and xs:all parsing
    if (derivation->child("choice", ns_uri) || derivation->child("all", ns_uri))
        throw error{ "xs:choice and xs:all are not supported yet :(" };

    const auto sequences = derivation->children("sequence", ns_uri);
    if (sequences.size() > 1)
        throw error{ "XSD derivation contains multiple xs:sequence elements" };

    std::optional<Sequence> sequence;
    if (!sequences.empty())
        sequence = parse_sequence(sequences.front(), context);

    return ComplexParsedType{ ComplexContent {
        .base = context.types.resolve(derivation->resolve_qname(base->view())),
        .derivation = extension ? Derivation::extension : Derivation::restriction,
        .sequence = std::move(sequence),
        .attributes = parse_attributes(*derivation, context)
    } };
}

void XSDSchema::declare_types(SchemaContext& context) const {
    if (!mark_visited(context))
        return;

    for (const auto& imported_schema : imported_schemas)
        imported_schema.declare_types(context);

    const node_view schema{ schema_, *this };

    for (const auto simple_type : schema.children("simpleType", ns_uri)) {
        const auto name = simple_type.attribute("name");
        if (!name)
            continue;

        (void)context.types.declare(declared_name(name->view()));
    }

    for (const auto complex_type : schema.children("complexType", ns_uri)) {
        const auto name = complex_type.attribute("name");
        if (!name)
            continue;

        (void)context.types.declare(declared_name(name->view()));
    }

    for (const auto element : schema.children("element", ns_uri)) {
        const auto name = element.attribute("name");
        if (!name)
            throw error{ "Missing required xs:element/@name on global element" };

        if (element.attribute("ref"))
            throw error{ "Unexpected @ref on global xs:element" };

        (void)context.elements.declare(declared_name(name->view()));
    }
}

void XSDSchema::bind_elements(SchemaContext& context) const {
    if (!mark_visited(context))
        return;

    for (const auto& imported_schema : imported_schemas)
        imported_schema.bind_elements(context);

    const node_view schema{ schema_, *this };

    for (const auto element : schema.children("element", ns_uri)) {
        const auto name = element.attribute("name");
        if (!name)
            throw error{ "Missing required xs:element/@name on global element" };

        const auto id = context.elements.find(declared_name(name->view()));
        if (!id)
            throw error{ "Global xs:element was not declared" };

        context.elements.define(*id, ComplexParsedType::declaration_type(element, true, context.types));
    }

    for (const auto attribute : schema.children("attribute", ns_uri)) {
        const auto name = attribute.attribute("name");

        if (!name)
            throw error{ "Missing required xs:attribute/@name on global attribute" };

        if (attribute.attribute("ref"))
            throw error{ "Unexpected @ref on global xs:attribute" };

        const auto attribute_name = declared_name(name->view());
        const auto type = ComplexParsedType::declaration_type(attribute, false, context.types);

        if (!context.attributes.emplace(attribute_name, type).second) {
            throw error{
                fmt::format("Duplicate XSD attribute: {}:{}", attribute_name.ns_uri(), attribute_name.local_name())
            };
        }
    }
}

void XSDSchema::define_types(SchemaContext& context) const {
    if (!mark_visited(context))
        return;

    for (const auto& imported_schema : imported_schemas)
        imported_schema.define_types(context);

    const node_view schema{ schema_, *this };

    for (const auto simple_type : schema.children("simpleType", ns_uri)) {
        const auto name = simple_type.attribute("name");
        TypeRef id;

        if (name)
            id = context.types.resolve(declared_name(name->view()));
        else
            id = context.types.add_anonymous();

        context.types.define(id, SimpleParsedType::from_node(simple_type, context.types));
    }

    for (const auto complex_type : schema.children("complexType", ns_uri)) {
        const auto name = complex_type.attribute("name");
        TypeRef id;

        if (name)
            id = context.types.resolve(declared_name(name->view()));
        else
            id = context.types.add_anonymous();

        context.types.define(id, ComplexParsedType::from_node(complex_type, context));
    }

    for (const auto element : schema.children("element", ns_uri)) {
        const auto name = element.attribute("name");
        if (!name)
            throw error{ "Missing required xs:element/@name on global element" };

        const auto id = context.elements.resolve(declared_name(name->view()));
        ComplexParsedType::define_inline_type(element, id, context);
    }

    for (const auto attribute : schema.children("attribute", ns_uri)) {
        const auto name = attribute.attribute("name");
        if (!name)
            throw error{ "Missing required xs:attribute/@name on global attribute" };

        const auto id = context.attributes.at(declared_name(name->view()));
        ComplexParsedType::define_inline_type(attribute, id, context);
    }
}

} // namespace soapp::xsd
