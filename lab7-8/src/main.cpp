#include "../include/bool_index.h"
#include "../include/html_docs.h"
#include "../include/word_splitter.h"
#include "../include/strutil.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

void show_usage() {
    printf("Corpus Boolean Search System\n");
    printf("Usage:\n");
    printf("  build <corpus.jsonl | html_dir> <idx_path> - Build index from corpus\n");
    printf("  search <idx_path> <query>                 - Search in index\n");
    printf("  demo                                      - Run demo with test documents\n");
    printf("  stats                                     - Show document statistics\n");
}

void cmd_build(const char* src_path, const char* idx_path) {
    printf("Building index from corpus: %s\n", src_path);

    // корпус первой работы --- файлы docs.jsonl; каталог с HTML тоже принимается
    DocumentCollection docs;
    if (is_jsonl_name(src_path)) {
        docs = load_jsonl_docs(src_path);
    } else {
        docs = load_dir_docs(src_path);
    }
    printf("Loaded %d documents\n", docs.count);

    if (docs.count == 0) {
        printf("No documents found.\n");
        docs_free(&docs);
        return;
    }

    printf("\nDocument Statistics:\n");
    for (int i = 0; i < docs.count && i < 5; i++) {
        printf("  Doc %d: '%s' (%d words)\n",
               docs.documents[i].id,
               docs.documents[i].title,
               docs.documents[i].word_count);
    }

    BooleanIndex* index = (BooleanIndex*)calloc(1, sizeof(BooleanIndex));
    index_init(index, 100);
    index->total_docs = docs.count;

    printf("\nIndexing documents...\n");
    for (int i = 0; i < docs.count; i++) {
        Document* doc = &docs.documents[i];

        WordList tokens = split_words(doc->content);

        for (int j = 0; j < tokens.count; j++) {
            index_add(index, tokens.tokens[j], doc->id, j);
        }

        free_word_list(&tokens);

        if ((i + 1) % 1000 == 0 || i == docs.count - 1) {
            printf("  Indexed %d/%d documents...\n", i + 1, docs.count);
        }
    }

    printf("Index built. Total unique terms: %d\n", index->count);

    index_save(index, idx_path);
    printf("Index saved to: %s\n", idx_path);

    index_free(index);
    docs_free(&docs);
}

// ---------- разбор булева запроса ----------
//
// Грамматика (приоритет операторов: NOT > AND > OR):
//   or_expr  := and_expr ( OR and_expr )*
//   and_expr := not_expr ( [AND] not_expr )*    -- без оператора = AND
//   not_expr := NOT not_expr | primary
//   primary  := TERM | "PHRASE"
//
// Операторы распознаются в любом регистре (and/AND).

enum { TK_TERM, TK_PHRASE, TK_AND, TK_OR, TK_NOT };

typedef struct {
    int type;
    char* text;
} QueryToken;

typedef struct {
    QueryToken* tokens;
    int count;
    int pos;
    BooleanIndex* index;
} ParseCtx;

static void free_query_tokens(QueryToken* tokens, int count) {
    if (!tokens) return;
    for (int i = 0; i < count; i++) free(tokens[i].text);
    free(tokens);
}

static QueryToken* lex_query(const char* query, int* out_count) {
    *out_count = 0;
    if (!query) return nullptr;

    int capacity = 16;
    QueryToken* tokens = (QueryToken*)malloc(capacity * sizeof(QueryToken));
    if (!tokens) return nullptr;
    int count = 0;

    const char* p = query;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;

        if (count >= capacity) {
            capacity *= 2;
            QueryToken* grown = (QueryToken*)realloc(tokens, capacity * sizeof(QueryToken));
            if (!grown) { free_query_tokens(tokens, count); return nullptr; }
            tokens = grown;
        }

        if (*p == '"') {
            // фразовый литерал до закрывающей кавычки
            p++;
            const char* begin = p;
            while (*p && *p != '"') p++;
            int len = (int)(p - begin);
            if (*p == '"') p++;

            if (len == 0) continue;

            tokens[count].type = TK_PHRASE;
            tokens[count].text = (char*)malloc(len + 1);
            if (!tokens[count].text) break;
            strncpy(tokens[count].text, begin, len);
            tokens[count].text[len] = '\0';
            count++;
        } else {
            const char* begin = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '"') p++;
            int len = (int)(p - begin);

            tokens[count].text = (char*)malloc(len + 1);
            if (!tokens[count].text) break;
            strncpy(tokens[count].text, begin, len);
            tokens[count].text[len] = '\0';

            if (strcasecmp(tokens[count].text, "and") == 0) {
                tokens[count].type = TK_AND;
            } else if (strcasecmp(tokens[count].text, "or") == 0) {
                tokens[count].type = TK_OR;
            } else if (strcasecmp(tokens[count].text, "not") == 0) {
                tokens[count].type = TK_NOT;
            } else {
                tokens[count].type = TK_TERM;
            }
            count++;
        }
    }

    *out_count = count;
    if (count == 0) {
        free(tokens);
        return nullptr;
    }
    return tokens;
}

