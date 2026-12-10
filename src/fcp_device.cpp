#include "fcp_device.hpp"
#include "fcp_protocol.hpp"
#include "fcp_method.hpp"
#include "fcp_message.hpp"
#include <ranges>
#include <stdbool.h>
#include <iostream>

void FcpDevice::decompile(const py::object& data, const py::object& fcp)
{
    py::module encoding = py::module_::import("fcp.encoding");
    py::object pec = encoding.attr("PackedEncoderContext")(py::bool_(true), py::bool_(true));
    py::object encoder = encoding.attr("make_encoder")("packed", fcp, pec);

    this->name = py::cast<std::string>(data.attr("name"));

    auto device_fields = py::cast<py::dict>(data.attr("fields"));
    auto protocols = py::cast<py::dict>(device_fields["protocols"]);

    for (const auto& [protocol, values]: protocols) {
        auto* fcp_protocol = new FcpProtocol;

        auto protocol_name = py::cast<std::string>(protocol);
        auto data = py::reinterpret_borrow<py::object>(values);

        fcp_protocol->decompile(data, encoder, protocol_name, fcp);
        this->protocols[protocol_name] = fcp_protocol;
    }
}

FcpMethod* FcpDevice::get_method(int service_id, int method_id)
{
    for (const auto items: this->protocols | std::views::values) {
        auto service = items->find_service(service_id);
        if (service == nullptr) continue;
        auto method = service->methods[method_id];
        return method;
    }

    return nullptr;
}

std::string FcpDevice::get_method_name(int service_id, int method_id)
{
    for (const auto items: this->protocols | std::views::values) {
        auto service = items->find_service(service_id);
        if (service == nullptr) continue;
        auto method = service->methods[method_id];
        return method->name;
    }

    return "";
}

FcpMessage* FcpDevice::get_message(int messageIdentifier)
{
    for (const auto items: this->protocols | std::views::values) {
        auto message = items->find_message(messageIdentifier);
        if (message == nullptr) continue;
        return message;
    }

    return nullptr;
}

std::string FcpDevice::get_message_name(int messageIdentifier)
{
    for (const auto items: this->protocols | std::views::values) {
        auto message = items->find_message(messageIdentifier);
        if (message == nullptr) continue;
        return message->name;
    }

    return "";
}
