#include <qcodex/database/search_expression.hpp>
#include <cctype>
namespace qcodex::database {
    namespace {
        struct Parser {
            std::string_view input;
            std::size_t position = 0, token_position = 0;
            enum Token {
                end,
                term,
                or_op,
                not_op,
                open,
                close,
                invalid
            } token = end;
            std::string value, reason;
            bool quoted = false;
            std::vector<SearchNode> nodes;
            void next() {
                while (position < input.size() && std::isspace(static_cast<unsigned char>(input[position]))) {
                    ++position;
                }
                token_position = position;
                value.clear();
                reason.clear();
                quoted = false;
                if (position == input.size()) {
                    token = end;
                    return;
                }
                const auto c = input[position++];
                if (c == '(' || c == ')' || c == '|' || c == '!') {
                    token = c == '(' ? open : c == ')' ? close : c == '|' ? or_op : not_op;
                    return;
                }
                if (c == '"') {
                    const auto start = position;
                    while (position < input.size() && input[position] != '"') {
                        ++position;
                    }
                    if (position == input.size()) {
                        token = invalid;
                        reason = "Unclosed double quote";
                        return;
                    }
                    quoted = true;
                    value = input.substr(start, position++ - start);
                    token = value.empty() ? invalid : term;
                    reason = "Empty quoted term";
                    return;
                }
                --position;
                const auto start = position;
                while (position < input.size() && !std::isspace(static_cast<unsigned char>(input[position])) &&
                    input[position] != '(' && input[position] != ')' && input[position] != '"' &&
                    input[position] != '|' && input[position] != '!') {
                    ++position;
                }
                value = input.substr(start, position - start);
                token = term;
            }
            bool expression(std::size_t &out, unsigned depth = 0) {
                if (!conjunction(out, depth)) {
                    return false;
                }
                while (token == or_op) {
                    next();
                    std::size_t right;
                    if (!conjunction(right, depth)) {
                        return false;
                    }
                    nodes.push_back({SearchNode::Kind::disjunction, {}, out, right});
                    out = nodes.size() - 1;
                }
                return true;
            }
            bool conjunction(std::size_t &out, unsigned depth) {
                if (!unary(out, depth)) {
                    return false;
                }
                while (token == term || token == open || token == not_op) {
                    std::size_t right;
                    if (!unary(right, depth)) {
                        return false;
                    }
                    nodes.push_back({SearchNode::Kind::conjunction, {}, out, right});
                    out = nodes.size() - 1;
                }
                return true;
            }
            bool unary(std::size_t &out, unsigned depth) {
                if (depth > 64 || nodes.size() > 256) {
                    reason = "Expression is too complex";
                    return false;
                }
                if (token == not_op) {
                    next();
                    if (!unary(out, depth + 1)) {
                        return false;
                    }
                    nodes.push_back({SearchNode::Kind::negation, {}, out});
                } else if (token == open) {
                    next();
                    if (!expression(out, depth + 1)) {
                        return false;
                    }
                    if (token != close) {
                        reason = "Expected closing parenthesis";
                        return false;
                    }
                    next();
                    return true;
                } else if (token == term) {
                    nodes.push_back({SearchNode::Kind::term, value, 0, 0, quoted});
                    next();
                } else {
                    if (token != invalid) {
                        reason = "Expected a search term";
                    }
                    return false;
                }
                out = nodes.size() - 1;
                return true;
            }
        };
    }
    bool parse_search(std::string_view input, std::vector<SearchNode> &output, diagnostics::Failure &failure) {
        Parser parser{input};
        parser.next();
        if (parser.token == Parser::end) {
            output.clear();
            return true;
        }
        std::size_t root;
        if (!parser.expression(root) || parser.token != Parser::end) {
            failure = {"invalid_search",
                "Search expression at byte " + std::to_string(parser.token_position + 1) + ": " +
                    (parser.reason.empty() ? "Unexpected token" : parser.reason)};
            return false;
        }
        output = std::move(parser.nodes);
        return true;
    }
}
