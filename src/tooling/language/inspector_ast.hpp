#pragma once
#include "frontend/ast/ast.hpp"
#include "frontend/lexer/token.hpp"
#include "runtime/core/value.hpp"
namespace jls::inspection {
std::string nodeKind(NodeType type);
std::vector<ASTNode *> children(ASTNode *node);
Value astValue(ASTNode *node, unsigned depth = 0);
Value tokenValue(const Token &token, const std::string &file);
} // namespace jls::inspection
