#include <set>
#include "fcp_protocol.hpp"

namespace {
    template <typename T>
    T get_or(const py::dict& d, const char* key, T fallback)
    {
        if (!d.contains(key)) return fallback;
        py::object v = d[key];
        return v.is_none() ? fallback : py::cast<T>(v);
    }

    template <typename T>
    T get_or(const py::object& obj, const char* key, T fallback)
    {
        if (!py::hasattr(obj, key)) return fallback;
        py::object v = obj.attr(key);
        return v.is_none() ? fallback : v.cast<T>();
    }

    std::optional<py::object> get_service(const py::object& fcp, std::string service_name) {
        auto services = py::cast<py::list>(fcp.attr("services"));

        for (const auto& handle : services) {
            auto service = py::reinterpret_borrow<py::object>(handle);
            auto name = py::cast<std::string>(service.attr("name"));

            if (name == service_name) return service;
        }
        return std::nullopt;
    }
}

void FcpProtocol::decompile(const py::dict &data, const py::object &encoder, const std::string &protocol,
    const py::object& fcp) {
    this->name = protocol;

    auto impls = get_or<py::list>(data, "impls", py::list());

    if (!impls.empty()) {
        for (const auto& impl : impls) {
            auto* fcp_msg = new FcpMessage;

            auto impl_dict = py::reinterpret_borrow<py::dict>(impl);

            auto struct_name = py::cast<std::string>(impl_dict["type"]);
            py::object struct_ = fcp.attr("get_struct")(struct_name);
            py::object struct_impl = struct_.attr("unwrap")();

            py::list impl_list = fcp.attr("get_matching_impl")(struct_impl, protocol);
            auto impl_obj = py::cast<py::object>(impl_list[0]);
            auto impl_fields = py::cast<py::dict>(impl_obj.attr("fields"));

            auto id = get_or<int>(impl_fields, "id", 0);
            auto name = get_or<std::string>(impl_obj, "name", "");

            fcp_msg->decompile(impl_obj, encoder);
            this->msgs[name] = fcp_msg;
            this->msgs_by_id[id] = fcp_msg;
        }
    }

    auto rpc = get_or<py::dict>(data, "rpc", py::dict());

    this->rpc = std::nullopt;
    if (!rpc.empty()) {
        FcpRpc rpcs_ids;
        rpcs_ids.request_id = py::cast<int>(rpc["request_id"]);
        rpcs_ids.response_id = py::cast<int>(rpc["response_id"]);
        this->rpc = rpcs_ids;

        this->rpc_present = true;
    }

    auto extra_fields = get_or<py::dict>(data, "fields", py::dict());
    auto services = get_or<py::list>(extra_fields, "services", py::list({}));

    if (!services.empty() && this->rpc_present) {
        for (const auto& handler : services) {
            auto* fcp_service = new FcpService;

            auto service_name = py::cast<std::string>(handler);

            auto service = get_service(fcp ,service_name);
            if (service == std::nullopt) continue;
            fcp_service->decompile(service.value(), fcp, encoder);

            this->services[service_name] = fcp_service;
            this->services_by_id[fcp_service->id] = fcp_service;
        }
    }
}

FcpMessage* FcpProtocol::find_message(const std::string& n) {
    auto it = msgs.find(n);
    return it == msgs.end() ? nullptr : it->second;
}

FcpMessage* FcpProtocol::find_message(int id) {
    auto it = msgs_by_id.find(id);
    return it == msgs_by_id.end() ? nullptr : it->second;
}

FcpService* FcpProtocol::find_service(const std::string& n) {
    auto it = services.find(n);
    return it == services.end() ? nullptr : it->second;
}

FcpService* FcpProtocol::find_service(int id) {
    auto it = services_by_id.find(id);
    return it == services_by_id.end() ? nullptr : it->second;
}

std::map<int, FcpMessage*> FcpProtocol::get_msgs() {
    return this->msgs_by_id;
}

FcpProtocol::~FcpProtocol() { clear(); }

void FcpProtocol::clear()
{
    // msgs and msgs_by_id share the same objects: delete each one only once
    std::set<FcpMessage*> msgs_owned;
    for (auto& [key, item] : msgs) msgs_owned.insert(item);
    for (auto& [key, item] : msgs_by_id) msgs_owned.insert(item);
    for (auto* item : msgs_owned) delete item;
    msgs.clear();
    msgs_by_id.clear();
    // services and services_by_id share the same objects: delete each one only once
    std::set<FcpService*> services_owned;
    for (auto& [key, item] : services) services_owned.insert(item);
    for (auto& [key, item] : services_by_id) services_owned.insert(item);
    for (auto* item : services_owned) delete item;
    services.clear();
    services_by_id.clear();
    rpc.reset();
    rpc_present = false;
}
