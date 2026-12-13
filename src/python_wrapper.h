//
// Created by tigas on 12/13/26.
//

#ifndef __PYTHON_WRAPPER_H__
#define __PYTHON_WRAPPER_H__

#pragma once

#pragma push_macro("slots")
#undef slots

#include <pybind11/pybind11.h>   // core types and functions
#include <pybind11/embed.h>      // run the interpreter inside your app
#include <pybind11/stl.h>        // std::vector, std::map, etc. <-> list, dict
#include <pybind11/functional.h> // std::function <-> Python callables
#include <pybind11/numpy.h>      // NumPy arrays
#include <pybind11/eval.h>       // run Python code or files

#pragma pop_macro("slots")

namespace py = pybind11;

#endif //__PYTHON_WRAPPER_H__
