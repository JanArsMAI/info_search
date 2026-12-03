#include "../include/word_splitter.h"
#include "../include/strutil.h"
#include <cstdlib>
#include <cstring>


static const char* STOPWORD_TABLE[] = {
    "the", "and", "to", "of", "in", "for", "on", "with", "at", "by",
    "это", "и", "в", "на", "с", "по", "о", "у", "за", "из",
    "a", "an", "or", "but", "is", "are", "was", "were",
    "я", "ты", "он", "она", "оно", "мы", "вы", "они"
};

static const int STOPWORD_TABLE_LEN = sizeof(STOPWORD_TABLE) / sizeof(STOPWORD_TABLE[0]);

bool is_stopword(const char* word) {
    for (int i = 0; i < STOPWORD_TABLE_LEN; i++) {
        if (strcmp(word, STOPWORD_TABLE[i]) == 0) {
            return true;
        }
    }
    return false;
}

WordList split_words(const char* text) {
    WordList result = {nullptr, 0};
    
    if (!text) return result;
    
    
    char* text_dup = dup_str(text);
    if (!text_dup) return result;
    
    
    filter_chars(text_dup);
    to_lower(text_dup);
    
    
    const char* delimiters = " \t\n\r";
    int words_n = 0;
    char** tokens = split_str(text_dup, delimiters, &words_n);
    
    free(text_dup);
    
    if (!tokens || words_n == 0) {
        return result;
    }
    
    
    char** kept_words = (char**)malloc(words_n * sizeof(char*));
    if (!kept_words) {
        free_str_list(tokens, words_n);
        return result;
    }
    
    int kept_count = 0;
    for (int i = 0; i < words_n; i++) {
        if (tokens[i] && strlen(tokens[i]) > 1) { 
            kept_words[kept_count] = dup_str(tokens[i]);
            kept_count++;
        }
    }
    
    
    free_str_list(tokens, words_n);
    
    if (kept_count == 0) {
        free(kept_words);
        return result;
    }
    
    
    char** trimmed_words = (char**)realloc(kept_words, kept_count * sizeof(char*));
    if (!trimmed_words) {
        free_str_list(kept_words, kept_count);
        return result;
    }
    
    result.tokens = trimmed_words;
    result.count = kept_count;
    
    return result;
}

void free_word_list(WordList* tokens) {
    if (!tokens || !tokens->tokens) return;
    
    free_str_list(tokens->tokens, tokens->count);
    tokens->tokens = nullptr;
    tokens->count = 0;
}

WordList drop_stop_words(WordList* tokens) {
    WordList result = {nullptr, 0};
    
    if (!tokens || !tokens->tokens || tokens->count == 0) {
        return result;
    }
    
    
    char** kept_words = (char**)malloc(tokens->count * sizeof(char*));
    if (!kept_words) return result;
    
    int kept_count = 0;
    for (int i = 0; i < tokens->count; i++) {
        if (!is_stopword(tokens->tokens[i])) {
            kept_words[kept_count] = dup_str(tokens->tokens[i]);
            kept_count++;
        }
    }
    
    if (kept_count == 0) {
        free(kept_words);
        return result;
    }
    
    
    char** trimmed_words = (char**)realloc(kept_words, kept_count * sizeof(char*));
    if (!trimmed_words) {
        free_str_list(kept_words, kept_count);
        return result;
    }
    
    result.tokens = trimmed_words;
    result.count = kept_count;
    
    return result;
}