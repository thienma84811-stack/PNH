#pragma once

#include "bytecode.hpp"
#include <string>

namespace pnh {

bool save_bytecode(const std::string& path, const FunctionProto& main_fn);
bool load_bytecode(const std::string& path, FunctionProto& out_main);

} // namespace pnh
