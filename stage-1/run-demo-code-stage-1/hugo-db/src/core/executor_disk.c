/* executor_disk.c — Executor using DiskDB
 *
 * Giống executor.c nhưng: scan qua ddb_scan (load doc từ disk),
 * collect vào HugoResult. Đây là clones (heap-allocated) → caller phải free.
 *
 * Insert/update/delete đi qua ddb_insert_doc / ddb_update_doc / ddb_delete_doc.
 */
#include "executor_disk.h"
#include "collection.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ===== Result helpers ===== */
static void set_err(HugoResult *r, const char *code, const char *msg) {
    r->ok = 0;
    strncpy(r->err_code, code, sizeof(r->err_code)-1);
    strncpy(r->err_msg, msg, sizeof(r->err_msg)-1);
}

static void set_info(HugoResult *r, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->info, sizeof(r->info), fmt, ap);
    va_end(ap);
}

/* ===== Condition evaluation (copy từ executor.c) ===== */
static int value_compare(const Value *a, const Value *b) {
    if (a->type != b->type) {
        if (a->type == VAL_NUM && b->type == VAL_NUM) return 0;
        return -2;
    }
    if (a->type == VAL_NUM) {
        if (a->num < b->num) return -1;
        if (a->num > b->num) return 1;
        return 0;
    }
    if (a->type == VAL_STR) return strcmp(a->str, b->str);
    return -2;
}

static int eval_cmp(const Condition *c, const Document *d) {
    Value dv;
    if (c->type == COND_EXISTS) {
        return doc_get_field(d, c->field, NULL) == 0;
    }
    if (doc_get_field(d, c->field, &dv) != 0) return 0;
    int cmp = value_compare(&dv, &c->value);
    switch (c->op) {
    case TOK_OP_BG:  return cmp == 0;
    case TOK_OP_KC:  return cmp != 0 && cmp != -2;
    case TOK_OP_LH:  return cmp == -1;
    case TOK_OP_BH:  return cmp == 1;
    case TOK_OP_LHB: return cmp == -1 || cmp == 0;
    case TOK_OP_BHB: return cmp == 1  || cmp == 0;
    case TOK_OP_XAU: {
        if (dv.type != VAL_STR || c->value.type != VAL_STR) return 0;
        return strstr(dv.str, c->value.str) != NULL;
    }
    default: return 0;
    }
}

static int eval_condition(const Condition *c, const Document *d) {
    if (!c) return 1;
    switch (c->type) {
    case COND_AND: return eval_condition(c->left, d) && eval_condition(c->right, d);
    case COND_OR:  return eval_condition(c->left, d) || eval_condition(c->right, d);
    case COND_NOT: return !eval_condition(c->left, d);
    case COND_CMP:
    case COND_EXISTS:
        return eval_cmp(c, d);
    }
    return 0;
}

/* ===== Sort ===== */
static const SortField *g_sort_head;
static int compare_docs(const void *a, const void *b) {
    const Document *da = *(const Document*const*)a;
    const Document *db = *(const Document*const*)b;
    for (const SortField *s = g_sort_head; s; s = s->next) {
        Value va, vb;
        int ha = doc_get_field(da, s->field, &va) == 0;
        int hb = doc_get_field(db, s->field, &vb) == 0;
        if (!ha && !hb) continue;
        if (!ha) return s->descending ? 1 : -1;
        if (!hb) return s->descending ? -1 : 1;
        int c = value_compare(&va, &vb);
        if (c == -2) continue;
        if (c != 0) return s->descending ? -c : c;
    }
    return 0;
}

/* ===== Scan context for funden ===== */
typedef struct {
    const Query *q;
    HugoResult  *r;
} ScanCtx;

static void funden_visit(uint64_t id, Document *d, void *ctx_) {
    (void)id;
    ScanCtx *sc = (ScanCtx*)ctx_;
    if (eval_condition(sc->q->haar, d)) {
        if (sc->r->count < MAX_RESULT_DOCS) {
            /* Clone — caller free */
            sc->r->docs[sc->r->count++] = doc_clone(d);
        }
    }
}

/* Collect ids for update/delete (can't modify during scan) */
typedef struct {
    const Query *q;
    uint64_t    *ids;
    int          n_ids;
    int          cap;
} CollectCtx;

