#ifndef __FCP_ARGUMENT_H__
#define __FCP_ARGUMENT_H__

#include <map>
#include "fcp_signal.hpp"
#include "python_wrapper.h"

class FcpArgument {
public:
    FcpArgument() = default;
    ~FcpArgument();               // frees the objects owned by this class
    void clear();
    FcpArgument(const FcpArgument&) = delete;
    FcpArgument& operator=(const FcpArgument&) = delete;

    std::string name;
    int dlc;
    std::map<std::string, FcpSignal*> signals_list;

    void decompile(const py::object &data, const py::object &encoder);

    std::map<std::string, double> decode_cmd(const CanData& msg);
    CanData encode_cmd(const std::map<std::string, double>& data, uint32_t sid, bool extended);
private:
    void set_command_ids();
    FcpSignal* set_service_id();
    FcpSignal* set_method_id();

    py::list get_fields(const py::object& data);
    py::list get_signals(const py::object& data, const py::object& encoder);
    int get_dlc(const py::list& d);
};

#endif
