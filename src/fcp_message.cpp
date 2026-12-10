#include "fcp_message.hpp"
#include <stdlib.h>

#include <iostream>

#include "signal_parser.hpp"

namespace {
    py::list get_fields(const py::object& data) {
        auto result = py::list({});
        for (const auto& el : data) {
            auto signal = py::reinterpret_borrow<py::object>(el);
            if (py::hasattr(signal, "nested_fields")) {
                py::object nested = signal.attr("nested_fields");
                if (!nested.is_none() && py::len(nested) > 0) {
                    result.attr("extend")(get_fields(nested));  // flatten
                    continue;
                }
            }
            result.append(signal);
        }
        return result;
    }

    py::list get_signals(const py::object& data, const py::object& encoder) {
        py::object generated = encoder.attr("generate")(data);
        return get_fields(generated);
    }

    template <typename T>
    T get_or(const py::dict& d, const char* key, T fallback)
    {
        if (!d.contains(key)) return fallback;
        py::object v = d[key];
        return v.is_none() ? fallback : v.cast<T>();
    }

    int get_dlc(const py::list& d) {
        if (d.empty()) return 0;

        py::object last = d[d.size() - 1];
        int size = last.attr("bitlength").cast<int>();
        int start = last.attr("bitstart").cast<int>();

        if ((start + size) % 8 != 0) return ((size + start) / 8) + 1;
        return ((size + start) / 8);
    }
}

void FcpMessage::decompile(const py::object& data, const py::object& encoder)
{
    auto fields = py::cast<py::dict>(data.attr("fields"));
    this->name = py::cast<std::string>(data.attr("name"));
    this->id = py::cast<uint32_t>(fields["id"]);
    this->frequency = get_or<int>(fields, "period", -1);
    this->muxed = false;
    this->mux = "";

    auto protocol = py::cast<std::string>(data.attr("protocol"));

    auto signals = get_signals(data, encoder);

    this->dlc = get_dlc(signals);

    if (protocol == "can2b") {
        this->extended_frame = true;
    }

    for (auto& el : signals) {
        auto signal = py::reinterpret_borrow<py::object>(el);

        FcpSignal fcp_signal;
        fcp_signal.decompile(signal);
        if (fcp_signal.mux_count > 1) {
            this->muxed = true;
            this->mux = fcp_signal.mux;
        }

        auto name = fcp_signal.name;
        this->signals_list[name] = fcp_signal;
    }
}

std::pair<std::string, std::map<std::string, double>>
FcpMessage::decode_msg(CanData msg)
{
    std::map<std::string, double> signals_list;

    if (this->muxed == false) {
        for (auto& el : this->signals_list) {
            auto signal = el.second;
            auto name = el.first;
            signals_list[name] = signal.decode_signal(msg);
        }
    } else {
        auto mux_signal = this->signals_list[this->mux];
        signals_list[this->mux] = mux_signal.decode_signal(msg);
        unsigned mux_index = signals_list[this->mux];

        for (auto& el : this->signals_list) {
            if (el.first == this->mux) {
                continue;
            }

            auto signal = el.second;
            auto name = el.first;
            if (signal.mux_count == 1) {
                signals_list[name] = signal.decode_signal(msg);
            } else {
                signals_list[name + std::to_string(mux_index)] = signal.decode_signal(msg);
            }
        }
    }

    return std::make_pair(this->name, signals_list);
}

CanData FcpMessage::encode_msg(std::map<std::string, double> decoded_msg)
{
    uint64_t word = 0;

    for (auto& el : this->signals_list)
        word |= el.second.encode_signal(decoded_msg[el.first]);

    std::array<uint8_t, 8> data = {
        static_cast<uint8_t>((word >> 0) & 0xFF),
        static_cast<uint8_t>((word >> 8) & 0xFF),
        static_cast<uint8_t>((word >> 16) & 0xFF),
        static_cast<uint8_t>((word >> 24) & 0xFF),
        static_cast<uint8_t>((word >> 32) & 0xFF),
        static_cast<uint8_t>((word >> 40) & 0xFF),
        static_cast<uint8_t>((word >> 48) & 0xFF),
        static_cast<uint8_t>((word >> 56) & 0xFF)
    };

    return CanData(this->id, this->dlc, data, this->extended_frame);
}

CanData FcpMessage::encode_cmd(std::map<std::string, double> decoded_msg, uint32_t msg_id)
{
    uint64_t word = 0;
    // Encode data based on command message
    for (auto& el : this->signals_list)
        word |= el.second.encode_signal(decoded_msg[el.first]);

    std::array<uint8_t, 8> data = {
        static_cast<uint8_t>((word >> 0) & 0xFF),
        static_cast<uint8_t>((word >> 8) & 0xFF),
        static_cast<uint8_t>((word >> 16) & 0xFF),
        static_cast<uint8_t>((word >> 24) & 0xFF),
        static_cast<uint8_t>((word >> 32) & 0xFF),
        static_cast<uint8_t>((word >> 40) & 0xFF),
        static_cast<uint8_t>((word >> 48) & 0xFF),
        static_cast<uint8_t>((word >> 56) & 0xFF)
    };

    return CanData(msg_id, this->dlc, data);
}

void FcpMessage::add_signal(FcpSignal new_signal)
{
    this->signals_list[new_signal.name] = new_signal;
}
