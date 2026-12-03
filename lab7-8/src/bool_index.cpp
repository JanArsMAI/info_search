#include "../include/bool_index.h"
#include "../include/strutil.h"
#include "../include/html_docs.h"
#include "../include/word_splitter.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>


unsigned int str_hash(const char* str) {
    unsigned int hash = 5381;
    int c;
    
    while ((c = *str++)) {
        hash = ((hash << 5) + hash) + c;
    }
    
    return hash;
}

void index_init(BooleanIndex* index, int initial_capacity) {
    index->entries = (TermEntry*)malloc(initial_capacity * sizeof(TermEntry));
    index->count = 0;
    index->capacity = initial_capacity;
    index->total_docs = 0;
    
    for (int i = 0; i < initial_capacity; i++) {
        index->entries[i].term = nullptr;
        index->entries[i].doc_ids = nullptr;
        index->entries[i].positions = nullptr;
        index->entries[i].doc_count = 0;
        index->entries[i].capacity = 0;
    }
}

void grow_entry(TermEntry* term_entry) {
    if (!term_entry) return;
    
    int grown_cap = term_entry->capacity == 0 ? 4 : term_entry->capacity * 2;
    
    
    int* grown_ids = (int*)realloc(term_entry->doc_ids, grown_cap * sizeof(int));
    if (!grown_ids) return;
    term_entry->doc_ids = grown_ids;
    
    
    PosList* grown_pos = (PosList*)realloc(term_entry->positions, grown_cap * sizeof(PosList));
    if (!grown_pos) {
        
        term_entry->doc_ids = (int*)realloc(term_entry->doc_ids, term_entry->capacity * sizeof(int));
        return;
    }
    term_entry->positions = grown_pos;
    
    
    for (int i = term_entry->capacity; i < grown_cap; i++) {
        term_entry->positions[i].positions = nullptr;
        term_entry->positions[i].count = 0;
        term_entry->positions[i].capacity = 0;
    }
    
    term_entry->capacity = grown_cap;
}

void index_add(BooleanIndex* index, const char* term, int doc_id, int position) {
    if (!index || !term) return;
    
    
    TermEntry* term_entry = nullptr;
    for (int i = 0; i < index->count; i++) {
        if (strcmp(index->entries[i].term, term) == 0) {
            term_entry = &index->entries[i];
            break;
        }
    }
    
    
    if (!term_entry) {
        
        if (index->count >= index->capacity) {
            int grown_cap = index->capacity * 2;
            TermEntry* grown_entries = (TermEntry*)realloc(index->entries, grown_cap * sizeof(TermEntry));
            if (!grown_entries) return;
            
            index->entries = grown_entries;
            index->capacity = grown_cap;
            
            
            for (int i = index->count; i < grown_cap; i++) {
                index->entries[i].term = nullptr;
                index->entries[i].doc_ids = nullptr;
                index->entries[i].positions = nullptr;
                index->entries[i].doc_count = 0;
                index->entries[i].capacity = 0;
            }
        }
        
        term_entry = &index->entries[index->count];
        term_entry->term = dup_str(term);
        term_entry->doc_ids = nullptr;
        term_entry->positions = nullptr;
        term_entry->doc_count = 0;
        term_entry->capacity = 0;
        index->count++;
    }
    
    
    int doc_slot = -1;
    for (int i = 0; i < term_entry->doc_count; i++) {
        if (term_entry->doc_ids[i] == doc_id) {
            doc_slot = i;
            break;
        }
    }
    
    
    if (doc_slot == -1) {
        
        if (term_entry->doc_count >= term_entry->capacity) {
            grow_entry(term_entry);
        }
        
        doc_slot = term_entry->doc_count;
        term_entry->doc_ids[doc_slot] = doc_id;
        
        
        term_entry->positions[doc_slot].positions = (int*)malloc(4 * sizeof(int));
        term_entry->positions[doc_slot].count = 0;
        term_entry->positions[doc_slot].capacity = 4;
        
        term_entry->doc_count++;
    }
    
    
    PosList* plist = &term_entry->positions[doc_slot];
    
    if (plist->count >= plist->capacity) {
        int grown_cap = plist->capacity * 2;
        int* grown_pos = (int*)realloc(plist->positions, grown_cap * sizeof(int));
        if (!grown_pos) return;
        
        plist->positions = grown_pos;
        plist->capacity = grown_cap;
    }
    
    plist->positions[plist->count] = position;
    plist->count++;
}