// OR: пустой операнд не влияет на результат
static int* or_results(int* left, int left_n, int* right, int right_n, int* out_count) {
    if (!left || left_n == 0) {
        free(left);
        *out_count = right_n;
        return right;
    }
    if (!right || right_n == 0) {
        free(right);
        *out_count = left_n;
        return left;
    }
    int* merged = union_ids(left, left_n, right, right_n, out_count);
    free(left);
    free(right);
    return merged;
}

static int* eval_primary(ParseCtx* ctx, int* out_count);
static int* eval_not(ParseCtx* ctx, int* out_count);
static int* eval_and(ParseCtx* ctx, int* out_count);
static int* eval_or(ParseCtx* ctx, int* out_count);

static int* eval_primary(ParseCtx* ctx, int* out_count) {
    *out_count = 0;

    if (ctx->pos >= ctx->count) return nullptr;
    QueryToken* token = &ctx->tokens[ctx->pos];

    if (token->type == TK_PHRASE) {
        ctx->pos++;
        return phrase_search(ctx->index, token->text, out_count);
    }

    if (token->type != TK_TERM) return nullptr;  // не операнд --- не потребляем

    ctx->pos++;

    // нормализация терма тем же токенизатором, что и при индексации
    WordList words = split_words(token->text);
    int* result = nullptr;

    if (words.count > 0) {
        TermEntry* term_entry = index_find(ctx->index, words.tokens[0]);
        if (term_entry && term_entry->doc_count > 0) {
            result = (int*)malloc(term_entry->doc_count * sizeof(int));
            if (result) {
                memcpy(result, term_entry->doc_ids, term_entry->doc_count * sizeof(int));
                *out_count = term_entry->doc_count;
            }
        }
    }

    free_word_list(&words);
    return result;
}

static int* eval_not(ParseCtx* ctx, int* out_count) {
    *out_count = 0;

    if (ctx->pos < ctx->count && ctx->tokens[ctx->pos].type == TK_NOT) {
        ctx->pos++;
        int operand_n = 0;
        int* operand = eval_not(ctx, &operand_n);
        int* result = complement_ids(operand, operand_n, ctx->index->total_docs, out_count);
        free(operand);
        return result;
    }

    return eval_primary(ctx, out_count);
}

static int* eval_and(ParseCtx* ctx, int* out_count) {
    int left_n = 0;
    int* left = eval_not(ctx, &left_n);

    while (ctx->pos < ctx->count && left) {
        int type = ctx->tokens[ctx->pos].type;
        if (type == TK_OR) break;
        if (type == TK_AND) ctx->pos++;

        int before = ctx->pos;
        int right_n = 0;
        int* right = eval_not(ctx, &right_n);

        if (ctx->pos == before) break;  // операнда нет --- выходим

        int merged_n = 0;
        int* merged = (right && right_n > 0)
                          ? intersect_ids(left, left_n, right, right_n, &merged_n)
                          : nullptr;
        free(left);
        free(right);
        left = merged;
        left_n = merged_n;
    }

    *out_count = left_n;
    return left;
}

static int* eval_or(ParseCtx* ctx, int* out_count) {
    int left_n = 0;
    int* left = eval_and(ctx, &left_n);

    while (ctx->pos < ctx->count && ctx->tokens[ctx->pos].type == TK_OR) {
        ctx->pos++;
        int right_n = 0;
        int* right = eval_and(ctx, &right_n);
        int merged_n = 0;
        int* merged = or_results(left, left_n, right, right_n, &merged_n);
        left = merged;
        left_n = merged_n;
    }

    *out_count = left_n;
    return left;
}

