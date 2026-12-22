#include <fstream>
#include <iostream>

#include <optional>
#include <stdint.h>
#include <stdlib.h>
#include <stdexcept>
#include <ranges>
#include <string>
#include <type_traits>

#include "fcp.hpp"

#include <csignal>

#include "fcp_device.hpp"
#include "fcp_message.hpp"
#include "fcp_argument.hpp"
#include "fcp_enum.hpp"

static std::unique_ptr<py::scoped_interpreter> global_vm;

static void ensure_interpreter() {
    if (global_vm) return;           // we already own it
    if (Py_IsInitialized()) return;  // someone else owns it, just use it
    global_vm = std::make_unique<py::scoped_interpreter>();
}

void Fcp::decompile(const std::string &filename)
{
    ensure_interpreter();

    this->clear(); // free the result of a previous decompile
    this->msgs = {};

    try {
        py::module_ parser = py::module_::import("fcp.parser");
        py::module_ logger = py::module_::import("fcp.error");
        py::object fcp_logger = logger.attr("Logger")(py::dict());
        py::object fcp_ast = parser.attr("get_fcp")(filename, fcp_logger);
        py::object fcp = fcp_ast.attr("unwrap")();

        py::module encoding = py::module_::import("fcp.encoding");
        py::object pec = encoding.attr("PackedEncoderContext")(py::bool_(true), py::bool_(true));
        py::object encoder = encoding.attr("make_encoder")("packed", fcp, pec);

        py::list devices = fcp.attr("get")("device").attr("unwrap")();
        for (const auto& el : devices) {
            auto* fcp_device = new FcpDevice;
            auto device = py::reinterpret_borrow<py::object>(el);
            fcp_device->decompile(device, fcp, encoder);
            this->devices[fcp_device->name] = fcp_device;
            auto msgs_ = fcp_device->get_msgs();
            this->msgs.insert(msgs_.begin(), msgs_.end());
        }

        py::list enums = fcp.attr("enums");
        for (const auto& el : enums) {
            auto* fcp_enum = new FcpEnum;
            auto enum_ = py::reinterpret_borrow<py::object>(el);
            fcp_enum->decompile(enum_);
            this->enums[fcp_enum->name] = fcp_enum;
        }

    } catch (const py::error_already_set& e) {
        // Report the failure to the caller instead of hiding it
        throw std::runtime_error(e.what());
    }
}

DecodedMsg Fcp::decode_msg(CanData msg) {
    uint32_t sid = msg.get_sid();

    auto it = this->msgs.find(sid);
    if (it == this->msgs.end())
        throw std::runtime_error("No message for sid " + std::to_string(sid));

    return it->second->decode_msg(msg);
}
DecodedMsg Fcp::decode_cmd(CanData msg) {
    auto sid = msg.get_sid();
    auto extended = msg.is_extended_frame();

    FcpProtocol* protocol = nullptr;
    fcp_direction direction = FCP_RESPONSE;
    for (auto& device : this->devices | std::views::values) {
        if (!device->has_rpc_id(sid)) continue;
        auto protocol_ = device->protocols.find(extended ? "can2b" : "can");

        if (protocol_ == device->protocols.end()) break;
        protocol = protocol_->second;

        direction = (protocol->rpc.value().request_id == sid) ? FCP_REQUEST : FCP_RESPONSE;
        break;
    }

    if (!protocol)
        throw std::runtime_error("No RPC device for sid " + std::to_string(sid));


    auto service_id = msg.get_data(0);
    auto method_id = msg.get_data(1);

    auto* method = protocol->services_by_id.at(service_id)->methods_by_id.at(method_id);
    auto& arg = (direction == FCP_REQUEST) ? method->input : method->output;

    return std::make_pair(method->name, arg->decode_cmd(msg));
}

std::optional<CanData> Fcp::encode_msg(const std::string& dev_name, const std::string& msg_name,
    const SignalMap& signals, bool is_extended)
{
    auto dev_it = this->devices.find(dev_name);
    if (dev_it == this->devices.end()) return std::nullopt;

    auto& protocols = dev_it->second->protocols;
    auto proto_it = protocols.find(is_extended ? "can2b" : "can");
    if (proto_it == protocols.end()) return std::nullopt;

    auto* msg = proto_it->second->find_message(msg_name);   // already exists, returns nullptr if missing
    if (msg == nullptr) return std::nullopt;

    return msg->encode_msg(signals);
}

std::optional<CanData> Fcp::encode_cmd(std::string dev_name, std::string service_name,
    std::string method_name, fcp_direction direction, SignalMap data, bool is_extended)
{
    if (!this->devices.contains(dev_name)) return std::nullopt;
    auto* device = this->devices.find(dev_name)->second;

    auto pit = device->protocols.find(is_extended ? "can2b" : "can");
    if (pit == device->protocols.end() || pit->second == nullptr) return std::nullopt;
    auto* protocol = pit->second;
    if (!protocol->rpc_present) return std::nullopt;
    auto sid = (direction == FCP_REQUEST) ? protocol->rpc.value().request_id : protocol->rpc.value().response_id;

    auto service = protocol->find_service(service_name);
    if (service == nullptr) return std::nullopt;
    if (!service->methods.contains(method_name)) return std::nullopt;
    auto method = service->methods.at(method_name);

    data["service_id"] = service->id;
    data["method_id"] = method->id;
    auto argument = (direction == FCP_REQUEST) ? method->input : method->output;

    return argument->encode_cmd(data, sid, is_extended);
}

FcpDevice* Fcp::get_device(int sid)
{
    for (auto dev : this->devices | std::views::values) {
        if (dev->has_sid(sid)) return dev;
    }
    return nullptr;
}

FcpDevice *Fcp::get_global()
{
    if (this->devices.contains("global")) return this->devices["global"];
    return nullptr;
}

std::string Fcp::get_dev_name(uint32_t sid)
{
    auto device = get_device(sid);
    if (!device) return "";
    return device->name;
}

std::map<int, FcpMessage*> Fcp::get_msgs(void)
{
    return this->msgs;
}

std::pair<std::string, FcpSignal*> Fcp::get_signal(const std::string& name)
{
    for (auto &device: this->devices | std::views::values) {
        for (auto& protocol: device->protocols | std::views::values) {
            for (auto& msg : protocol->msgs | std::views::values) {
                if (msg->signals_list.contains(name)) return std::make_pair(name, msg->signals_list.at(name));
            }
            for (auto& service : protocol->services | std::views::values) {
                for (auto& method : service->methods | std::views::values) {
                    if (method->input->signals_list.contains(name)) return std::make_pair(name, method->input->signals_list.at(name));
                    if (method->output->signals_list.contains(name)) return std::make_pair(name, method->output->signals_list.at(name));
                }
            }
        }
    }

    return std::make_pair("", nullptr);
}

std::string Fcp::get_msg_name(uint32_t sid)
{
    auto msg = get_msg(sid);
    if (!msg) return "";
    return msg->name;
}

FcpMessage* Fcp::get_msg(uint32_t sid)
{
    if (!this->msgs.contains(static_cast<int>(sid))) return nullptr;
    return this->msgs[static_cast<int>(sid)];
}

Fcp::~Fcp() { clear(); }

void Fcp::clear()
{
    // msgs and global_msgs only point to messages owned by the devices
    msgs.clear();
    global_msgs.clear();
    dev_names.clear();

    for (auto& [name, device] : devices) delete device;
    devices.clear();
    for (auto& [name, fcp_enum] : enums) delete fcp_enum;
    enums.clear();
}