TermEntry* index_find(BooleanIndex* index, const char* term) {
    if (!index || !term) return nullptr;
    
    for (int i = 0; i < index->count; i++) {
        if (strcmp(index->entries[i].term, term) == 0) {
            return &index->entries[i];
        }
    }
    
    return nullptr;
}


int* intersect_ids(int* left_ids, int left_n, int* right_ids, int right_n, int* out_count) {
    if (!left_ids || !right_ids || left_n == 0 || right_n == 0) {
        *out_count = 0;
        return nullptr;
    }
    
    int result_cap = left_n < right_n ? left_n : right_n;
    int* result = (int*)malloc(result_cap * sizeof(int));
    if (!result) {
        *out_count = 0;
        return nullptr;
    }
    
    int i = 0, j = 0, k = 0;
    while (i < left_n && j < right_n) {
        if (left_ids[i] < right_ids[j]) {
            i++;
        } else if (left_ids[i] > right_ids[j]) {
            j++;
        } else {
            result[k++] = left_ids[i];
            i++;
            j++;
        }
    }
    
    *out_count = k;
    
    
    if (k < result_cap) {
        int* trimmed = (int*)realloc(result, k * sizeof(int));
        if (trimmed) {
            result = trimmed;
        }
    }
    
    return result;
}


int* union_ids(int* left_ids, int left_n, int* right_ids, int right_n, int* out_count) {
    int result_cap = left_n + right_n;
    int* result = (int*)malloc(result_cap * sizeof(int));
    if (!result) {
        *out_count = 0;
        return nullptr;
    }
    
    int i = 0, j = 0, k = 0;
    while (i < left_n && j < right_n) {
        if (left_ids[i] < right_ids[j]) {
            result[k++] = left_ids[i++];
        } else if (left_ids[i] > right_ids[j]) {
            result[k++] = right_ids[j++];
        } else {
            result[k++] = left_ids[i];
            i++;
            j++;
        }
    }
    
    while (i < left_n) {
        result[k++] = left_ids[i++];
    }
    
    while (j < right_n) {
        result[k++] = right_ids[j++];
    }
    
    *out_count = k;
    
    
    if (k < result_cap) {
        int* trimmed = (int*)realloc(result, k * sizeof(int));
        if (trimmed) {
            result = trimmed;
        }
    }
    
    return result;
}

int* boolean_and(BooleanIndex* index, const char* term1, const char* term2, int* out_count) {
    *out_count = 0;
    
    if (!index || !term1 || !term2) return nullptr;
    
    
    TermEntry* first_entry = index_find(index, term1);
    TermEntry* second_entry = index_find(index, term2);
    
    if (!first_entry || !second_entry) return nullptr;
    
    
    return intersect_ids(first_entry->doc_ids, first_entry->doc_count, 
                                   second_entry->doc_ids, second_entry->doc_count, 
                                   out_count);
}

