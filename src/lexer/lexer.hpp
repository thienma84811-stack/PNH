#pragma once

#include "token.hpp"
#include "../common/diagnostic.hpp"
#include <string>
#include <vector>

namespace pnh {

class Lexer {
public:
    Lexer(std::string source, std::string filename, DiagnosticEngine& diag);
    std::vector<Token> tokenize();

private:
    std::string source_;
    std::string filename_;
    DiagnosticEngine& diag_;

    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;
    bool at_line_start_ = true;
    int bracket_depth_ = 0;
    std::vector<int> indent_stack_{0};
    std::vector<Token> tokens_;

    bool is_at_end() const { return pos_ >= source_.size(); }
    char peek(size_t offset = 0) const;
    char advance();
    SourceLocation current_loc() const { return {filename_, line_, col_}; }

    void handle_indentation();
    void skip_spaces_and_comments();
    void scan_token();
    void scan_number();
    void scan_identifier();
    void scan_string();
    void scan_interpolated_string(const SourceLocation& start_loc, std::string first_part);
};

} // namespace pnh
