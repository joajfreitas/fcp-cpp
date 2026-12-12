#ifndef __FCP_SERVICE_H__
#define __FCP_SERVICE_H__

#include "fcp_method.hpp"
#include <stdlib.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl_bind.h>

namespace py = pybind11;

class FcpService {
public:
    int id;
    std::string name;
    std::map<std::string, FcpMethod*> methods;
    std::map<int, FcpMethod*> methods_by_id;

    void decompile(const py::object &data, const py::object &fcp, const py::object &encoder);


};

#endif