int* boolean_or(BooleanIndex* index, const char* term1, const char* term2, int* out_count) {
    *out_count = 0;
    
    if (!index || !term1 || !term2) return nullptr;
    
    
    TermEntry* first_entry = index_find(index, term1);
    TermEntry* second_entry = index_find(index, term2);
    
    if (!first_entry && !second_entry) return nullptr;
    
    
    if (!first_entry) {
        int* result = (int*)malloc(second_entry->doc_count * sizeof(int));
        if (!result) return nullptr;
        
        memcpy(result, second_entry->doc_ids, second_entry->doc_count * sizeof(int));
        *out_count = second_entry->doc_count;
        return result;
    }
    
    if (!second_entry) {
        int* result = (int*)malloc(first_entry->doc_count * sizeof(int));
        if (!result) return nullptr;
        
        memcpy(result, first_entry->doc_ids, first_entry->doc_count * sizeof(int));
        *out_count = first_entry->doc_count;
        return result;
    }
    
    
    return union_ids(first_entry->doc_ids, first_entry->doc_count,
                               second_entry->doc_ids, second_entry->doc_count,
                               out_count);
}

int* boolean_not(BooleanIndex* index, const char* term, DocumentCollection* docs, int* out_count) {
    *out_count = 0;
    
    if (!index || !term || !docs) return nullptr;
    
    
    TermEntry* term_entry = index_find(index, term);
    
    if (!term_entry) {
        
        int* result = (int*)malloc(docs->count * sizeof(int));
        if (!result) return nullptr;
        
        for (int i = 0; i < docs->count; i++) {
            result[i] = docs->documents[i].id;
        }
        
        *out_count = docs->count;
        return result;
    }
    
    
    int* all_docs = (int*)malloc(docs->count * sizeof(int));
    if (!all_docs) return nullptr;
    
    for (int i = 0; i < docs->count; i++) {
        all_docs[i] = docs->documents[i].id;
    }
    
    
    int result_cap = docs->count;
    int* result = (int*)malloc(result_cap * sizeof(int));
    if (!result) {
        free(all_docs);
        return nullptr;
    }
    
    int k = 0;
    for (int i = 0; i < docs->count; i++) {
        bool found = false;
        for (int j = 0; j < term_entry->doc_count; j++) {
            if (all_docs[i] == term_entry->doc_ids[j]) {
                found = true;
                break;
            }
        }
        
        if (!found) {
            result[k++] = all_docs[i];
        }
    }
    
    free(all_docs);
    *out_count = k;
    
    
    if (k < result_cap) {
        int* trimmed = (int*)realloc(result, k * sizeof(int));
        if (trimmed) {
            result = trimmed;
        }
    }
    
    return result;
}

