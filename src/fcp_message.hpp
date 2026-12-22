#ifndef __FCP_MESSAGE_H__
#define __FCP_MESSAGE_H__

#include "candata.h"
#include "fcp_signal.hpp"
#include "python_wrapper.h"

class FcpMessage {
public:
    FcpMessage() = default;
    ~FcpMessage();               // frees the objects owned by this class
    void clear();
    FcpMessage(const FcpMessage&) = delete;
    FcpMessage& operator=(const FcpMessage&) = delete;

    uint32_t id;
    int dlc;
    int frequency;
    bool muxed = false;
    bool extended_frame = false;
    std::string mux;
    std::string name;
    std::map<std::string, FcpSignal*> signals_list;

    void decompile(const py::object &data, const py::object &encoder);

    std::pair<std::string, std::map<std::string, double>> decode_msg(CanData msg);
    CanData encode_msg(const std::map<std::string, double>& decoded_msg);

    void add_signal(FcpSignal* new_signal);
};

#endif
