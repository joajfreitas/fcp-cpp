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