// бинарный поиск слота документа в отсортированном списке терма
static int find_doc_slot(const TermEntry* term_entry, int doc_id) {
    int lo = 0, hi = term_entry->doc_count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (term_entry->doc_ids[mid] == doc_id) return mid;
        if (term_entry->doc_ids[mid] < doc_id) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

// есть ли позиция pos в позиционном списке (позиции отсортированы)
static int pos_contains(const PosList* plist, int pos) {
    for (int i = 0; i < plist->count; i++) {
        if (plist->positions[i] == pos) return 1;
    }
    return 0;
}

int* phrase_search(BooleanIndex* index, const char* phrase, int* out_count) {
    *out_count = 0;

    if (!index || !phrase) return nullptr;

    // нормализация фразы тем же токенизатором, что и при индексации
    WordList words = split_words(phrase);
    if (words.count == 0) return nullptr;

    // фраза из одного терма --- обычный поиск терма
    if (words.count == 1) {
        TermEntry* term_entry = index_find(index, words.tokens[0]);
        int* result = nullptr;
        if (term_entry && term_entry->doc_count > 0) {
            result = (int*)malloc(term_entry->doc_count * sizeof(int));
            if (result) {
                memcpy(result, term_entry->doc_ids, term_entry->doc_count * sizeof(int));
                *out_count = term_entry->doc_count;
            }
        }
        free_word_list(&words);
        return result;
    }

    TermEntry** entries = (TermEntry**)malloc(words.count * sizeof(TermEntry*));
    if (!entries) {
        free_word_list(&words);
        return nullptr;
    }

    for (int i = 0; i < words.count; i++) {
        entries[i] = index_find(index, words.tokens[i]);
        if (!entries[i]) {
            free(entries);
            free_word_list(&words);
            return nullptr;
        }
    }

    // кандидаты: документы, содержащие все термы фразы
    int* acc_ids = (int*)malloc(entries[0]->doc_count * sizeof(int));
    if (!acc_ids) {
        free(entries);
        free_word_list(&words);
        return nullptr;
    }
    memcpy(acc_ids, entries[0]->doc_ids, entries[0]->doc_count * sizeof(int));
    int acc_count = entries[0]->doc_count;

    for (int i = 1; i < words.count && acc_count > 0; i++) {
        int merged_n = 0;
        int* merged_ids = intersect_ids(acc_ids, acc_count,
                                         entries[i]->doc_ids, entries[i]->doc_count,
                                         &merged_n);
        free(acc_ids);
        acc_ids = merged_ids;
        acc_count = merged_n;
    }

    // позиционная проверка: термы должны стоять на соседних позициях
    int* result = nullptr;
    int result_n = 0;

    if (acc_ids && acc_count > 0) {
        result = (int*)malloc(acc_count * sizeof(int));
        if (result) {
            for (int d = 0; d < acc_count; d++) {
                int doc_id = acc_ids[d];

                int slot0 = find_doc_slot(entries[0], doc_id);
                if (slot0 < 0) continue;

                const PosList* first_pos = &entries[0]->positions[slot0];
                int matched = 0;

                for (int p = 0; p < first_pos->count && !matched; p++) {
                    int start = first_pos->positions[p];
                    int ok = 1;

                    for (int i = 1; i < words.count && ok; i++) {
                        int slot = find_doc_slot(entries[i], doc_id);
                        if (slot < 0 ||
                            !pos_contains(&entries[i]->positions[slot], start + i)) {
                            ok = 0;
                        }
                    }

                    if (ok) matched = 1;
                }

                if (matched) result[result_n++] = doc_id;
            }
        }
    }

    free(acc_ids);
    free(entries);
    free_word_list(&words);

    if (!result || result_n == 0) {
        free(result);
        *out_count = 0;
        return nullptr;
    }

    *out_count = result_n;
    return result;
}

// дополнение списка ids до множества 1..total_docs (NOT)
int* complement_ids(const int* ids, int n, int total_docs, int* out_count) {
    *out_count = 0;

    if (total_docs <= 0) return nullptr;

    int* result = (int*)malloc(total_docs * sizeof(int));
    if (!result) return nullptr;

    int k = 0;
    int j = 0;

    for (int d = 1; d <= total_docs; d++) {
        while (j < n && ids[j] < d) j++;
        if (j < n && ids[j] == d) continue;
        result[k++] = d;
    }

    *out_count = k;

    if (k == 0) {
        free(result);
        return nullptr;
    }

    if (k < total_docs) {
        int* trimmed = (int*)realloc(result, k * sizeof(int));
        if (trimmed) result = trimmed;
    }

    return result;
}

void index_save(BooleanIndex* index, const char* filename) {
    if (!index || !filename) return;
    
    FILE* file = fopen(filename, "wb");
    if (!file) return;
    
    // заголовок: число терминов и число документов корпуса
    // (total_docs нужен для NOT --- дополнения до полного набора)
    fwrite(&index->count, sizeof(int), 1, file);
    fwrite(&index->total_docs, sizeof(int), 1, file);
    
    for (int i = 0; i < index->count; i++) {
        TermEntry* term_entry = &index->entries[i];
        
        
        int term_size = strlen(term_entry->term);
        fwrite(&term_size, sizeof(int), 1, file);
        fwrite(term_entry->term, sizeof(char), term_size, file);
        
        
        fwrite(&term_entry->doc_count, sizeof(int), 1, file);
        
        
        for (int j = 0; j < term_entry->doc_count; j++) {
            fwrite(&term_entry->doc_ids[j], sizeof(int), 1, file);
            
            
            fwrite(&term_entry->positions[j].count, sizeof(int), 1, file);
            
            
            if (term_entry->positions[j].count > 0) {
                fwrite(term_entry->positions[j].positions, sizeof(int), 
                       term_entry->positions[j].count, file);
            }
        }
    }
    
    fclose(file);
}

BooleanIndex* index_load(const char* filename) {
    if (!filename) return nullptr;
    
    FILE* file = fopen(filename, "rb");
    if (!file) return nullptr;
    
    BooleanIndex* index = (BooleanIndex*)malloc(sizeof(BooleanIndex));
    if (!index) {
        fclose(file);
        return nullptr;
    }
    
    
    int total_terms;
    if (fread(&total_terms, sizeof(int), 1, file) != 1) {
        free(index);
        fclose(file);
        return nullptr;
    }

    int total_docs = 0;
    if (fread(&total_docs, sizeof(int), 1, file) != 1) {
        free(index);
        fclose(file);
        return nullptr;
    }

    index_init(index, total_terms);
    index->count = total_terms;
    index->total_docs = total_docs;
    
    for (int i = 0; i < total_terms; i++) {
        TermEntry* term_entry = &index->entries[i];
        
        
        int term_size;
        if (fread(&term_size, sizeof(int), 1, file) != 1) {
            index_free(index);
            fclose(file);
            return nullptr;
        }
        
        term_entry->term = (char*)malloc(term_size + 1);
        if (!term_entry->term) {
            index_free(index);
            fclose(file);
            return nullptr;
        }
        
        if (fread(term_entry->term, sizeof(char), term_size, file) != (size_t)term_size) {
            index_free(index);
            fclose(file);
            return nullptr;
        }
        term_entry->term[term_size] = '\0';
        
        
        if (fread(&term_entry->doc_count, sizeof(int), 1, file) != 1) {
            index_free(index);
            fclose(file);
            return nullptr;
        }
        
        term_entry->capacity = term_entry->doc_count;
        
        if (term_entry->doc_count > 0) {
            
            term_entry->doc_ids = (int*)malloc(term_entry->doc_count * sizeof(int));
            term_entry->positions = (PosList*)malloc(term_entry->doc_count * sizeof(PosList));
            
            if (!term_entry->doc_ids || !term_entry->positions) {
                index_free(index);
                fclose(file);
                return nullptr;
            }
            
            for (int j = 0; j < term_entry->doc_count; j++) {
                
                if (fread(&term_entry->doc_ids[j], sizeof(int), 1, file) != 1) {
                    index_free(index);
                    fclose(file);
                    return nullptr;
                }
                
                
                int positions_n;
                if (fread(&positions_n, sizeof(int), 1, file) != 1) {
                    index_free(index);
                    fclose(file);
                    return nullptr;
                }
                
                term_entry->positions[j].count = positions_n;
                term_entry->positions[j].capacity = positions_n;
                
                if (positions_n > 0) {
                    term_entry->positions[j].positions = (int*)malloc(positions_n * sizeof(int));
                    if (!term_entry->positions[j].positions) {
                        index_free(index);
                        fclose(file);
                        return nullptr;
                    }
                    
                    if (fread(term_entry->positions[j].positions, sizeof(int), positions_n, file) != (size_t)positions_n) {
                        index_free(index);
                        fclose(file);
                        return nullptr;
                    }
                } else {
                    term_entry->positions[j].positions = nullptr;
                }
            }
        } else {
            term_entry->doc_ids = nullptr;
            term_entry->positions = nullptr;
        }
    }
    
    fclose(file);
    return index;
}

void index_free(BooleanIndex* index) {
    if (!index) return;
    
    for (int i = 0; i < index->count; i++) {
        free(index->entries[i].term);
        
        if (index->entries[i].positions) {
            for (int j = 0; j < index->entries[i].doc_count; j++) {
                free(index->entries[i].positions[j].positions);
            }
            free(index->entries[i].positions);
        }
        
        free(index->entries[i].doc_ids);
    }
    
    free(index->entries);
    free(index);
}