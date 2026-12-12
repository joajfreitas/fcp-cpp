#include <pybind11/embed.h>
#include <pybind11/stl.h>
#include <iostream>
#include <map>
#include <string>

#include "fcp_device.hpp"

namespace py = pybind11;

static constexpr const char* FCP_PATH =
    "/home/tigas/software/suspot_test/test.fcp";

int main()
{
    py::scoped_interpreter guard {};

    try {
        // ---- same as FcpExtractor::extract_data ----
        py::module_ parser = py::module_::import("fcp.parser");
        py::module_ logger = py::module_::import("fcp.error");
        py::object fcp_logger = logger.attr("Logger")(py::dict());
        py::object fcp_ast = parser.attr("get_fcp")(FCP_PATH, fcp_logger);

        py::object fcp = fcp_ast.attr("unwrap")();
        py::list devices = fcp.attr("get")("device").attr("unwrap")();

        std::map<std::string, FcpDevice*> fcp_devices;

        for (const auto& el : devices) {
            auto* fcp_device = new FcpDevice;
            auto device = py::reinterpret_borrow<py::object>(el);
            fcp_device->decompile(device, fcp);
            fcp_devices[fcp_device->name] = fcp_device;
        }

        int done = 0;   // breakpoint here: p msgs / p msgs_by_id
        (void)done;

    } catch (const py::error_already_set& e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
    return 0;
}