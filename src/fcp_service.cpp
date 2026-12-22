#include <set>
#include "fcp_service.hpp"

void FcpService::decompile(const py::object &data, const py::object &fcp, const py::object &encoder) {
    this->name = py::cast<std::string>(data.attr("name"));
    this->id = py::cast<int>(data.attr("id"));

    auto methods_ = py::cast<py::list>(data.attr("methods"));
    for (const auto& method_ : methods_) {
        auto* fcp_method = new FcpMethod;
        auto method = py::reinterpret_borrow<py::object>(method_);
        auto method_id = py::cast<int>(method.attr("id"));

        fcp_method->decompile(method, fcp, encoder);
        this->methods[fcp_method->name] = fcp_method;
        this->methods_by_id[method_id] = fcp_method;
    }
}

FcpService::~FcpService() { clear(); }

void FcpService::clear()
{
    // methods and methods_by_id share the same objects: delete each one only once
    std::set<FcpMethod*> methods_owned;
    for (auto& [key, item] : methods) methods_owned.insert(item);
    for (auto& [key, item] : methods_by_id) methods_owned.insert(item);
    for (auto* item : methods_owned) delete item;
    methods.clear();
    methods_by_id.clear();
}
