/* ast.h — HugoQL AST
 *
 * Query = { verb, collection, haar?, set_ops?, payload?, orange_bi?, lime?, skopan?, gremb_bi? }
 */
#ifndef HUGO_AST_H
#define HUGO_AST_H

#include <stdint.h>
#include "tokenizer.h"

/* ===== Value ===== */
typedef enum { VAL_NULL, VAL_NUM, VAL_STR, VAL_BOOL } ValType;

typedef struct {
    ValType type;
    double  num;
    char    str[256];
} Value;

/* ===== Condition (haar clause) ===== */
typedef enum {
    COND_CMP,     /* field op value */
    COND_AND,     /* left $vand right */
    COND_OR,      /* left $vor right */
    COND_NOT,     /* $vnot child (not used for now, simple) */
    COND_EXISTS,  /* field $tntt */
} CondType;

typedef struct Condition {
    CondType         type;
    char             field[128];
    HugoTokenType        op;           /* TOK_OP_BG, TOK_OP_BH, etc. */
    Value            value;
    struct Condition *left;
    struct Condition *right;
} Condition;

/* ===== Set operation ($quy/$don/$loi) ===== */
typedef struct SetOp {
    HugoTokenType    op;               /* TOK_OP_QUY, TOK_OP_DON, TOK_OP_LOI */
    char         field[128];
    Value        value;
    struct SetOp *next;
} SetOp;

/* ===== Sort spec ===== */
typedef struct SortField {
    char    field[128];
    int     descending;            /* 1 = desc, 0 = asc */
    struct SortField *next;
} SortField;

/* ===== Group by ===== */
typedef struct {
    char      field[128];          /* group by field */
    HugoTokenType agg_funcs[16];       /* TOK_POU, TOK_SEP, ... */
    char      agg_fields[16][128]; /* field cho mỗi agg func */
    int       n_aggs;
} GroupSpec;

/* ===== JSON document (for vietinfo) ===== */
typedef struct KVPair {
    char    key[128];
    Value   value;
    struct KVPair *next;
} KVPair;

typedef struct {
    KVPair *pairs;
    int     count;
} Document;

/* ===== Query verb enum ===== */
typedef enum {
    VERB_FUNDEN, VERB_VIETINFO, VERB_COCHIN, VERB_DEMLET,
    VERB_MADECO, VERB_DELCO, VERB_MADECOIDU, VERB_DELECOIDU,
    VERB_GOMAIL, VERB_GINAN, VERB_COMETI, VERB_TULABERK,
    VERB_USF, VERB_SKILL, VERB_EXEPANUS
} QueryVerb;

/* ===== Query ===== */
typedef struct {
    QueryVerb   verb;
    char        collection[64];
    Condition  *haar;              /* WHERE clause (owned, needs free) */
    SetOp      *set_ops;           /* $quy/$don/$loi chain */
    Document   *payload;           /* for vietinfo */
    SortField  *orange_bi;         /* ORDER BY chain */
    int         lime;              /* LIMIT (-1 = no limit) */
    int         skopan;            /* SKIP (0 = no skip) */
    GroupSpec   *gremb_bi;         /* GROUP BY */
    char        error[256];        /* parse error message */
} Query;

/* Lifecycle */
void query_init(Query *q);
void query_free(Query *q);

/* Debug */
void query_print(const Query *q);

#endif
