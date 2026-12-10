#ifndef __FCP_SIGNAL_H__
#define __FCP_SIGNAL_H__

#include <map>
#include <stdint.h>
#include <stdlib.h>
#include <string>
#include <pybind11/pybind11.h>

namespace py = pybind11;

#include "candata.h"

#include "signal_parser.hpp"

class FcpSignal {
public:
    void decompile(const py::object& data);
    double decode_signal(const CanData& msg) const;
    uint64_t encode_signal(double sig) const;
    fcp_type_t getType(const std::string& type) const;
    fcp_endianness_t getEndianness(const std::string& byte_order) const;
    fcp_signal_t get_signal() const { return this->signal; };

    uint16_t get_start() const;
    uint16_t get_length() const;
    double get_scale() const;
    double get_offset() const;
    fcp_type_t get_type() const;
    fcp_endianness_t get_endianness() const;

    void set_length(uint16_t length);
    void set_start(uint16_t start);
    void set_scale(double scale);
    void set_offset(double offset);
    void set_type(fcp_type_t type);
    void set_endianness(fcp_endianness_t endianness);

    std::string mux;
    unsigned mux_count;
    std::string unit;
    std::string comment;
    std::string name;

    std::map<fcp_type_t, std::string> StringFcpTypeMap = {
        { FCP_SIGNED, "signed" },
        { FCP_UNSIGNED, "unsigned" },
        { FCP_FLOAT, "float" },
        { FCP_DOUBLE, "double" },
        { FCP_ENUM, "Enum" },
    };

    std::map<fcp_endianness_t, std::string> StringFcpEndiannessMap = {
        { FCP_BIG, "big" },
        { FCP_LITTLE, "little" }
    };

private:
    fcp_signal_t signal;
};

#endif
