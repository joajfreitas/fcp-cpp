#ifndef __FCP_METHOD_H__
#define __FCP_METHOD_H__

#include "fcp_argument.hpp"
#include "python_wrapper.h"

class FcpMethod {
public:
    int id;
    std::string name;
    std::optional<std::string> name_input;
    FcpArgument* input;
    std::string name_output;
    FcpArgument* output;

    void decompile(const py::object &data, const py::object &fcp, const py::object &encoder);
};

#endif
