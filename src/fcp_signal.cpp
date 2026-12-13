#include "fcp_signal.hpp"

namespace {
    template <typename T>
    T get_or(const py::object& obj, const char* key, T fallback)
    {
        if (!py::hasattr(obj, key)) return fallback;
        py::object v = obj.attr(key);
        return v.is_none() ? fallback : v.cast<T>();
    }
}

void FcpSignal::set_length(const uint16_t length)
{
    this->signal.length = length;
}

void FcpSignal::set_offset(const double offset)
{
    this->signal.offset = offset;
}

void FcpSignal::set_scale(const double scale)
{
    this->signal.scale = scale;
}

void FcpSignal::set_start(const uint16_t start)
{
    this->signal.start = start;
}

void FcpSignal::set_type(const fcp_type_t type)
{
    this->signal.type = type;
}

void FcpSignal::set_endianness(const fcp_endianness_t endianness)
{
    this->signal.endianness = endianness;
}

uint16_t FcpSignal::get_start() const {
    return this->signal.start;
}

fcp_endianness_t FcpSignal::get_endianness() const {
    return this->signal.endianness;
}

uint16_t FcpSignal::get_length() const{
    return this->signal.length;
}

double FcpSignal::get_offset() const{
    return this->signal.offset;
}

double FcpSignal::get_scale() const{
    return this->signal.scale;
}

fcp_type_t FcpSignal::get_type() const{
    return this->signal.type;
}

void FcpSignal::decompile(const py::object& data)
{
    this->signal.endianness = getEndianness(get_or<std::string>(data, "endianness", "little"));
    this->mux = get_or<std::string>(data, "mux_signal", "");
    this->mux_count = get_or<unsigned>(data, "mux_count", 0u);
    this->unit = get_or<std::string>(data, "unit", "");
    this->comment = get_or<std::string>(data, "comment", "");
    this->signal.length = py::cast<uint16_t>(data.attr("bitlength"));
    this->signal.offset = get_or<double>(data, "offset", 0.0);
    this->signal.scale = get_or<double>(data, "scale", 1.0);
    this->signal.start = py::cast<uint16_t>(data.attr("bitstart"));
    this->signal.type = this->getType(py::cast<std::string>(data.attr("type").attr("type")));
    if (this->signal.type == FCP_ENUM) {
        py::object extended = data.attr("extended_data");
        if (py::isinstance<py::dict>(extended)
            && get_or<bool>(py::cast<py::dict>(extended), "signed", false))
            this->signal.type = FCP_ENUM_SIGNED;
    }
    this->name = py::cast<std::string>(data.attr("name"));
}

double FcpSignal::decode_signal(const CanData& msg) const {
    return fcp_decode_signal_double(msg, this->signal);
}

uint64_t FcpSignal::encode_signal(const double sig) const {
    return fcp_encode_signal_double(sig, this->signal);
}

fcp_type_t FcpSignal::getType(const std::string& type) const{
    for (auto const& [key, val] : StringFcpTypeMap) {
        if (val == type) {
            return key;
        }
    }
    return FCP_UNSIGNED;
}

fcp_endianness_t FcpSignal::getEndianness(const std::string& byte_order) const {
    for (auto const& [key, val] : StringFcpEndiannessMap) {
        if (val == byte_order) {
            return key;
        }
    }
    return FCP_LITTLE;
}
