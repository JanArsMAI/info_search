// Юнит-тесты токенайзера и стеммера  (lab3-5).
//
// Методика --- как в SearchEngine/Lab_4&&3_Boolean_Index&&Search/tests:
// самописные ASSERT-макросы без внешних фреймворков, счётчики тестов и
// ассертов, ненулевой код возврата при первом же провале.
//
// Тестируется публичный интерфейс CorpusTokenizer (split_tokens,
// stem_word): приватные хелперы (to_utf8_lower, tidy_token, is_noise,
// html_to_plain) проверяются через него.
//
// text_analyzer.cpp --- один файл без заголовков, поэтому он целиком
// включается сюда; его main переименовывается макросом, чтобы не
// конфликтовать с main тестов. Сам text_analyzer.cpp не меняется.

#define main text_analyzer_main
#include "../text_analyzer.cpp"
#undef main

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

static int g_tests = 0;
static int g_asserts = 0;

#define ASSERT_TRUE(x) do { \
  g_asserts++; \
  if (!(x)) { \
    std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ \
              << " ASSERT_TRUE(" #x ")\n"; \
    return 1; \
  } \
} while (0)

#define ASSERT_STR_EQ(actual, expected) do { \
  g_asserts++; \
  const std::string& _a = (actual); \
  const std::string& _e = (expected); \
  if (_a != _e) { \
    std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ \
              << " ASSERT_STR_EQ(\"" << _a << "\", \"" << _e << "\")\n"; \
    return 1; \
  } \
} while (0)

#define ASSERT_VEC_EQ(vec, il) do { \
  g_asserts++; \
  const std::vector<std::string>& _v = (vec); \
  std::vector<std::string> _expected = (il); \
  if (_v.size() != _expected.size()) { \
    std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ \
              << " Size mismatch: " << _v.size() \
              << " != " << _expected.size() << "\n"; \
    return 1; \
  } \
  for (size_t _i = 0; _i < _v.size(); ++_i) { \
    if (_v[_i] != _expected[_i]) { \
      std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ \
                << " Mismatch at " << _i << ": \"" << _v[_i] \
                << "\" != \"" << _expected[_i] << "\"\n"; \
      return 1; \
    } \
  } \
} while (0)

// --- Токенизация -----------------------------------------------------------

// Нормализация регистра: Е/Ж -> е/ж, Ё -> ё (политика --- ё сохраняется).
static int test_normalization() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("Ёж ёж ЕЖ", false, false),
                (std::vector<std::string>{"ёж", "ёж", "еж"}));
  return 0;
}

// Заглавные Р-Я (U+0420-U+042F): должны опускаться в р-я (U+0440-U+044F).
// Ловит баг to_utf8_lower: D0 A0-AF превращалось в невалидный D0 C0-DF.
static int test_upper_r_to_ya() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("Текст Тайга", false, false),
                (std::vector<std::string>{"текст", "тайга"}));
  ASSERT_VEC_EQ(tok.split_tokens("Россия Ялта", false, false),
                (std::vector<std::string>{"россия", "ялта"}));
  return 0;
}

// ASCII-пунктуация --- границы токенов.
static int test_separators_ascii() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("Привет, мир! Как дела?", false, false),
                (std::vector<std::string>{"привет", "мир", "как", "дела"}));
  return 0;
}

// UTF-8-разделители: кавычки «», тире --- тоже границы токенов.
static int test_separators_utf8() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("«ёлка» — дерево", false, false),
                (std::vector<std::string>{"ёлка", "дерево"}));
  return 0;
}

// Дефис --- разделитель: «какой-то» -> «какой» + «то».
static int test_hyphen_splits() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("какой-то вариант", false, false),
                (std::vector<std::string>{"какой", "то", "вариант"}));
  return 0;
}

// Стоп-слова: с removeStopWords=true отбрасываются, без --- сохраняются.
static int test_stop_words() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("и на в базе", true, false),
                (std::vector<std::string>{"базе"}));
  ASSERT_VEC_EQ(tok.split_tokens("и на в базе", false, false),
                (std::vector<std::string>{"и", "на", "в", "базе"}));
  return 0;
}

// Числа: «слово123» --- один токен; чистое число длиннее 4 цифр отбрасывается.
static int test_digits() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("слово123 и 45678", false, false),
                (std::vector<std::string>{"слово123", "и"}));
  return 0;
}

// Однобуквенные токены: остаются только «a», «i», «я»; прочие отбрасываются.
static int test_short_tokens() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(tok.split_tokens("a я z", false, false),
                (std::vector<std::string>{"a", "я"}));
  return 0;
}