static void collect_matching_visit(uint64_t id, Document *d, void *ctx_) {
    CollectCtx *cc = (CollectCtx*)ctx_;
    if (eval_condition(cc->q->haar, d)) {
        if (cc->n_ids >= cc->cap) {
            cc->cap = cc->cap ? cc->cap * 2 : 64;
            cc->ids = (uint64_t*)realloc(cc->ids, cc->cap * sizeof(uint64_t));
        }
        cc->ids[cc->n_ids++] = id;
    }
}

/* ===== Verb handlers ===== */
static void exec_funden(DiskDB *db, const Query *q, HugoResult *r) {
    DiskColl *c = ddb_get_coll(db, q->collection);
    if (!c) { set_err(r, "NO_COLLECTION", "collection not found"); return; }

    ScanCtx sc = { q, r };
    ddb_scan(db, c, funden_visit, &sc);

    if (q->orange_bi && r->count > 0) {
        g_sort_head = q->orange_bi;
        qsort(r->docs, r->count, sizeof(Document*), compare_docs);
    }

    if (q->skopan > 0) {
        int skip = q->skopan;
        if (skip >= r->count) {
            /* free skipped docs too */
            for (int i = 0; i < r->count; i++) doc_free(r->docs[i]);
            r->count = 0;
        } else {
            for (int i = 0; i < skip; i++) doc_free(r->docs[i]);
            int new_n = r->count - skip;
            memmove(r->docs, r->docs + skip, new_n * sizeof(Document*));
            r->count = new_n;
        }
    }
    if (q->lime >= 0 && r->count > q->lime) {
        for (int i = q->lime; i < r->count; i++) doc_free(r->docs[i]);
        r->count = q->lime;
    }
}

static void exec_vietinfo(DiskDB *db, const Query *q, HugoResult *r) {
    if (!q->payload) { set_err(r, "NO_PAYLOAD", "vietinfo requires a document"); return; }
    DiskColl *c = ddb_get_coll(db, q->collection);
    if (!c) c = ddb_create_coll(db, q->collection);
    if (!c) { set_err(r, "MAX_COLLECTIONS", "too many collections"); return; }

    Document *clone = doc_clone(q->payload);
    uint64_t id;
    int rc = ddb_insert_doc(db, c, clone, &id);
    doc_free(clone);
    if (rc == -2) {
        set_err(r, "DOC_TOO_LARGE", "document too large for 1 page");
        return;
    }
    if (rc != 0) { set_err(r, "IO", "insert failed"); return; }
    r->count = 1;
    set_info(r, "inserted id=%llu", (unsigned long long)id);
}

static void exec_cochin(DiskDB *db, const Query *q, HugoResult *r) {
    DiskColl *c = ddb_get_coll(db, q->collection);
    if (!c) { set_err(r, "NO_COLLECTION", "collection not found"); return; }
    if (!q->set_ops) { set_err(r, "NO_SET_OP", "cochin requires $quy"); return; }

    CollectCtx cc = { q, NULL, 0, 0 };
    ddb_scan(db, c, collect_matching_visit, &cc);

    int affected = 0;
    for (int i = 0; i < cc.n_ids; i++) {
        Document *d = ddb_read_doc(db, c, cc.ids[i]);
        if (!d) continue;
        for (SetOp *op = q->set_ops; op; op = op->next) {
            if (op->op == TOK_OP_QUY) doc_set_field(d, op->field, op->value);
        }
        ddb_update_doc(db, c, cc.ids[i], d);
        doc_free(d);
        affected++;
    }
    free(cc.ids);

    r->count = affected;
    if (affected == 0) set_err(r, "NOT_FOUND", "no document matches condition");
    else               set_info(r, "updated %d", affected);
}

static void exec_demlet(DiskDB *db, const Query *q, HugoResult *r) {
    DiskColl *c = ddb_get_coll(db, q->collection);
    if (!c) { set_err(r, "NO_COLLECTION", "collection not found"); return; }

    CollectCtx cc = { q, NULL, 0, 0 };
    ddb_scan(db, c, collect_matching_visit, &cc);

    for (int i = 0; i < cc.n_ids; i++) ddb_delete_doc(db, c, cc.ids[i]);
    r->count = cc.n_ids;
    set_info(r, "deleted %d", cc.n_ids);
    free(cc.ids);
}

