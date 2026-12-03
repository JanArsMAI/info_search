#include "../include/html_docs.h"
#include "../include/strutil.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>

#ifdef _WIN32
    #include <direct.h>
    #define mkdir _mkdir
#else
    #include <sys/stat.h>
    #include <dirent.h>
#endif

void docs_init(DocumentCollection* docs, int initial_capacity) {
    docs->documents = (Document*)malloc(initial_capacity * sizeof(Document));
    docs->count = 0;
    docs->capacity = initial_capacity;
    
    for (int i = 0; i < initial_capacity; i++) {
        docs->documents[i].id = 0;
        docs->documents[i].title = nullptr;
        docs->documents[i].content = nullptr;
        docs->documents[i].original_html = nullptr;
        docs->documents[i].filepath = nullptr;
        docs->documents[i].word_count = 0;
    }
}

void docs_add(DocumentCollection* docs, Document doc) {
    if (!docs) return;
    
    
    if (docs->count >= docs->capacity) {
        int grown_cap = docs->capacity * 2;
        Document* new_docs = (Document*)realloc(docs->documents, grown_cap * sizeof(Document));
        if (!new_docs) return;
        
        docs->documents = new_docs;
        docs->capacity = grown_cap;
    }
    
    
    docs->documents[docs->count] = doc;
    docs->count++;
}

char* slurp_file(const char* filepath) {
    FILE* file = fopen(filepath, "rb");
    if (!file) return nullptr;
    
    
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    
    char* content = (char*)malloc(file_size + 1);
    if (!content) {
        fclose(file);
        return nullptr;
    }
    
    
    size_t read_bytes = fread(content, 1, file_size, file);
    content[read_bytes] = '\0';
    
    fclose(file);
    return content;
}

