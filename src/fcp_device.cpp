#include "fcp_device.hpp"
#include "fcp_protocol.hpp"
#include "fcp_method.hpp"
#include "fcp_message.hpp"
#include <ranges>
#include <stdbool.h>
#include <iostream>

void FcpDevice::decompile(const py::object& data, const py::object& fcp, const py::object& encoder)
{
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

FcpMessage* FcpDevice::get_message(int msg_id)
{
    for (const auto items: this->protocols | std::views::values) {
        auto message = items->find_message(msg_id);
        if (message == nullptr) continue;
        return message;
    }

    return nullptr;
}

FcpMessage* FcpDevice::get_message(std::string msg_name)
{
    for (const auto items: this->protocols | std::views::values) {
        auto message = items->find_message(msg_name);
        if (message != nullptr) return message;
    }

    return nullptr;
}

std::string FcpDevice::get_message_name(int msg_id)
{
    FcpMessage* message = get_message(msg_id);
    if (message == nullptr) return "";
    return  message->name;
}

bool FcpDevice::is_extended(std::string name) {
    if (!this->protocols.contains("can2b")) return false;

    auto* protocol = this->protocols["can2b"];
    auto* service = protocol->find_service(name);
    if (service != nullptr) return true;
    auto* msg = protocol->find_message(name);
    if (msg != nullptr) return true;

    return false;
}

bool FcpDevice::is_extended(int id) {
    if (!this->protocols.contains("can2b")) return false;

    auto* protocol = this->protocols["can2b"];
    auto* service = protocol->find_service(id);
    if (service != nullptr) return true;
    auto* msg = protocol->find_message(id);
    if (msg != nullptr) return true;

    return false;
}

bool FcpDevice::has_rpc_id(int id) {
    for (const auto& items: this->protocols | std::views::values) {
        if (!items->rpc.has_value()) continue;
        if (items->rpc.value().request_id == id || items->rpc.value().response_id == id) return true;
    }

    return false;
}

FcpProtocol* FcpDevice::get_protocol_rpc(int id) {
    for (const auto& items: this->protocols | std::views::values) {
        if (!items->rpc.has_value()) continue;
        if (items->rpc.value().request_id == id || items->rpc.value().response_id == id) return items;
    }

    return nullptr;
}

bool FcpDevice::has_sid(int sid) {
    for (const auto& items: this->protocols | std::views::values) {
        if (items->msgs_by_id.contains(sid)) return true;
    }

    return has_rpc_id(sid);
}

std::map<int, FcpMessage*> FcpDevice::get_msgs() {
    std::map<int, FcpMessage*> msgs;
    for (const auto items: this->protocols | std::views::values) {
        auto msgs_ = items->get_msgs();
        msgs.insert(msgs_.begin(), msgs_.end());
    }

    return msgs;
}

FcpDevice::~FcpDevice() { clear(); }

void FcpDevice::clear()
{
    for (auto& [key, item] : protocols) delete item;
    protocols.clear();
}