// Пустая строка --- ноль токенов.
static int test_empty_input() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_TRUE(tok.split_tokens("", false, false).empty());
  return 0;
}

// HTML-путь: при наличии <html>/<body> теги снимаются, &amp; -> &.
static int test_html_extraction() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_VEC_EQ(
      tok.split_tokens("<html><body><p>Text &amp; more</p></body></html>",
                       false, true),
      (std::vector<std::string>{"text", "more"}));
  return 0;
}

// --- Стеммер Портера -------------------------------------------------------

// Английские словоформы: классические примеры Портера
// (ожидания сверены с фактическим выводом porter.stem).
static int test_stemmer_porter() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_STR_EQ(tok.stem_word("dance"), "danc");
  ASSERT_STR_EQ(tok.stem_word("danced"), "danc");
  ASSERT_STR_EQ(tok.stem_word("dancing"), "danc");
  ASSERT_STR_EQ(tok.stem_word("runs"), "run");
  ASSERT_STR_EQ(tok.stem_word("running"), "run");
  ASSERT_STR_EQ(tok.stem_word("caresses"), "caress");
  ASSERT_STR_EQ(tok.stem_word("ponies"), "poni");
  ASSERT_STR_EQ(tok.stem_word("agreed"), "agre");
  ASSERT_STR_EQ(tok.stem_word("hopping"), "hop");
  ASSERT_STR_EQ(tok.stem_word("tanned"), "tan");
  ASSERT_STR_EQ(tok.stem_word("filing"), "file");
  ASSERT_STR_EQ(tok.stem_word("sky"), "sky");
  return 0;
}

// --- Стеммер Snowball Russian (кириллица) ------------------------------

// Словоформы схлопываются в общий стем. Ожидания --- по официальному
// вокабуляру snowballstem.org (важность -> важност, но безопасность ->
// безопасн: ость по разные стороны от R2) и трассировке алгоритма.
static int test_stemmer_russian() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_STR_EQ(tok.stem_word("важный"), "важн");
  ASSERT_STR_EQ(tok.stem_word("важная"), "важн");
  ASSERT_STR_EQ(tok.stem_word("важнейшие"), "важн");
  ASSERT_STR_EQ(tok.stem_word("важность"), "важност");
  ASSERT_STR_EQ(tok.stem_word("важностью"), "важност");
  ASSERT_STR_EQ(tok.stem_word("вагона"), "вагон");
  ASSERT_STR_EQ(tok.stem_word("вагонов"), "вагон");
  ASSERT_STR_EQ(tok.stem_word("валялась"), "валя");
  ASSERT_STR_EQ(tok.stem_word("валил"), "вал");
  ASSERT_STR_EQ(tok.stem_word("падающего"), "пада");
  ASSERT_STR_EQ(tok.stem_word("павлиньи"), "павлин");
  ASSERT_STR_EQ(tok.stem_word("безопасность"), "безопасн");
  ASSERT_STR_EQ(tok.stem_word("вам"), "вам");  // окончание вне RV
  ASSERT_STR_EQ(tok.stem_word("ёлка"), "елк"); // ё -> е
  return 0;
}

// Смешанный токен (кириллица + цифры) стеммер не трогает.
static int test_stemmer_mixed_passthrough() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_STR_EQ(tok.stem_word("слово123"), "слово123");
  return 0;
}

// Токены короче 3 символов стеммер не трогает.
static int test_stemmer_short_words() {
  g_tests++;
  CorpusTokenizer tok;
  ASSERT_STR_EQ(tok.stem_word("is"), "is");
  ASSERT_STR_EQ(tok.stem_word("go"), "go");
  return 0;
}

int main() {
  if (int rc = test_normalization())            return rc;
  if (int rc = test_upper_r_to_ya())            return rc;
  if (int rc = test_separators_ascii())         return rc;
  if (int rc = test_separators_utf8())          return rc;
  if (int rc = test_hyphen_splits())            return rc;
  if (int rc = test_stop_words())               return rc;
  if (int rc = test_digits())                   return rc;
  if (int rc = test_short_tokens())             return rc;
  if (int rc = test_empty_input())              return rc;
  if (int rc = test_html_extraction())          return rc;
  if (int rc = test_stemmer_porter()) return rc;
  if (int rc = test_stemmer_russian()) return rc;
  if (int rc = test_stemmer_mixed_passthrough()) return rc;
  if (int rc = test_stemmer_short_words()) return rc;

  std::cout << "[unit_tests] ALL TESTS PASSED (" << g_tests
            << " tests, " << g_asserts << " assertions)\n";
  return 0;
}
