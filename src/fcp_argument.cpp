#include "fcp_argument.hpp"

void FcpArgument::decompile(const py::object& data, const py::object& encoder)
{
    if (!data || data.is_none()) {
        set_command_ids();
        this->dlc = 2;
        return;
    }

    this->name = py::cast<std::string>(data.attr("name"));

    set_command_ids();
    auto signals = get_signals(data, encoder);
    this->dlc = get_dlc(signals) + 2;

    for (auto& el : signals) {
        auto signal = py::reinterpret_borrow<py::object>(el);

        auto* fcp_signal = new FcpSignal;
        fcp_signal->decompile(signal);
        fcp_signal->set_start(fcp_signal->get_start()+16);

        auto name = fcp_signal->name;
        this->signals_list[name] = fcp_signal;
    }
}

std::map<std::string, double> FcpArgument::decode_cmd(const CanData& msg)
{
    std::map<std::string, double> signals_list;

    for (auto& el : this->signals_list) {
        auto signal = el.second;
        auto name = el.first;
        signals_list[name] = signal->decode_signal(msg);
    }

    return signals_list;
}

CanData FcpArgument::encode_cmd(const std::map<std::string, double>& data, uint32_t sid, bool extended)
{
    uint64_t word = 0;

    for (auto& el : this->signals_list) {
        auto it = data.find(el.first);
        if (it == data.end())
            continue;   // or return an error / use a default value

        word |= el.second->encode_signal(it->second);
    }

    return CanData(sid, this->dlc, word, extended);
}

void FcpArgument::set_command_ids() {
    this->signals_list["service_id"] = set_service_id();
    this->signals_list["method_id"] = set_method_id();
}

FcpSignal *FcpArgument::set_service_id() {
    auto* fcp_signal = new FcpSignal;
    fcp_signal->set_endianness(FCP_LITTLE);
    fcp_signal->mux = "";
    fcp_signal->mux_count = 0;
    fcp_signal->unit = "";
    fcp_signal->comment = "";
    fcp_signal->set_length(8);
    fcp_signal->set_offset(0.0);
    fcp_signal->set_scale(1.0);
    fcp_signal->set_start(0);
    fcp_signal->set_type(FCP_UNSIGNED);
    fcp_signal->name = "service_id";

    return fcp_signal;
}

FcpSignal *FcpArgument::set_method_id() {
    auto* fcp_signal = new FcpSignal;
    fcp_signal->set_endianness(FCP_LITTLE);
    fcp_signal->mux = "";
    fcp_signal->mux_count = 0;
    fcp_signal->unit = "";
    fcp_signal->comment = "";
    fcp_signal->set_length(8);
    fcp_signal->set_offset(0.0);
    fcp_signal->set_scale(1.0);
    fcp_signal->set_start(8);
    fcp_signal->set_type(FCP_UNSIGNED);
    fcp_signal->name = "method_id";

    return fcp_signal;
}

py::list FcpArgument::get_fields(const py::object& data) {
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

py::list FcpArgument::get_signals(const py::object& data, const py::object& encoder) {
    py::object generated = encoder.attr("generate")(data);
    return get_fields(generated);
}

int FcpArgument::get_dlc(const py::list& d) {
    if (d.empty()) return 0;

    py::object last = d[d.size() - 1];
    int size = last.attr("bitlength").cast<int>();
    int start = last.attr("bitstart").cast<int>();

    if ((start + size) % 8 != 0) return ((size + start) / 8) + 1;
    return ((size + start) / 8);
}

FcpArgument::~FcpArgument() { clear(); }

void FcpArgument::clear()
{
    for (auto& [key, item] : signals_list) delete item;
    signals_list.clear();
}
