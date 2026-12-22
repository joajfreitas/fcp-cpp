#ifndef __FCP_METHOD_H__
#define __FCP_METHOD_H__

#include "fcp_argument.hpp"
#include "python_wrapper.h"

class FcpMethod {
public:
    FcpMethod() = default;
    ~FcpMethod();               // frees the objects owned by this class
    void clear();
    FcpMethod(const FcpMethod&) = delete;
    FcpMethod& operator=(const FcpMethod&) = delete;

    int id;
    std::string name;
    std::optional<std::string> name_input;
    FcpArgument* input = nullptr;
    std::string name_output;
    FcpArgument* output = nullptr;

    void decompile(const py::object &data, const py::object &fcp, const py::object &encoder);
};

#endif
