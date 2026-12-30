// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_cpp.h"
#include <iostream>

int main()
{
    namespace sp = spore::cpp;

    sp::Request request;
    request.set_command("example.echo");
    request.set_handle("demo");
    request.add_arg("text", "hello from C++");
    const auto request_wire = request.serialize();
    std::cout << "Request: " << request_wire;

    auto incoming = sp::Request::from_raw(request_wire);
    auto response = sp::Response::from_request(incoming);
    response.add_arg("text", incoming.view().arg("text"));
    const auto wire = response.serialize();
    std::cout << "Response: " << wire;

    auto reply = sp::Response::from_raw(wire);
    if (reply.view().handle() != "demo" || reply.view().arg("text") != "hello from C++")
    {
        std::cerr << "Response did not preserve the request handle and text\n";
        return 1;
    }
}
