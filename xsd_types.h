//
// Created by Salvo Passaro on 15/09/26.
//

#ifndef SOAPP_XSD_TYPES_H
#define SOAPP_XSD_TYPES_H

#include "type_ids.h"
#include "xml.h"

#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace soapp::wsdl {
class TypeTable;
}

namespace soapp::xsd {

// https://www.w3.org/TR/xmlschema-1/
// https://www.w3.org/TR/xmlschema-2/

static inline constexpr std::string_view ns_uri = "http://www.w3.org/2001/XMLSchema";

class error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class XSDSchema;
class ElementTable;
using AttributeTable = std::unordered_map<xml::qname, TypeRef, xml::qname::hash>;

struct SchemaContext {
    wsdl::TypeTable& types;
    ElementTable& elements;
    AttributeTable& attributes;

    std::unordered_set<size_t> visited_documents;
};

// This is a wrapper around an XML node that is known to be part of an XSD schema.
// As such it provides fast access to the schema()
// Borrowed view: both the schema and its XML document must outlive this node.
class node_view : public xml::node_view {
    const XSDSchema* schema_;

public:
    node_view(const xml::node_view& node, const XSDSchema& schema) noexcept :
        xml::node_view{node}, schema_{&schema} {}

    [[nodiscard]] const XSDSchema& schema() const noexcept { return *schema_; }

    // Resolve a QName, applying this schema's namespace adoption when needed.
    [[nodiscard]] xml::qname resolve_qname(std::string_view value) const;

    [[nodiscard]] std::vector<node_view> children() const;
    [[nodiscard]] std::vector<node_view> children(std::string_view local_name, std::string_view namespace_uri) const;
    [[nodiscard]] std::optional<node_view> child(std::string_view local_name, std::string_view ns_uri) const noexcept;

    [[nodiscard]] xml::qname local_element_name(std::string_view name) const;
    [[nodiscard]] xml::qname local_attribute_name(std::string_view name) const;
};

// Parsed simple-type definition, with dependencies represented by TypeRef(s)
// https://www.w3.org/TR/xmlschema-1/#Simple_Type_Definitions
class SimpleParsedType {
public:
    struct Restriction {
        TypeRef base;
    };

    struct List {
        TypeRef item_type;
    };

    struct Union {
        std::vector<TypeRef> member_types;
    };

    using Definition = std::variant<Restriction, List, Union>;

private:
    Definition definition_;

    explicit SimpleParsedType(Definition definition);

public:
    [[nodiscard]] static SimpleParsedType from_node(const node_view& simple_type, wsdl::TypeTable& type_table);

    static SimpleParsedType parse_restriction(const node_view& restriction, wsdl::TypeTable& type_table);

    static SimpleParsedType parse_list(const node_view& list, wsdl::TypeTable& type_table);

    static SimpleParsedType parse_union(const node_view& union_, wsdl::TypeTable& type_table);

    [[nodiscard]] const Definition& definition() const noexcept;

    // given a type table, return the set of types on which this type depends
    [[nodiscard]] std::vector<TypeRef> dependencies(const wsdl::TypeTable& type_table) const;

    [[nodiscard]] std::string print() const;
};

// https://www.w3.org/TR/xmlschema-1/#Complex_Type_Definitions
class ComplexParsedType {
public:
    friend class XSDSchema;

    enum class Derivation {
        none,
        extension,
        restriction
    };

    struct Occurs {
        std::size_t min = 1;
        std::optional<std::size_t> max = 1; // nullopt means unbounded
    };

    struct Element {
        xml::qname name;
        TypeRef type{};
        Occurs occurs;
    };

    struct Attribute {
        xml::qname name;
        TypeRef type{};
        bool required = false;
        bool prohibited = false;
    };

    struct Sequence {
        std::vector<Element> elements;
    };

    struct DirectContent {
        std::optional<Sequence> sequence;
        std::vector<Attribute> attributes;
    };

    // Simple-valued content derived from a base type, with attribute declarations.
    struct SimpleContent {
        TypeRef base;
        Derivation derivation;
        std::vector<Attribute> attributes;
    };

    // Complex content derived from a base type, with element and attribute declarations.
    struct ComplexContent {
        TypeRef base;
        Derivation derivation;
        std::optional<Sequence> sequence;
        std::vector<Attribute> attributes;
    };

    using Definition = std::variant<DirectContent, SimpleContent, ComplexContent>;

    // Borrowed structural view: the type's definition must outlive its spans.
    struct ContentView {
        std::optional<TypeRef> base;
        Derivation derivation = Derivation::none;
        std::span<const Element> elements;
        std::span<const Attribute> attributes;
    };

private:
    Definition definition_;

