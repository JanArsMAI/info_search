#ifndef STRUTIL_H
#define STRUTIL_H

#include <cstring>
#include <cctype>

void to_lower(char* str);

bool is_letter(char c);

void filter_chars(char* str);

char** split_str(const char* str, const char* delimiters, int* count);

void free_str_list(char** arr, int count);

char* dup_str(const char* src);

#endif