static void exec_madeco(DiskDB *db, const Query *q, HugoResult *r) {
    if (ddb_get_coll(db, q->collection)) {
        set_err(r, "EXISTS", "collection already exists"); return;
    }
    if (!ddb_create_coll(db, q->collection)) {
        set_err(r, "MAX_COLLECTIONS", "too many collections"); return;
    }
    set_info(r, "created collection %s", q->collection);
}

static void exec_delco(DiskDB *db, const Query *q, HugoResult *r) {
    if (ddb_drop_coll(db, q->collection) != 0) {
        set_err(r, "NO_COLLECTION", "collection not found"); return;
    }
    set_info(r, "dropped collection %s", q->collection);
}

static void exec_skill(DiskDB *db, const Query *q, HugoResult *r) {
    if (q->collection[0] == 0) {
        char buf[1024] = {0};
        size_t off = snprintf(buf, sizeof(buf), "collections: ");
        for (int i = 0; i < db->n_colls; i++) {
            off += snprintf(buf + off, sizeof(buf) - off, "%s%s",
                            i == 0 ? "" : ", ", db->colls[i].name);
        }
        strncpy(r->info, buf, sizeof(r->info)-1);
        r->count = db->n_colls;
    } else {
        DiskColl *c = ddb_get_coll(db, q->collection);
        if (!c) { set_err(r, "NO_COLLECTION", "collection not found"); return; }
        r->count = (int)c->count;
        set_info(r, "collection %s: %llu documents",
                 q->collection, (unsigned long long)c->count);
    }
}

int hugo_execute_disk(DiskDB *db, const Query *q, HugoResult *r) {
    result_init(r);
    if (q->error[0]) { set_err(r, "PARSE_ERROR", q->error); return 0; }

    switch (q->verb) {
    case VERB_FUNDEN:   exec_funden(db, q, r);   break;
    case VERB_VIETINFO: exec_vietinfo(db, q, r); break;
    case VERB_COCHIN:   exec_cochin(db, q, r);   break;
    case VERB_DEMLET:   exec_demlet(db, q, r);   break;
    case VERB_MADECO:   exec_madeco(db, q, r);   break;
    case VERB_DELCO:    exec_delco(db, q, r);    break;
    case VERB_SKILL:    exec_skill(db, q, r);    break;
    case VERB_GINAN:
    case VERB_COMETI:
    case VERB_TULABERK:
        set_info(r, "transaction %s (MVP: no-op)",
                 q->verb == VERB_GINAN ? "begin" :
                 q->verb == VERB_COMETI ? "commit" : "abort");
        break;
    case VERB_USF:
        set_info(r, "using database %s", q->collection);
        break;
    default:
        set_err(r, "NOT_IMPLEMENTED", "verb deferred to later phase");
    }
    return 0;
}

/* ===== Print / free — docs là clones, cần free ===== */
static void print_value(const Value *v) {
    switch (v->type) {
    case VAL_NUM:
        if (v->num == (double)(long long)v->num)
            printf("%lld", (long long)v->num);
        else
            printf("%g", v->num);
        break;
    case VAL_STR: printf("\"%s\"", v->str); break;
    case VAL_BOOL: printf("%s", v->num != 0 ? "true" : "false"); break;
    case VAL_NULL: default: printf("null");
    }
}

static void print_document(const Document *d) {
    printf("{ ");
    int first = 1;
    for (KVPair *kv = d->pairs; kv; kv = kv->next) {
        if (!first) printf(", ");
        printf("%s: ", kv->key);
        print_value(&kv->value);
        first = 0;
    }
    printf(" }");
}

void result_print_disk(const HugoResult *r) {
    if (!r->ok) {
        printf("err %s \"%s\"\n", r->err_code, r->err_msg);
        return;
    }
    if (r->count > 0 && r->docs[0]) {
        printf("ok %d document%s\n", r->count, r->count == 1 ? "" : "s");
        for (int i = 0; i < r->count; i++) {
            if (!r->docs[i]) continue;
            print_document(r->docs[i]);
            printf("\n");
        }
    } else {
        if (r->info[0]) printf("ok %s\n", r->info);
        else            printf("ok %d documents\n", r->count);
    }
}

void result_free_disk(HugoResult *r) {
    for (int i = 0; i < r->count; i++) {
        if (r->docs[i]) doc_free(r->docs[i]);
        r->docs[i] = NULL;
    }
    r->count = 0;
}
