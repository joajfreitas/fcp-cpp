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

    void decompile(const py::object& data, const py::object& fcp, const py::object& encoder);

    FcpService *get_service(int service_id);
    FcpService *get_service(const std::string& service_name);
    std::string get_service_name(int service_id);

    FcpMethod *get_method(int service_id, int method_id);
    FcpMethod *get_method(std::string service_name, std::string method_name);
    std::string get_method_name(int service_id, int method_id);

    FcpMessage* get_message(int msg_id);
    FcpMessage* get_message(std::string msg_name);
    std::string get_message_name(int msg_id);

    bool is_extended(std::string name);
    bool is_extended(int id);

    bool has_rpc_id(int id);
    FcpProtocol* get_protocol_rpc(int id);

    bool has_sid(int sid);

    std::map<int, FcpMessage *> get_msgs();
};

#endif
