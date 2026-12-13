#ifndef __FCP_SERVICE_H__
#define __FCP_SERVICE_H__

#include "fcp_method.hpp"
#include <stdlib.h>
#include "python_wrapper.h"

class FcpService {
public:
    int id;
    std::string name;
    std::map<std::string, FcpMethod*> methods;
    std::map<int, FcpMethod*> methods_by_id;

    void decompile(const py::object &data, const py::object &fcp, const py::object &encoder);


};

#endif
