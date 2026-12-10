#pragma once

#include <string>
#include <vector>

namespace pnh {

struct SourceLocation {
    std::string file = "<input>";
    int line = 1;
    int column = 1;
};

enum class Severity {
    Error,
    Warning
};

struct Diagnostic {
    std::string code;
    Severity severity = Severity::Error;
    SourceLocation location;
    std::string cause;
    std::string suggested_fix;

    std::string format() const;
};

class DiagnosticEngine {
public:
    void report(const std::string& code,
                const SourceLocation& loc,
                const std::string& cause,
                const std::string& suggested_fix = "");

    void warn(const std::string& code,
              const SourceLocation& loc,
              const std::string& cause,
              const std::string& suggested_fix = "");

    bool has_errors() const { return error_count_ > 0; }
    int error_count() const { return error_count_; }
    const std::vector<Diagnostic>& diagnostics() const { return diagnostics_; }
    void print_all() const;
    void clear();

private:
    std::vector<Diagnostic> diagnostics_;
    int error_count_ = 0;
};

}
