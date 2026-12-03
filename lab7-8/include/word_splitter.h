#ifndef WORD_SPLITTER_H
#define WORD_SPLITTER_H


typedef struct {
    char** tokens;
    int count;
} WordList;


WordList split_words(const char* text);


void free_word_list(WordList* tokens);


WordList drop_stop_words(WordList* tokens);

#endif