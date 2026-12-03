#ifndef HTML_DOCS_H
#define HTML_DOCS_H


typedef struct {
    int id;
    char* title;
    char* content;      
    char* original_html; 
    char* filepath;
    int word_count;
} Document;


typedef struct {
    Document* documents;
    int count;
    int capacity;
} DocumentCollection;


void docs_init(DocumentCollection* docs, int initial_capacity);

void docs_add(DocumentCollection* docs, Document doc);

DocumentCollection load_dir_docs(const char* dir_path);

DocumentCollection load_jsonl_docs(const char* filepath);

char* json_field(const char* line, const char* field);

int is_jsonl_name(const char* filename);

void docs_free(DocumentCollection* docs);

Document parse_doc(const char* filepath, int doc_id);

char* html_text(const char* html);

char* html_title(const char* html);

char* remove_tags(const char* html);

char* unescape_entities(const char* str);

int is_html_name(const char* filename);

int count_words_in(const char* text);

#endif