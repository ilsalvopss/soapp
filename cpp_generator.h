//
// Created by Salvo Passaro on 08/10/26.
//
#ifndef SOAPP_CPP_GENERATOR_H
#define SOAPP_CPP_GENERATOR_H

#include "cpp_names.h"

#include <fmt/format.h>

#include <iosfwd>
#include <ostream>
#include <string_view>
#include <utility>

namespace soapp::wsdl {
struct CompilationContext;
}

namespace soapp::cpp {

// Writes lines with indentation scoped to the lifetime of an Indent object.
class CodeWriter {
public:
    explicit CodeWriter(std::ostream& out) noexcept : out_{out} {}

    class Indent {
        CodeWriter& writer_;

        friend class CodeWriter;
        explicit Indent(CodeWriter& writer) noexcept : writer_{writer} { ++writer_.depth_; }

    public:
        Indent(const Indent&) = delete;
        Indent& operator=(const Indent&) = delete;
        ~Indent() { --writer_.depth_; }
    };

    void line(const std::string_view text = {}) const {
        if (!text.empty()) {
            for (std::size_t level = 0; level < depth_; ++level)
                out_ << "    ";
            out_ << text;
        }
        out_ << '\n';
    }

    template<typename... Args>
    requires (sizeof...(Args) > 0)
    void line(fmt::format_string<Args...> format, Args&&... args) const {
        line(fmt::format(format, std::forward<Args>(args)...));
    }

    [[nodiscard]] Indent indented() noexcept { return Indent{*this}; }

private:
    std::ostream& out_;
    std::size_t depth_ = 0;
};

// Emit schema types, messages, and port-type classes into a complete C++ header.
void write_header(const wsdl::CompilationContext& context, const Names& names, std::ostream& out);

} // namespace soapp::cpp

#endif //SOAPP_CPP_GENERATOR_H
