#pragma once

#include "../interp/interpreter.hpp"
#include <string>

namespace pnh {

bool register_builtin_module(const std::string& module_path,
                             std::shared_ptr<Environment> env,
                             const SourceLocation& loc);

} // namespace pnh
