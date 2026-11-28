//
// Created by Salvo Passaro on 18/10/26.
//

#ifndef SOAPP_SOAP_H
#define SOAPP_SOAP_H

#include "xml.h"

#include <iostream>
#include <string>
#include <string_view>
#include <utility>

namespace soapp::soap {

class error : public std::runtime_error {
public:
    explicit error(const std::string& msg) : std::runtime_error(msg) {}
};

class Envelope : protected xml::document {
    static constexpr std::string_view ns_uri = "http://schemas.xmlsoap.org/soap/envelope/";

public:
    explicit Envelope(xml::document&& doc) : document{ std::move(doc) } {
        const auto root = document::root();

        if (!root || root->name() != "Envelope" || root->ns_uri() != ns_uri)
            throw error{"Root node is not Envelope"};
    }

    [[nodiscard]] xml::node_view get_body() const {
        const auto root = document::root();
        if (!root)
            throw error{"Envelope has no root node"};

        const auto body = root->child("Body", ns_uri);
        if (!body)
            throw error{"Envelope has no Body element"};

        return *body;
    }
};

// Runtime shared by generated SOAP clients.
template<typename Transport>
class endpoint {
public:
    explicit endpoint(std::string url) : url_{std::move(url)} {}

    [[nodiscard]] std::string_view get_url() const noexcept { return url_; }
    void set_url(std::string url) { url_ = std::move(url); }

protected:
    // TODO: serialize the request, exchange SOAP envelopes, handle faults, and deserialize the response.
    template<typename Response, typename Request>
    Response invoke(const Request&) {
        std::cout << "Invoking SOAP operation with request message" << std::endl;

        // Note for future me: here let's always prefer () to {}
        //                     because Response might be `void`
        return Response();
    }

    // Operations with an empty input message have no request argument.
    template<typename Response>
    Response invoke() {
        std::cout << "Invoking SOAP operation with no request message" << std::endl;

        // Note for future me: here let's always prefer () to {}
        //                     because Response might be `void`
        return Response();
    }

private:
    std::string url_;
};

} // namespace soapp::soap

#endif // SOAPP_SOAP_H