char* unescape_entities(const char* str) {
    if (!str) return nullptr;
    
    int len = strlen(str);
    char* result = (char*)malloc(len + 1);
    if (!result) return nullptr;
    
    char* dst = result;
    const char* src = str;
    
    while (*src) {
        if (*src == '&') {
            
            if (strncmp(src, "&lt;", 4) == 0) {
                *dst++ = '<';
                src += 4;
            } else if (strncmp(src, "&gt;", 4) == 0) {
                *dst++ = '>';
                src += 4;
            } else if (strncmp(src, "&amp;", 5) == 0) {
                *dst++ = '&';
                src += 5;
            } else if (strncmp(src, "&quot;", 6) == 0) {
                *dst++ = '"';
                src += 6;
            } else if (strncmp(src, "&#39;", 5) == 0 || strncmp(src, "&apos;", 6) == 0) {
                *dst++ = '\'';
                src += (*src == '&' && src[1] == '#' && src[2] == '3' && src[3] == '9') ? 5 : 6;
            } else if (strncmp(src, "&nbsp;", 6) == 0) {
                *dst++ = ' ';
                src += 6;
            } else {
                *dst++ = *src++;
            }
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
    
    return result;
}

char* remove_tags(const char* html) {
    if (!html) return nullptr;
    
    int len = strlen(html);
    char* result = (char*)malloc(len + 1);
    if (!result) return nullptr;
    
    char* dst = result;
    const char* src = html;
    int in_tag = 0;
    int in_script = 0;
    int in_style = 0;
    int in_comment = 0;
    int prev_space = 0;
    
    while (*src) {
        
        if (!in_comment && strncmp(src, "<!--", 4) == 0) {
            in_comment = 1;
            src += 4;
            continue;
        }
        
        
        if (in_comment && strncmp(src, "-->", 3) == 0) {
            in_comment = 0;
            src += 3;
            continue;
        }
        
        if (!in_comment) {
            
            if (*src == '<') {
                
                if (strncmp(src, "<script", 7) == 0) {
                    in_script = 1;
                } else if (strncmp(src, "<style", 6) == 0) {
                    in_style = 1;
                } else if (strncmp(src, "<!", 2) == 0) {
                    
                    in_tag = 1;
                }
                
                in_tag = 1;
                src++;
                continue;
            }
            
            
            if (*src == '>') {
                in_tag = 0;
                
                
                if (in_script && *(src-1) == 't' && *(src-2) == 'p' && *(src-3) == 'i' && 
                    *(src-4) == 'r' && *(src-5) == 'c' && *(src-6) == 's' && *(src-7) == '/') {
                    in_script = 0;
                } else if (in_style && *(src-1) == 'e' && *(src-2) == 'l' && *(src-3) == 'y' && 
                          *(src-4) == 't' && *(src-5) == 's' && *(src-6) == '/') {
                    in_style = 0;
                }
                
                src++;
                continue;
            }
            
            
            if (!in_tag && !in_script && !in_style) {
                
                if (isspace((unsigned char)*src)) {
                    if (!prev_space) {
                        *dst++ = ' ';
                        prev_space = 1;
                    }
                } else {
                    *dst++ = *src;
                    prev_space = 0;
                }
            }
        }
        
        src++;
    }
    
    *dst = '\0';
    
    
    char* start = result;
    while (*start && isspace((unsigned char)*start)) start++;
    
    char* end = result + strlen(result) - 1;
    while (end > start && isspace((unsigned char)*end)) end--;
    
    *(end + 1) = '\0';
    
    
    char* cleaned = dup_str(start);
    free(result);
    
    return cleaned;
}

char* html_title(const char* html) {
    if (!html) return dup_str("Untitled");
    
    
    const char* title_start = strstr(html, "<title>");
    if (!title_start) {
        
        title_start = strstr(html, "<title ");
        if (title_start) {
            title_start = strchr(title_start, '>');
            if (title_start) title_start++;
        }
    } else {
        title_start += 7; 
    }
    
    if (title_start) {
        const char* title_end = strstr(title_start, "</title>");
        if (title_end) {
            int title_len = title_end - title_start;
            char* title = (char*)malloc(title_len + 1);
            if (title) {
                strncpy(title, title_start, title_len);
                title[title_len] = '\0';
                
                
                char* decoded = unescape_entities(title);
                free(title);
                
                return decoded ? decoded : dup_str("Untitled");
            }
        }
    }
    
    return dup_str("Untitled");
}

char* html_text(const char* html) {
    if (!html) return dup_str("");
    
    
    char* stripped = remove_tags(html);
    if (!stripped) return dup_str("");
    
    
    char* decoded = unescape_entities(stripped);
    free(stripped);
    
    if (!decoded) return dup_str("");
    
    
    char* result = decoded;
    
    
    char* dst = result;
    int prev_space = 0;
    
    for (const char* src = result; *src; src++) {
        if (isspace((unsigned char)*src)) {
            if (!prev_space) {
                *dst++ = ' ';
                prev_space = 1;
            }
        } else {
            *dst++ = *src;
            prev_space = 0;
        }
    }
    *dst = '\0';
    
    return result;
}

int is_html_name(const char* filename) {
    if (!filename) return 0;
    
    const char* dot = strrchr(filename, '.');
    if (!dot) return 0;
    
    return (strcmp(dot, ".html") == 0 || 
            strcmp(dot, ".htm") == 0 ||
            strcmp(dot, ".HTML") == 0 ||
            strcmp(dot, ".HTM") == 0);
}

int is_jsonl_name(const char* filename) {
    if (!filename) return 0;

    size_t len = strlen(filename);
    return len >= 6 && strcmp(filename + len - 6, ".jsonl") == 0;
}

// Извлечение строкового поля из строки JSON (docs.jsonl корпуса первой
// работы): ищется вхождение "field": " , после чего символы копируются
// до закрывающей кавычки с раскрытием JSON-экранирования
// (\" \\ \n \t \r \uXXXX). Полноценный парсер не нужен: структура
// строки фиксирована.
char* json_field(const char* line, const char* field) {
    if (!line || !field) return nullptr;

    char needle[128];
    snprintf(needle, sizeof(needle), "\"%s\": \"", field);

    const char* pos = strstr(line, needle);
    if (!pos) return nullptr;
    pos += strlen(needle);

    char* result = (char*)malloc(strlen(pos) + 1);
    if (!result) return nullptr;
    char* dst = result;

    while (*pos) {
        if (*pos == '\\' && pos[1]) {
            char n = pos[1];
            if (n == 'n' || n == 't' || n == 'r') {
                *dst++ = ' ';
            } else if (n == 'u') {
                pos += 4;              // \uXXXX: контрольные символы
            } else {
                *dst++ = n;            // \" \\ \/ и прочее
            }
            pos += 2;
        } else if (*pos == '"') {
            break;
        } else {
            *dst++ = *pos++;
        }
    }
    *dst = '\0';

    return result;
}

// Корпус первой работы --- файлы docs.jsonl (JSON Lines): одна строка ---
// один документ с заголовком в поле "title" и очищенным текстом в "text".
// Сырая строка JSON не хранится (экономия памяти), HTML-парсер остаётся
// страховкой для каталогов с настоящими HTML-файлами.
DocumentCollection load_jsonl_docs(const char* filepath) {
    DocumentCollection docs;
    docs_init(&docs, 1000);

    FILE* file = fopen(filepath, "r");
    if (!file) {
        printf("Cannot open corpus file: %s\n", filepath);
        return docs;
    }

    // строки бывают длинными: статьи Википедии --- сотни килобайт
    size_t buf_cap = 2 * 1024 * 1024;
    char* line = (char*)malloc(buf_cap);
    if (!line) {
        fclose(file);
        return docs;
    }

    int doc_id = 1;

    while (fgets(line, (int)buf_cap, file)) {
        char* title = json_field(line, "title");
        char* text = json_field(line, "text");

        if (!text) {
            free(title);
            continue;
        }

        Document doc = {};
        doc.id = doc_id;
        doc.filepath = dup_str(filepath);
        doc.title = title ? title : dup_str("Untitled");
        doc.content = text;
        doc.original_html = dup_str("");
        doc.word_count = count_words_in(text);
        docs_add(&docs, doc);
        doc_id++;

        if (doc_id % 1000 == 0) {
            printf("  Loaded %d documents...\n", doc_id - 1);
        }
    }

    free(line);
    fclose(file);
    printf("Loaded %d documents from %s\n", docs.count, filepath);
    return docs;
}

int count_words_in(const char* text) {
    if (!text || !*text) return 0;
    
    int count = 0;
    int in_word = 0;
    
    for (const char* p = text; *p; p++) {
        if (isspace((unsigned char)*p)) {
            in_word = 0;
        } else if (!in_word) {
            in_word = 1;
            count++;
        }
    }
    
    return count;
}

Document parse_doc(const char* filepath, int doc_id) {
    Document doc = {};
    doc.id = doc_id;
    doc.filepath = dup_str(filepath);
    
    
    char* raw_html = slurp_file(filepath);
    if (!raw_html) {
        doc.title = dup_str("Untitled");
        doc.content = dup_str("");
        doc.original_html = dup_str("");
        doc.word_count = 0;
        return doc;
    }
    
    doc.original_html = dup_str(raw_html);
    
    
    doc.title = html_title(raw_html);
    
    
    doc.content = html_text(raw_html);
    
    
    doc.word_count = count_words_in(doc.content);
    
    free(raw_html);
    return doc;
}

#ifndef _WIN32

DocumentCollection load_dir_docs(const char* dir_path) {
    DocumentCollection docs;
    docs_init(&docs, 10);
    
    DIR* dir = opendir(dir_path);
    if (!dir) {
        printf("Cannot open directory: %s\n", dir_path);
        return docs;
    }
    
    struct dirent* dir_ent;
    int doc_id = 1;
    
    while ((dir_ent = readdir(dir)) != nullptr) {
        
        if (strcmp(dir_ent->d_name, ".") == 0 || strcmp(dir_ent->d_name, "..") == 0) {
            continue;
        }
        
        
        char path_buf[1024];
        snprintf(path_buf, sizeof(path_buf), "%s/%s", dir_path, dir_ent->d_name);
        
        
        if (is_html_name(dir_ent->d_name)) {
            printf("Processing HTML file: %s\n", dir_ent->d_name);
            Document doc = parse_doc(path_buf, doc_id);
            docs_add(&docs, doc);
            doc_id++;
        }
    }
    
    closedir(dir);
    printf("Loaded %d HTML documents\n", docs.count);
    return docs;
}
#else

DocumentCollection load_dir_docs(const char* dir_path) {
    DocumentCollection docs;
    docs_init(&docs, 10);
    
    printf("Directory loading for HTML files...\n");
    
    
    
    printf("Creating test HTML documents...\n");
    
    
    const char* html1 = "<!DOCTYPE html>\n"
                       "<html>\n"
                       "<head><title>Music Document 1</title></head>\n"
                       "<body>\n"
                       "<h1>Back in Black - AC/DC</h1>\n"
                       "<div class=\"lyrics\">Back in black I hit the sack\n"
                       "I've been too long I'm glad to be back</div>\n"
                       "<p>Genre: Rock</p>\n"
                       "</body>\n"
                       "</html>";
    
    Document doc1;
    doc1.id = 1;
    doc1.filepath = dup_str("test1.html");
    doc1.original_html = dup_str(html1);
    doc1.title = html_title(html1);
    doc1.content = html_text(html1);
    doc1.word_count = count_words_in(doc1.content);
    docs_add(&docs, doc1);
    
    
    const char* html2 = "<!DOCTYPE html>\n"
                       "<html lang=\"ru\">\n"
                       "<head><title>Музыкальный документ 2</title></head>\n"
                       "<body>\n"
                       "<h1>Bohemian Rhapsody - Queen</h1>\n"
                       "<div>Легендарная песня группы Queen</div>\n"
                       <p>Жанр: Рок, Прогрессив-рок</p>\n"
                       "</body>\n"
                       "</html>";
    
    Document doc2;
    doc2.id = 2;
    doc2.filepath = dup_str("test2.html");
    doc2.original_html = dup_str(html2);
    doc2.title = html_title(html2);
    doc2.content = html_text(html2);
    doc2.word_count = count_words_in(doc2.content);
    docs_add(&docs, doc2);
    
    return docs;
}
#endif

void docs_free(DocumentCollection* docs) {
    if (!docs) return;
    
    for (int i = 0; i < docs->count; i++) {
        free(docs->documents[i].title);
        free(docs->documents[i].content);
        free(docs->documents[i].original_html);
        free(docs->documents[i].filepath);
    }
    
    free(docs->documents);
    docs->documents = nullptr;
    docs->count = 0;
    docs->capacity = 0;
}