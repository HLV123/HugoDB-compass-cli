/* parser.h */
#ifndef HUGO_PARSER_H
#define HUGO_PARSER_H
#include "ast.h"
#include "tokenizer.h"
int hugo_parse(const TokenList *tl, Query *q);

#endif
