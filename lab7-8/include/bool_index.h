#ifndef BOOL_INDEX_H
#define BOOL_INDEX_H
#include "html_docs.h"

typedef struct {
    int* positions;
    int count;
    int capacity;
} PosList;


typedef struct {
    char* term;
    int* doc_ids;
    PosList* positions; 
    int doc_count;
    int capacity;
} TermEntry;


typedef struct {
    TermEntry* entries;
    int count;
    int capacity;
    int total_docs;   // число документов корпуса (для NOT: дополнение 1..total_docs)
} BooleanIndex;



void index_init(BooleanIndex* index, int initial_capacity);

void index_add(BooleanIndex* index, const char* term, int doc_id, int position);

TermEntry* index_find(BooleanIndex* index, const char* term);

int* intersect_ids(int* left_ids, int left_n, int* right_ids, int right_n, int* out_count);

int* union_ids(int* left_ids, int left_n, int* right_ids, int right_n, int* out_count);

int* complement_ids(const int* ids, int n, int total_docs, int* out_count);

int* boolean_and(BooleanIndex* index, const char* term1, const char* term2, int* out_count);

int* boolean_or(BooleanIndex* index, const char* term1, const char* term2, int* out_count);

int* boolean_not(BooleanIndex* index, const char* term, DocumentCollection* docs, int* out_count);

int* phrase_search(BooleanIndex* index, const char* phrase, int* out_count);

void index_save(BooleanIndex* index, const char* filename);

BooleanIndex* index_load(const char* filename);

void index_free(BooleanIndex* index);

#endif