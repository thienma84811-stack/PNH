#include "diagnostic.hpp"
#include <iostream>
#include <sstream>

namespace pnh {

std::string Diagnostic::format() const {
    std::ostringstream oss;
    oss << (severity == Severity::Error ? "Error" : "Warning")
        << " [" << code << "] at "
        << location.file << ":" << location.line << ":" << location.column << "\n"
        << "  Cause: " << cause;
    if (!suggested_fix.empty()) {
        oss << "\n  Suggested fix: " << suggested_fix;
    }
    return oss.str();
}

void DiagnosticEngine::report(const std::string& code,
                              const SourceLocation& loc,
                              const std::string& cause,
                              const std::string& suggested_fix) {
    diagnostics_.push_back({code, Severity::Error, loc, cause, suggested_fix});
    ++error_count_;
}

void DiagnosticEngine::warn(const std::string& code,
                            const SourceLocation& loc,
                            const std::string& cause,
                            const std::string& suggested_fix) {
    diagnostics_.push_back({code, Severity::Warning, loc, cause, suggested_fix});
}

void DiagnosticEngine::print_all() const {
    for (const auto& d : diagnostics_) {
        std::cerr << d.format() << "\n";
    }
}

void DiagnosticEngine::clear() {
    diagnostics_.clear();
    error_count_ = 0;
}

} // namespace pnh
