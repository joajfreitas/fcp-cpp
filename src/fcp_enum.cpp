#include "fcp_enum.hpp"

namespace {
    template <typename T>
    T get_or(const py::object& obj, const char* key, T fallback)
    {
        if (!py::hasattr(obj, key)) return fallback;
        py::object v = obj.attr(key);
        return v.is_none() ? fallback : v.cast<T>();
    }
}

void FcpEnum::decompile(const py::object& data) {
    this->enum_strings = {};
    this->enum_values = {};

    this->name = py::cast<std::string>(data.attr("name"));
    auto enumerations = py::cast<py::list>(data.attr("enumeration"));

    int last_value = -1;
    for (auto& el: enumerations) {
        auto enumeration = py::reinterpret_borrow<py::object>(el);

        auto value_name = py::cast<std::string>(enumeration.attr("name"));
        auto value = get_or<int>(enumeration, "value", last_value+1);
        last_value = value;

        this->enum_values[value_name] = value;
        this->enum_strings[value] = value_name;
    }
}

std::string FcpEnum::get_string(int value) {
    if (this->enum_strings.contains(value)) return this->enum_strings.at(value);
    return "";
}

int FcpEnum::get_value(const std::string& name) {
    if (this->enum_values.contains(name)) return this->enum_values.at(name);
    throw std::out_of_range("FcpEnum: unknown enumerator '" + name + "'");
}

