#ifndef __FCP_METHOD_H__
#define __FCP_METHOD_H__

#include <pybind11/pybind11.h>

#include "fcp_argument.hpp"

namespace py = pybind11;

class FcpMethod {
public:
    int id;
    std::string name;
    std::optional<std::string> name_input;
    std::optional<FcpArgument> input;
    std::string name_output;
    FcpArgument output;
    void decompile(const py::object &data, const py::object &fcp, const py::object &encoder);
};

#endif
