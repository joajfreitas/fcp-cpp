#ifndef __FCP_PROTOCOL_H__
#define __FCP_PROTOCOL_H__
 
#include <map>
#include <optional>
#include <string>
#include "python_wrapper.h"
#include <vector>
 
#include "fcp_message.hpp"
#include "fcp_service.hpp"
 
// Everything a device has *inside one protocol block* (can, can2b, ...).
// The same impl / service name can appear in several FcpProtocol objects
// without colliding, because each one owns its own maps.
struct FcpRpc {
    uint32_t request_id  = 0;
    uint32_t response_id = 0;
};

class FcpProtocol {
public:
    FcpProtocol() = default;
    ~FcpProtocol();               // frees the objects owned by this class
    void clear();
    FcpProtocol(const FcpProtocol&) = delete;
    FcpProtocol& operator=(const FcpProtocol&) = delete;

    std::string name;                               // "can", "can2b", ...
    std::map<std::string, FcpMessage*> msgs;        // impl name -> message
    std::map<int, FcpMessage*> msgs_by_id;          // impl id   -> message
    std::optional<FcpRpc> rpc;
    bool rpc_present = false;
    std::map<std::string, FcpService*> services;     // service name -> service
    std::map<int, FcpService*> services_by_id;

    void decompile(const py::dict& data, const py::object& encoder, const std::string &protocol,
        const py::object& fcp);

    FcpMessage* find_message(const std::string& n);
    FcpMessage* find_message(int id);
    FcpService* find_service(const std::string& n);
    FcpService* find_service(int id);

    std::map<int, FcpMessage *> get_msgs();
};
 
#endif
 