void cmd_search(const char* idx_path, const char* query) {
    printf("Searching for: '%s'\n", query);

    BooleanIndex* index = index_load(idx_path);
    if (!index) {
        printf("Cannot load index from: %s\n", idx_path);
        return;
    }

    printf("Index loaded. Total terms: %d, documents: %d\n",
           index->count, index->total_docs);

    int token_count = 0;
    QueryToken* tokens = lex_query(query, &token_count);

    if (!tokens) {
        printf("No valid search terms in query.\n");
        index_free(index);
        return;
    }

    ParseCtx ctx = {tokens, token_count, 0, index};
    int result_n = 0;
    int* result = eval_or(&ctx, &result_n);

    if (result && result_n > 0) {
        printf("Found %d documents\n", result_n);
        printf("Document IDs: ");
        for (int i = 0; i < result_n && i < 10; i++) {
            printf("%d ", result[i]);
        }
        if (result_n > 10) printf("...");
        printf("\n");
        free(result);
    } else {
        printf("No documents found\n");
    }

    free_query_tokens(tokens, token_count);
    index_free(index);
}
void cmd_stats() {
    printf("Corpus Document Statistics\n");
    printf("==========================\n\n");

    // как загрузчик разбирает строку docs.jsonl корпуса первой работы
    const char* jsonl_line =
        "{\"id\": 1, \"external_id\": \"1\", \"source\": \"stackoverflow\", "
        "\"title\": \"Как из скрипта на Питоне послать письмо с вложением?\", "
        "\"text\": \"Как из скрипта на Питоне послать письмо с вложением?. "
        "Нужен простейший пример посылки письма с вложением через внешний "
        "SMTP сервер, например, smtp.yandex.ru.\", "
        "\"meta\": {\"url\": \"https://ru.stackoverflow.com/questions/1\"}}";

    printf("Corpus line (docs.jsonl):\n");
    printf("-------------------------\n%s\n\n", jsonl_line);

    char* title = json_field(jsonl_line, "title");
    char* text = json_field(jsonl_line, "text");

    printf("Extracted Title:\n");
    printf("----------------\n%s\n\n", title);
    free(title);

    printf("Extracted Text (field \"text\"):\n");
    printf("-------------------------------\n%s\n\n", text);
    printf("Word Count: %d\n\n", count_words_in(text));
    free(text);

    // HTML-парсер остаётся страховкой для каталогов с HTML-файлами
    const char* test_html =
        "<!DOCTYPE html>\n"
        "<html>\n"
        "<head>\n"
        "    <title>Test Document &amp; Stats</title>\n"
        "    <style>body { color: #333; }</style>\n"
        "    <script>console.log('test');</script>\n"
        "</head>\n"
        "<body>\n"
        "    <h1>Search Analysis</h1>\n"
        "    <p>This is a <strong>test</strong> HTML document for &quot;search&quot;.</p>\n"
        "    <!-- This is a comment -->\n"
        "</body>\n"
        "</html>";

    printf("HTML fallback:\n");
    printf("--------------\n");
    char* html_title_str = html_title(test_html);
    printf("Title: %s\n", html_title_str);
    free(html_title_str);

    char* html_text_str = html_text(test_html);
    printf("Text: %s\n", html_text_str);
    printf("Word Count: %d\n", count_words_in(html_text_str));
    free(html_text_str);
}

