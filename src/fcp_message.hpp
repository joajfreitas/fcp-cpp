#ifndef __FCP_MESSAGE_H__
#define __FCP_MESSAGE_H__

#include <pybind11/pybind11.h>

#include "candata.h"
#include "fcp_signal.hpp"

namespace py = pybind11;

class FcpMessage {
public:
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
};

#endif
