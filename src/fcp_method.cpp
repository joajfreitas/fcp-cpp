#include "fcp_method.hpp"

using namespace py::literals;

namespace {
    std::optional<std::string> get_input(const py::object& data) {
        py::object input = data.attr("input");
        if (input.is_none()) return std::nullopt;
        return py::cast<std::string>(input);
    }

    std::optional<py::object> get_impl(const py::object& struct_, const py::object& enum_, const py::object& fcp) {
        if (!struct_.attr("is_nothing")().cast<bool>()) {
            py::list impl_list = fcp.attr("get_matching_impl")(struct_.attr("unwrap")(), "default");
            return py::cast<py::object>(impl_list[0]);
        } else if (!enum_.attr("is_nothing")().cast<bool>()) {
            auto enum_name = py::cast<std::string>(enum_.attr("unwrap")().attr("name"));
            auto enum_meta = py::cast<py::object>(enum_.attr("unwrap")().attr("meta"));

            auto impl_module = py::module_::import("fcp.specs.impl");
            py::object impl = impl_module.attr("Impl")(
                "name"_a = enum_name,
                "protocol"_a = "default",
                "type"_a = enum_name,
                "fields"_a = py::dict(),
                "signals"_a = py::list(),
                "meta"_a = enum_meta);
            return impl;
        }

        return std::nullopt;
    }
}

void FcpMethod::decompile(const py::object& data, const py::object& fcp, const py::object& encoder)
{
    this->name = py::cast<std::string>(data.attr("name"));
    this->id = py::cast<int>(data.attr("id"));
    this->name_input = get_input(data);
    this->name_output = py::cast<std::string>(data.attr("output"));

    auto target = py::object();

    if (this->name_input.has_value()) {
        py::object struct_ = fcp.attr("get_struct")(this->name_input.value());
        py::object enum_ = fcp.attr("get_enum")(this->name_input.value());
        auto impl = get_impl(struct_, enum_, fcp);
        if (impl.has_value()) {
            target = impl.value();
        }
    }

    auto* arg_input = new FcpArgument;
    arg_input->decompile(target, encoder);
    this->input = arg_input;

    py::object struct_ = fcp.attr("get_struct")(this->name_output);
    py::object enum_ = fcp.attr("get_enum")(this->name_output);
    auto impl = get_impl(struct_, enum_, fcp);
    auto* arg_output = new FcpArgument;
    arg_output->decompile(impl.value(), encoder);
    this->output = arg_output;
}

FcpMethod::~FcpMethod() { clear(); }

void FcpMethod::clear()
{
    delete input;
    delete output;
    input = nullptr;
    output = nullptr;
}