    explicit ComplexParsedType(Definition definition);

public:
    static ComplexParsedType from_node(const node_view& complex_type, SchemaContext& context);

    [[nodiscard]] const Definition& definition() const noexcept;

    [[nodiscard]] ContentView content() const;

    // given a type table, return the set of types on which this type depends
    [[nodiscard]] std::vector<TypeRef> dependencies(const wsdl::TypeTable& type_table) const;

private:
    static Occurs parse_occurs(const xml::node_view& element);

    // Resolves a declaration's type and parses its inline definition, if present.
    static TypeRef parse_declaration_type(
        const node_view& declaration,
        bool allow_complex,
        SchemaContext& context);

    // Resolves a named or default type, or reserves an ID for an inline type.
    static TypeRef declaration_type(const node_view& declaration, bool allow_complex, wsdl::TypeTable& type_table);

    // Defines a declaration's inline type at the supplied type ID, if present.
    static void define_inline_type(const node_view& declaration, TypeRef id, SchemaContext& context);

    static Element parse_element(const node_view& element, SchemaContext& context);

    static Attribute parse_attribute(const node_view& attribute, SchemaContext& context);

    static std::vector<Attribute> parse_attributes(const node_view& container, SchemaContext& context);

    static Sequence parse_sequence(const node_view& sequence, SchemaContext& context);

    static ComplexParsedType parse_direct_content(const node_view& complex_type, SchemaContext& context);

    static ComplexParsedType parse_simple_content(const node_view& simple_content, SchemaContext& context);

    static ComplexParsedType parse_complex_content(const node_view& complex_content, SchemaContext& context);
};

class XSDSchema {
public:
    XSDSchema(const XSDSchema&) = delete;
    XSDSchema& operator=(const XSDSchema&) = delete;

    XSDSchema(XSDSchema&&) noexcept = default;
    XSDSchema& operator=(XSDSchema&&) noexcept = delete;

    explicit XSDSchema(xml::document&& doc, const std::optional<std::string_view>& base_ns = std::nullopt);

    explicit XSDSchema(xml::node_view schema, xml::uri&& base, const std::optional<std::string_view>& base_ns = std::nullopt);

    [[nodiscard]] const std::string& target_namespace() const noexcept { return target_namespace_; }
    [[nodiscard]] bool namespace_adopted() const noexcept { return namespace_adopted_; }
    [[nodiscard]] bool elements_qualified() const noexcept { return elements_qualified_; }
    [[nodiscard]] bool attributes_qualified() const noexcept { return attributes_qualified_; }

    // Declare named types and (named) global elements
    void declare_types(SchemaContext& context) const;

    // Bind global elements and attributes to named types, or reserve IDs for inline types.
    void bind_elements(SchemaContext& context) const;

    void define_types(SchemaContext& context) const;

private:
    using NsInfo = std::pair<std::string, bool>; // namespace URI, namespace adopted?

    XSDSchema(xml::node_view schema, xml::uri&& base, NsInfo ns_info);

    // (Construction helper) Find the effective target namespace and whether it was adopted.
    [[nodiscard]] static NsInfo find_target_namespace(const xml::node_view& schema,
                                                      const std::optional<std::string_view>& base_ns = std::nullopt);

    // Given a local name, return the qualified name in this schema's target namespace.
    [[nodiscard]] xml::qname declared_name(std::string_view name) const;

    // mark this document's base URI as visited in the schema context, returning true if it was not already visited
    [[nodiscard]] bool mark_visited(SchemaContext& context) const;

    // if this backs a document (i.e. no other document embeds this scheme, such as in wsdl's <types>),
    // keep it alive so that the schema node is safely alive
    // there is a recurring argument in my mind if this is actually a sign that
    // schemas should actually inherit from document; however I guess this is a reasonable compromise for now
    std::unique_ptr<xml::document> document_;

    const xml::node_view schema_;                  // the schema node itself, which is the root of this schema
    std::string target_namespace_;           // the target namespace of this schema, if any
    const bool namespace_adopted_;                 // whether the target namespace was adopted from an include
    const bool elements_qualified_ = false;        // whether elements are qualified by default (schema/@elementFormDefault)
    const bool attributes_qualified_ = false;      // whether attrs are qualified by default (schema/@attributeFormDefault)
    xml::uri base_;                          // the base URI of this schema (<import>s somewhat need it)

    std::vector<XSDSchema> imported_schemas; // XSD schemas imported via <import> and <include> elements
};

}

#endif //SOAPP_XSD_TYPES_H
