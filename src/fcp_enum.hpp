#ifndef __FCP_ENUM__
#define __FCP_ENUM__

#include <map>

#include "pybind11/pybind11.h"

namespace py = pybind11;

class FcpEnum {
public:
    std::string name;

    void decompile(const py::object& fcp);

    std::string get_string(int value);
    int get_value(const std::string& name);
private:
    std::map<int, std::string> enum_strings;
    std::map<std::string, int> enum_values;
};


#endif //__FCP_ENUM__
