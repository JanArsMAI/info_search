#include "../include/strutil.h"
#include <cstdlib>

void to_lower(char* str) {
    if (!str) return;

    for (int i = 0; str[i]; i++) {
        unsigned char c = (unsigned char)str[i];

        // ASCII: A-Z -> a-z
        if (c >= 'A' && c <= 'Z') {
            str[i] = (char)(c + 32);
            continue;
        }

        // Кириллица в UTF-8 --- два байта. Заглавные А-Я кодируются
        // как D0 90-AF и переводятся в строчные сдвигом второго байта
        // на +0x20; исключение Ё (D0 81) превращается в ё (D1 91).
        // Блок D1 80-9F (р-я, ё и расширенная кириллица) уже строчный.
        if (c == 0xD0 && str[i + 1]) {
            unsigned char c2 = (unsigned char)str[i + 1];
            if (c2 == 0x81) {                 // Ё -> ё
                str[i] = (char)0xD1;
                str[i + 1] = (char)0x91;
                i++;
            } else if (c2 >= 0x90 && c2 <= 0xAF) {  // А-Я -> а-я
                str[i + 1] = (char)(c2 + 0x20);
                i++;
            }
        }
    }
}

bool is_letter(char c) {
    unsigned char u = (unsigned char)c;
    return (u >= 'a' && u <= 'z') ||
           (u >= 'A' && u <= 'Z') ||
           // Кириллица в UTF-8 кодируется 2 байтами на символ,
           // поэтому сравниваем коды байтов:
           //   0xD0–0xD1 — ведущие байты всех кириллических символов
           //   0x90–0xAF — вторые байты заглавных А–П (0x90–0x9F) и Р–Я (0xA0–0xAF)
           //   0xB0–0xBF — вторые байты строчных а–п
           //   0x80–0x8F — вторые байты строчных р–я
           //   Ё (0xD0 0x81) и ё (0xD1 0x91) тоже попадают в эти диапазоны
           (u >= 0xD0 && u <= 0xD1) ||
           (u >= 0x90 && u <= 0xAF) ||
           (u >= 0xB0 && u <= 0xBF) ||
           (u >= 0x80 && u <= 0x8F);
}

void filter_chars(char* str) {
    if (!str) return;

    char* dst = str;
    char* src = str;
    int prev_cyr = 0;   // предыдущий байт --- ведущий байт кириллицы

    while (*src) {
        unsigned char u = (unsigned char)*src;
        int is_cyr_lead = (u == 0xD0 || u == 0xD1);
        int keep;

        if (is_cyr_lead) {
            // ведущий байт кириллицы (А-Я, а-я, Ё, ё)
            keep = 1;
        } else if (prev_cyr && u >= 0x80 && u <= 0xBF) {
            // второй байт кириллицы: буквой он считается только после
            // ведущего байта D0/D1, иначе в токен просачиваются вторые
            // байты кавычек «», тире и прочей пунктуации
            keep = 1;
        } else {
            keep = (u >= 'a' && u <= 'z') ||
                   (u >= 'A' && u <= 'Z') ||
                   u == ' ' || u == '-';
        }

        if (keep) {
            *dst = *src;
            dst++;
        }

        prev_cyr = is_cyr_lead;
        src++;
    }
    *dst = '\0';
}

char** split_str(const char* str, const char* delimiters, int* count) {
    if (!str || !delimiters || !count) return nullptr;
    
    
    *count = 0;
    const char* cursor = str;
    while (*cursor) {
        
        while (*cursor && strchr(delimiters, *cursor)) cursor++;
        
        if (!*cursor) break;
        
        
        (*count)++;
        
        
        while (*cursor && !strchr(delimiters, *cursor)) cursor++;
    }
    
    if (*count == 0) return nullptr;
    
    
    char** tokens = (char**)malloc(*count * sizeof(char*));
    if (!tokens) return nullptr;
    
    
    cursor = str;
    int word_idx = 0;
    while (*cursor) {
        
        while (*cursor && strchr(delimiters, *cursor)) cursor++;
        
        if (!*cursor) break;
        
        
        const char* word_begin = cursor;
        
        
        while (*cursor && !strchr(delimiters, *cursor)) cursor++;
        
        
        int word_len = cursor - word_begin;
        
        
        tokens[word_idx] = (char*)malloc(word_len + 1);
        if (!tokens[word_idx]) {
            
            for (int i = 0; i < word_idx; i++) {
                free(tokens[i]);
            }
            free(tokens);
            return nullptr;
        }
        
        
        strncpy(tokens[word_idx], word_begin, word_len);
        tokens[word_idx][word_len] = '\0';
        
        word_idx++;
    }
    
    return tokens;
}

void free_str_list(char** arr, int count) {
    if (!arr) return;
    
    for (int i = 0; i < count; i++) {
        free(arr[i]);
    }
    free(arr);
}

char* dup_str(const char* src) {
    if (!src) return nullptr;
    
    size_t len = strlen(src) + 1;
    char* dst = (char*)malloc(len);
    if (!dst) return nullptr;
    
    strcpy(dst, src);
    return dst;
}