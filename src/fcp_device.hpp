#ifndef __FCP_DEVICE_H__
#define __FCP_DEVICE_H__

#include <stdlib.h>

#include "fcp_protocol.hpp"
#include "fcp_message.hpp"
#include "python_wrapper.h"

class FcpDevice {
public:
    FcpDevice() = default;
    ~FcpDevice();               // frees the objects owned by this class
    void clear();
    FcpDevice(const FcpDevice&) = delete;
    FcpDevice& operator=(const FcpDevice&) = delete;

    std::string name;
    std::map<std::string, FcpProtocol*> protocols;

    void decompile(const py::object& data, const py::object& fcp, const py::object& encoder);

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