void cmd_demo() {
    printf("=== Corpus Boolean Search Demo ===\n\n");

    // три документа в формате корпуса первой работы (docs.jsonl):
    // два вопроса ru.stackoverflow.com и статья Википедии
    const char* jsonl1 =
        "{\"id\": 1, \"source\": \"stackoverflow\", "
        "\"title\": \"Как из скрипта на Питоне послать письмо с вложением?\", "
        "\"text\": \"Как из скрипта на Питоне послать письмо с вложением?. "
        "Нужен простейший пример посылки письма с вложением через внешний "
        "SMTP сервер, например, smtp.yandex.ru.\"}";

    const char* jsonl2 =
        "{\"id\": 2, \"source\": \"stackoverflow\", "
        "\"title\": \"Как сохранить и восстановить базу данных PostgreSQL?\", "
        "\"text\": \"Как сохранить и восстановить базу данных PostgreSQL?. "
        "Например, имеется пользователь postgres, база base и доступ trust.\"}";

    const char* jsonl3 =
        "{\"id\": 3, \"source\": \"wiki\", "
        "\"title\": \"Литва\", "
        "\"text\": \"Литва --- государство в Северной Европе. Столица --- Вильнюс. "
        "Язык --- литовский. Население --- 2 895 058 человек.\"}";

    DocumentCollection docs;
    docs_init(&docs, 5);

    const char* lines[3] = {jsonl1, jsonl2, jsonl3};
    for (int i = 0; i < 3; i++) {
        Document doc = {};
        doc.id = i + 1;
        doc.filepath = dup_str("demo docs.jsonl");
        doc.title = json_field(lines[i], "title");
        doc.content = json_field(lines[i], "text");
        doc.original_html = dup_str("");
        doc.word_count = count_words_in(doc.content);
        docs_add(&docs, doc);
    }

    printf("Created %d test documents:\n", docs.count);
    for (int i = 0; i < docs.count; i++) {
        printf("  %d. %s (%d words)\n",
               docs.documents[i].id,
               docs.documents[i].title,
               docs.documents[i].word_count);
    }
    printf("\n");

    BooleanIndex* index = (BooleanIndex*)calloc(1, sizeof(BooleanIndex));
    index_init(index, 10);

    for (int i = 0; i < docs.count; i++) {
        Document* doc = &docs.documents[i];
        WordList tokens = split_words(doc->content);

        for (int j = 0; j < tokens.count; j++) {
            index_add(index, tokens.tokens[j], doc->id, j);
        }

        free_word_list(&tokens);
    }

    printf("Index created. Total unique terms: %d\n\n", index->count);

    printf("1. Search for 'postgres':\n");
    TermEntry* term = index_find(index, "postgres");
    if (term) {
        printf("   Found in %d documents: ", term->doc_count);
        for (int i = 0; i < term->doc_count; i++) {
            printf("%d ", term->doc_ids[i]);
        }
        printf("\n");
    }

    printf("\n2. Boolean AND search 'письмо AND smtp':\n");
    int and_found;
    int* and_docs = boolean_and(index, "письмо", "smtp", &and_found);
    if (and_docs) {
        printf("   Found %d documents: ", and_found);
        for (int i = 0; i < and_found; i++) {
            printf("%d ", and_docs[i]);
        }
        printf("\n");
        free(and_docs);
    }

    printf("\n3. Boolean OR search 'postgres OR литва':\n");
    int or_found;
    int* or_docs = boolean_or(index, "postgres", "литва", &or_found);
    if (or_docs) {
        printf("   Found %d documents: ", or_found);
        for (int i = 0; i < or_found; i++) {
            printf("%d ", or_docs[i]);
        }
        printf("\n");
        free(or_docs);
    }

    printf("\n4. Phrase search 'базу данных':\n");
    int phrase_found;
    int* phrase_docs = phrase_search(index, "базу данных", &phrase_found);
    if (phrase_docs) {
        printf("   Found %d documents: ", phrase_found);
        for (int i = 0; i < phrase_found; i++) {
            printf("%d ", phrase_docs[i]);
        }
        printf("\n");
        free(phrase_docs);
    }

    printf("\n5. Boolean NOT search 'NOT postgres':\n");
    int not_found;
    int* not_docs = boolean_not(index, "postgres", &docs, &not_found);
    if (not_docs) {
        printf("   Found %d documents: ", not_found);
        for (int i = 0; i < not_found; i++) {
            printf("%d ", not_docs[i]);
        }
        printf("\n");
        free(not_docs);
    }

    index_free(index);
    docs_free(&docs);

    printf("\n=== Demo completed ===\n");
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        show_usage();
        return 1;
    }
    
    if (strcmp(argv[1], "build") == 0 && argc == 4) {
        cmd_build(argv[2], argv[3]);
    } else if (strcmp(argv[1], "search") == 0 && argc == 4) {
        cmd_search(argv[2], argv[3]);
    } else if (strcmp(argv[1], "demo") == 0) {
        cmd_demo();
    } else if (strcmp(argv[1], "stats") == 0) {
        cmd_stats();
    } else {
        show_usage();
        return 1;
    }
    
    return 0;
}