#ifndef __FCP_DEVICE_H__
#define __FCP_DEVICE_H__

#include <stdlib.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl_bind.h>

#include "fcp_protocol.hpp"
#include "fcp_message.hpp"

namespace py = pybind11;

class FcpDevice {
public:
    std::string name;
    std::map<std::string, FcpProtocol*> protocols;

    void decompile(const py::object& data, const py::object& fcp);

    FcpMethod *get_method(int service_id, int method_id);
    std::string get_method_name(int service_id, int method_id);

    FcpMessage* get_message(int messageIdentifier);
    std::string get_message_name(int messageIdentifier);
};

#endif
