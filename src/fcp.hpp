#ifndef __FCP_H__
#define __FCP_H__

#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <stdlib.h>
#include <string.h>

#include "fcp_device.hpp"
#include "fcp_enum.hpp"
#include "fcp_message.hpp"
#include "python_wrapper.h"

using SignalMap = std::map<std::string, double>;
using DecodedMsg = std::pair<std::string, SignalMap>;

#include "candata.h"

typedef enum _fcp_direction {
    FCP_REQUEST,
    FCP_RESPONSE,
} fcp_direction;

class Fcp {
public:
    Fcp() = default;
    ~Fcp();               // frees the objects owned by this class
    void clear();
    Fcp(const Fcp&) = delete;
    Fcp& operator=(const Fcp&) = delete;

    std::map<std::string, FcpDevice*> devices;
    std::map<std::string, FcpEnum*> enums;

    void decompile(const std::string &filename);

    DecodedMsg decode_msg(CanData);
    std::optional<CanData> encode_msg(const std::string &dev_name, const std::string &msg_name, const SignalMap &signals, bool is_extended);

    DecodedMsg decode_cmd(CanData);
    std::optional<CanData> encode_cmd(std::string dev_name, std::string service_name,
                                      std::string method_name, fcp_direction direction, SignalMap data, bool is_extended);

    std::string get_dev_name(uint32_t sid);
    std::string get_msg_name(uint32_t sid);

    std::map<int, FcpMessage*> get_msgs(void);

    std::pair<std::string, FcpSignal*> get_signal(const std::string& name);
    FcpDevice* get_device(int sid);
    FcpDevice* get_global();

    FcpMessage* get_msg(uint32_t sid);
private:
    std::map<int, FcpMessage*> msgs;
    std::map<int, FcpMessage*> global_msgs;
    std::map<int, std::string> dev_names;
};

#endif
