#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_map>
#include <dirent.h>
#include <sys/stat.h>

class PorterStemCore {
private:
    std::string buf;
    int tail = 0;
    int mark = 0;

    bool is_cons(int i) const {
        switch (buf[i]) {
            case 'a': case 'e': case 'i': case 'o': case 'u':
                return false;
            case 'y':
                return i == 0 ? true : !is_cons(i - 1);
            default:
                return true;
        }
    }

    int measure() const {
        int n = 0;
        int i = 0;
        while (true) {
            if (i > mark) return n;
            if (!is_cons(i)) break;
            i++;
        }
        i++;
        while (true) {
            while (true) {
                if (i > mark) return n;
                if (is_cons(i)) break;
                i++;
            }
            i++;
            n++;
            while (true) {
                if (i > mark) return n;
                if (!is_cons(i)) break;
                i++;
            }
            i++;
        }
    }

    bool ends_with(const std::string& s) {
        if (s.size() > static_cast<size_t>(tail + 1)) return false;
        if (buf.compare(tail + 1 - s.size(), s.size(), s) != 0) return false;
        mark = tail - static_cast<int>(s.size());
        return true;
    }

    void set_tail(const std::string& s) {
        buf.resize(mark + 1);
        buf += s;
        tail = mark + static_cast<int>(s.size());
    }

    void put_if(const std::string& s) {
        if (measure() > 0) set_tail(s);
    }

    bool stem_has_vowel() const {
        for (int i = 0; i <= mark; i++)
            if (!is_cons(i)) return true;
        return false;
    }

    bool is_double_cons(int i) const {
        if (i < 1) return false;
        if (buf[i] != buf[i - 1]) return false;
        return is_cons(i);
    }

    bool cvc_end(int i) const {
        if (i < 2 || !is_cons(i) || is_cons(i - 1) || !is_cons(i - 2)) return false;
        int ch = buf[i];
        if (ch == 'w' || ch == 'x' || ch == 'y') return false;
        return true;
    }

    void step1ab() {
        if (buf[tail] == 's') {
            if (ends_with("sses")) tail -= 2;
            else if (ends_with("ies")) set_tail("i");
            else if (buf[tail - 1] != 's') tail--;
        }
        if (ends_with("eed")) {
            if (measure() > 0) tail--;
        } else if ((ends_with("ed") || ends_with("ing")) && stem_has_vowel()) {
            tail = mark;
            if (ends_with("at")) set_tail("ate");
            else if (ends_with("bl")) set_tail("ble");
            else if (ends_with("iz")) set_tail("ize");
            else if (is_double_cons(tail) && buf[tail] != 'l' && buf[tail] != 's' && buf[tail] != 'z') tail--;
            else if (measure() == 1 && cvc_end(tail)) set_tail("e");
        }
    }

    void step1c() {
        if (ends_with("y") && stem_has_vowel()) buf[tail] = 'i';
    }

    void step2() {
        if (tail < 1) return;
        switch (buf[tail - 1]) {
            case 'a':
                if (ends_with("ational")) put_if("ate");
                else if (ends_with("tional")) put_if("tion");
                break;
            case 'c':
                if (ends_with("enci")) put_if("ence");
                else if (ends_with("anci")) put_if("ance");
                break;
            case 'e':
                if (ends_with("izer")) put_if("ize");
                break;
            case 'l':
                if (ends_with("bli")) put_if("ble");
                else if (ends_with("alli")) put_if("al");
                else if (ends_with("entli")) put_if("ent");
                else if (ends_with("eli")) put_if("e");
                else if (ends_with("ousli")) put_if("ous");
                break;
            case 'o':
                if (ends_with("ization")) put_if("ize");
                else if (ends_with("ation")) put_if("ate");
                else if (ends_with("ator")) put_if("ate");
                break;
            case 's':
                if (ends_with("alism")) put_if("al");
                else if (ends_with("iveness")) put_if("ive");
                else if (ends_with("fulness")) put_if("ful");
                else if (ends_with("ousness")) put_if("ous");
                break;
            case 't':
                if (ends_with("aliti")) put_if("al");
                else if (ends_with("iviti")) put_if("ive");
                else if (ends_with("biliti")) put_if("ble");
                break;
            case 'g':
                if (ends_with("logi")) put_if("log");
                break;
        }
    }

    void step3() {
        switch (buf[tail]) {
            case 'e':
                if (ends_with("icate")) put_if("ic");
                else if (ends_with("ative")) put_if("");
                else if (ends_with("alize")) put_if("al");
                break;
            case 'i':
                if (ends_with("iciti")) put_if("ic");
                break;
            case 'l':
                if (ends_with("ical")) put_if("ic");
                else if (ends_with("ful")) put_if("");
                break;
            case 's':
                if (ends_with("ness")) put_if("");
                break;
        }
    }

    void step4() {
        bool matched = false;
        switch (buf[tail]) {
            case 'a': matched = ends_with("al"); break;
            case 'c': matched = ends_with("ance") || ends_with("ence"); break;
            case 'e': matched = ends_with("er"); break;
            case 'i': matched = ends_with("ic"); break;
            case 'l': matched = ends_with("able") || ends_with("ible"); break;
            case 'n':
                matched = ends_with("ant") || ends_with("ement") ||
                          ends_with("ment") || ends_with("ent");
                break;
            case 'o':
                matched = ends_with("ion") && mark >= 0 && (buf[mark] == 's' || buf[mark] == 't');
                if (!matched) matched = ends_with("ou");
                break;
            case 's': matched = ends_with("ism"); break;
            case 't': matched = ends_with("ate") || ends_with("iti"); break;
            case 'u': matched = ends_with("ous"); break;
            case 'v': matched = ends_with("ive"); break;
            case 'z': matched = ends_with("ize"); break;
            default: return;
        }
        if (matched && measure() > 1) tail = mark;
    }

    void step5() {
        mark = tail;
        if (buf[tail] == 'e') {
            int a = measure();
            if (a > 1 || (a == 1 && !cvc_end(tail - 1))) tail--;
        }
        if (buf[tail] == 'l' && is_double_cons(tail) && measure() > 1) tail--;
    }

public:
    std::string stem(const std::string& word) {
        buf = word;
        tail = static_cast<int>(buf.size()) - 1;
        if (tail <= 1) return buf;
        step1ab();
        step1c();
        step2();
        step3();
        step4();
        step5();
        return buf.substr(0, tail + 1);
    }
};

// Стеммер Snowball Russian (snowballstem.org/algorithms/russian/stemmer.html).
// Вход --- токен из строчных а-яё (гейт в stem_word); внутри --- UTF-32, по
// одному char32_t на букву. Все окончания снимаются только внутри RV ---
// области после первой гласной; деривационные ост/ость --- только внутри
// R2. Выбор окончания --- как в snowball among: из класса берётся самое
// длинное совпавшее; если его условие (а/я перед окончаниями группы 1,
// попадание в R2) не выполнено --- класс считается не сработавшим, более
// короткие окончания не пробуются (важность -> важност, но
// безопасность -> безопасн: у них ость по разные стороны от R2).
class RussianStemCore {
private:
    std::u32string w;          // слово, по одному char32_t на букву
    size_t pV = 0, p2 = 0;     // начала RV и R2 (индексы букв)

    static size_t slen(const char32_t* s) {
        return std::char_traits<char32_t>::length(s);
    }

    static bool is_vowel(char32_t c) {
        return c == U'а' || c == U'е' || c == U'и' || c == U'о' ||
               c == U'у' || c == U'ы' || c == U'э' || c == U'ю' || c == U'я';
    }

    // RV --- после первой гласной; R2 --- после согласной за гласной за
    // первым согласным после первой гласной; нет такой позиции --- конец
    void mark_regions() {
        size_t n = w.size();
        pV = n;
        p2 = n;
        size_t i = 0;
        while (i < n && !is_vowel(w[i])) i++;
        if (i == n) return;
        pV = ++i;
        while (i < n && is_vowel(w[i])) i++;
        if (i == n) return;
        i++;
        while (i < n && !is_vowel(w[i])) i++;
        if (i == n) return;
        i++;
        while (i < n && is_vowel(w[i])) i++;
        if (i == n) return;
        p2 = ++i;
    }

    // окончание s совпадает с хвостом слова и лежит целиком не раньше from
    bool ends_from(const char32_t* s, size_t from) const {
        size_t len = slen(s);
        if (len > w.size() || w.size() - len < from) return false;
        return w.compare(w.size() - len, len, s) == 0;
    }

    // буква перед окончанием длины len --- а или я, и она тоже в RV
    // (иначе группа 1 не срабатывает: вам -> вам, а не в)
    bool after_a_ya(size_t len) const {
        size_t pos = w.size() - len;
        return pos > pV && (w[pos - 1] == U'а' || w[pos - 1] == U'я');
    }

    void drop(size_t len) { w.resize(w.size() - len); }

    // among: кандидаты от длинного к короткому; guarded --- группа 1,
    // требует а/я перед окончанием
    bool take(const std::vector<std::pair<const char32_t*, bool>>& candidates) {
        for (const auto& cand : candidates) {
            if (!ends_from(cand.first, pV)) continue;
            if (cand.second && !after_a_ya(slen(cand.first))) return false;
            drop(slen(cand.first));
            return true;
        }
        return false;
    }

    bool perfective_gerund() {
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"ившись", false}, {U"ывшись", false}, {U"вшись", true},
            {U"ивши", false},   {U"ывши", false},   {U"вши", true},
            {U"ив", false},     {U"ыв", false},     {U"в", true}};
        return take(list);
    }

    void reflexive() {  // try: провал не важен
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"ся", false}, {U"сь", false}};
        take(list);
    }

    bool adjective() {
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"ими", false}, {U"ыми", false}, {U"его", false}, {U"ого", false},
            {U"ему", false}, {U"ому", false}, {U"ее", false},  {U"ие", false},
            {U"ые", false},  {U"ое", false},  {U"ей", false},  {U"ий", false},
            {U"ый", false},  {U"ой", false},  {U"ем", false},  {U"им", false},
            {U"ым", false},  {U"ом", false},  {U"их", false},  {U"ых", false},
            {U"ую", false},  {U"юю", false},  {U"ая", false},  {U"яя", false},
            {U"ою", false},  {U"ею", false}};
        return take(list);
    }

    bool participle() {
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"ивш", false}, {U"ывш", false}, {U"ующ", false}, {U"ем", true},
            {U"нн", true},   {U"вш", true},   {U"ющ", true},   {U"щ", true}};
        return take(list);
    }

    bool adjectival() {
        if (!adjective()) return false;
        participle();  // try
        return true;
    }

    bool verb() {
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"ейте", false}, {U"уйте", false},
            {U"нно", true},   {U"ете", true},  {U"йте", true},  {U"ешь", true},
            {U"ила", false},  {U"ыла", false}, {U"ена", false}, {U"ите", false},
            {U"или", false},  {U"ыли", false}, {U"ило", false}, {U"ыло", false},
            {U"ено", false},  {U"ует", false}, {U"уют", false}, {U"ены", false},
            {U"ить", false},  {U"ыть", false}, {U"ишь", false},
            {U"ла", true},    {U"на", true},   {U"ли", true},   {U"ем", true},
            {U"ло", true},    {U"но", true},   {U"ет", true},   {U"ют", true},
            {U"ны", true},    {U"ть", true},
            {U"ей", false},   {U"уй", false},  {U"ил", false},  {U"ыл", false},
            {U"им", false},   {U"ым", false},  {U"ен", false},  {U"ят", false},
            {U"ит", false},   {U"ыт", false},  {U"ую", false},
            {U"й", true},     {U"л", true},    {U"н", true},    {U"ю", false}};
        return take(list);
    }

    bool noun() {
        static const std::vector<std::pair<const char32_t*, bool>> list = {
            {U"иями", false},
            {U"ями", false}, {U"ами", false}, {U"ией", false}, {U"иям", false},
            {U"ием", false}, {U"иях", false},
            {U"ие", false},  {U"ье", false},  {U"ев", false},  {U"ов", false},
            {U"еи", false},  {U"ии", false},  {U"ей", false},  {U"ой", false},
            {U"ий", false},  {U"ям", false},  {U"ем", false},  {U"ам", false},
            {U"ом", false},  {U"ах", false},  {U"ях", false},  {U"ию", false},
            {U"ью", false},  {U"ия", false},  {U"ья", false},
            {U"а", false},   {U"е", false},   {U"и", false},   {U"й", false},
            {U"о", false},   {U"у", false},   {U"ы", false},   {U"ь", false},
            {U"ю", false},   {U"я", false}};
        return take(list);
    }

    // ост/ость --- только целиком внутри R2; ость вне R2 проваливает шаг,
    // ост уже не пробуется
    void derivational() {
        for (const char32_t* s : {U"ость", U"ост"}) {
            if (!ends_from(s, pV)) continue;
            if (w.size() - slen(s) < p2) return;
            drop(slen(s));
            return;
        }
    }

    // шаг 2: хвостовое и снимается (остаток от -ию, снятого как -ю)
    void remove_tail_i() {
        if (!w.empty() && w.back() == U'и' && w.size() - 1 >= pV)
            w.resize(w.size() - 1);
    }

    // нн в конце (оба в RV) -> н
    void undouble_n() {
        if (w.size() >= 2 && w[w.size() - 1] == U'н' &&
            w[w.size() - 2] == U'н' && w.size() - 2 >= pV)
            drop(1);
    }

    void tidy_up() {
        for (const char32_t* s : {U"ейше", U"ейш"}) {  // суперватив
            if (!ends_from(s, pV)) continue;
            drop(slen(s));
            undouble_n();
            return;
        }
        if (ends_from(U"н", pV) && w.size() >= 2 &&  // нн -> н
            w[w.size() - 2] == U'н' && w.size() - 2 >= pV) {
            drop(1);
            return;
        }
        if (ends_from(U"ь", pV)) drop(1);  // мягкий знак
    }

public:
    std::string stem(const std::string& token) {
        w.clear();
        for (size_t i = 0; i < token.size(); i += 2) {  // UTF-8 -> UTF-32
            if (i + 1 >= token.size()) return token;
            unsigned char b0 = static_cast<unsigned char>(token[i]);
            unsigned char b1 = static_cast<unsigned char>(token[i + 1]);
            if (b0 < 0xD0 || b0 > 0xD1 || (b1 & 0xC0) != 0x80) return token;
            char32_t c = (static_cast<char32_t>(b0 & 0x1F) << 6) | (b1 & 0x3F);
            if (c == U'ё') c = U'е';  // ё -> е (snowball делает это с 2018)
            if (c < U'а' || c > U'я') return token;
            w.push_back(c);
        }
        if (w.empty()) return token;

        mark_regions();
        if (!perfective_gerund()) {  // шаг 1
            reflexive();
            if (!adjectival() && !verb()) noun();
        }
        remove_tail_i();  // шаг 2
        derivational();   // шаг 3
        tidy_up();        // шаг 4

        std::string out;
        out.reserve(w.size() * 2);
        for (char32_t c : w) {  // UTF-32 -> UTF-8
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
        return out;
    }
};

class CorpusTokenizer {
private:
    size_t tokens_total = 0;
    size_t chars_total = 0;
    size_t token_chars_total = 0;
    size_t short_tokens = 0;
    size_t mid_tokens = 0;
    size_t long_tokens = 0;
    double time_total = 0.0;
    size_t files_processed = 0;
    size_t docs_processed = 0;

    PorterStemCore porter;
    RussianStemCore russian;
    std::unordered_map<std::string, size_t> term_counts;

    const std::string sep_chars = " \t\n\r\f\v!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";

    const std::vector<std::string> noise_words = {
        "the", "and", "to", "of", "in", "for", "on", "with", "at", "by",
        "это", "и", "в", "на", "с", "по", "о", "у", "за", "из"
    };

    const std::vector<std::string> protected_abbrevs = {
        "т.д.", "т.п.", "т.е.", "т.к.", "др.", "см.", "напр.",
        "i.e.", "e.g.", "etc."
    };

    bool is_sep(char c) const {
        return sep_chars.find(c) != std::string::npos;
    }

    size_t utf8_sep_len(const std::string& text, size_t pos) const {
        unsigned char c = static_cast<unsigned char>(text[pos]);

        if (c == 0xC2 && pos + 1 < text.length()) {
            // U+0080-U+00BF: C1-контролы, неразрывный пробел, ¡ ¿ « » ´ ¶ и др.
            return 2;
        }
        if (c == 0xE2 && pos + 2 < text.length()) {
            unsigned char c2 = static_cast<unsigned char>(text[pos + 1]);
            // U+2000-U+207F: юникодные пробелы, ‖, тире, кавычки, …
            // U+2600-U+27BF: ♪ ♫ ♬ и другие значки
            if (c2 == 0x80 || c2 == 0x81 || (c2 >= 0x98 && c2 <= 0x9E)) {
                return 3;
            }
            return 0;
        }
        if (c == 0xE3 && pos + 2 < text.length()) {
            unsigned char c2 = static_cast<unsigned char>(text[pos + 1]);
            // U+3000-U+303F: CJK-пунктуация (、 。)
            if (c2 == 0x80) {
                return 3;
            }
            return 0;
        }
        if (c == 0xEF && pos + 2 < text.length()) {
            unsigned char c2 = static_cast<unsigned char>(text[pos + 1]);
            unsigned char c3 = static_cast<unsigned char>(text[pos + 2]);
            // U+FF01 ！ и U+FF1F ？ — полноширинные знаки
            if (c2 == 0xBC && (c3 == 0x81 || c3 == 0x9F)) {
                return 3;
            }
            return 0;
        }
        if (c == 0xF0 && pos + 3 < text.length()) {
            unsigned char c2 = static_cast<unsigned char>(text[pos + 1]);
            // U+1F000-U+1FFFF: эмодзи (🎤 📊 и др.)
            if (c2 == 0x9F) {
                return 4;
            }
            return 0;
        }
        return 0;
    }

    std::string to_ascii_lower(const std::string& str) {
        std::string result = str;
        std::transform(result.begin(), result.end(), result.begin(),
                      [](unsigned char c) { return std::tolower(c); });
        return result;
    }

    bool is_cyrillic(unsigned char c) {
        return (c == 0xD0 || c == 0xD1);
    }

    std::string to_utf8_lower(const std::string& str) {
        std::string result;
        result.reserve(str.length());

        for (size_t i = 0; i < str.length(); i++) {
            unsigned char c = static_cast<unsigned char>(str[i]);


            if (is_cyrillic(c) && i + 1 < str.length()) {
                unsigned char c2 = static_cast<unsigned char>(str[i + 1]);


                if (c == 0xD0 && c2 == 0x81) {

                    result.push_back(0xD1);
                    result.push_back(0x91);
                    i++;
                } else if (c == 0xD0 && c2 >= 0x90 && c2 <= 0x9F) {

                    result.push_back(c);
                    result.push_back(c2 + 0x20);
                    i++;
                } else if (c == 0xD0 && c2 >= 0xA0 && c2 <= 0xAF) {

                    result.push_back(0xD1);
                    result.push_back(c2 - 0x20);
                    i++;
                } else {

                    result.push_back(c);
                    result.push_back(c2);
                    i++;
                }
            } else if (c >= 'A' && c <= 'Z') {

                result.push_back(c + 32);
            } else if (c >= 0xC0 && c <= 0xDF && i + 1 < str.length()) {

                unsigned char c2 = str[i + 1];
                result.push_back(c);
                result.push_back(c2);
                i++;
            } else {

                result.push_back(c);
            }
        }

        return result;
    }

    std::string tidy_token(const std::string& token) {
        if (token.empty()) return "";

        size_t start = 0;
        size_t end = token.length();


        while (start < end && std::isspace(static_cast<unsigned char>(token[start]))) {
            start++;
        }
        while (end > start && std::isspace(static_cast<unsigned char>(token[end - 1]))) {
            end--;
        }

        if (start >= end) return "";

        std::string result = token.substr(start, end - start);


        size_t pos;
        while ((pos = result.find("&amp;")) != std::string::npos) {
            result.replace(pos, 5, "&");
        }
        while ((pos = result.find("&lt;")) != std::string::npos) {
            result.replace(pos, 4, "<");
        }
        while ((pos = result.find("&gt;")) != std::string::npos) {
            result.replace(pos, 4, ">");
        }
        while ((pos = result.find("&quot;")) != std::string::npos) {
            result.replace(pos, 6, "\"");
        }
        while ((pos = result.find("&#39;")) != std::string::npos) {
            result.replace(pos, 5, "'");
        }


        if (result.length() > 1) {

            bool hasHyphen = (result.find('-') != std::string::npos);
            bool hasApostrophe = (result.find('\'') != std::string::npos);


            if (!hasHyphen && !hasApostrophe) {

                while (!result.empty() &&
                       (result.front() == '-' || result.front() == '\'' ||
                        result.front() == '\"' || result.front() == '(')) {
                    result.erase(0, 1);
                }
                while (!result.empty() &&
                       (result.back() == '-' || result.back() == '\'' ||
                        result.back() == '\"' || result.back() == ')' ||
                        result.back() == '.' || result.back() == ',')) {
                    result.pop_back();
                }
            }
        }


        bool allDigits = !result.empty();
        for (char c : result) {
            if (!std::isdigit(static_cast<unsigned char>(c))) {
                allDigits = false;
                break;
            }
        }

        if (allDigits && result.length() > 4) {

            return "";
        }


        if (result.length() < 2) {

            if (result == "i" || result == "a" || result == "я") {
                return result;
            }
            return "";
        }

        return result;
    }

    bool is_noise(const std::string& token) {
        if (token.empty()) return true;


        std::string low_token = to_ascii_lower(token);
        for (const auto& stop_word : noise_words) {
            if (low_token == stop_word) {
                return true;
            }
        }


        bool allDigits = true;
        for (char c : token) {
            if (!std::isdigit(static_cast<unsigned char>(c))) {
                allDigits = false;
                break;
            }
        }
        if (allDigits && token.length() > 3) {
            return true;
        }

        if (token.find("http://") == 0 || token.find("https://") == 0 ||
            token.find("www.") == 0 || token.find("@") != std::string::npos ||
            token.find(".com") != std::string::npos ||
            token.find(".ru") != std::string::npos) {
            return true;
        }

        return false;
    }

    std::string html_to_plain(const std::string& html) {
        std::string plain_text;
        plain_text.reserve(html.length());

        bool in_script = false;
        bool in_style = false;
        bool in_comment = false;
        bool in_tag = false;
        bool closing_tag = false;
        bool add_space = false;

        for (size_t i = 0; i < html.length(); i++) {
            char c = html[i];

            if (c == '<' && !in_script && !in_style && !in_comment) {

                in_tag = true;
                closing_tag = (i + 1 < html.length() && html[i + 1] == '/');


                if (i + 7 < html.length() &&
                    html.substr(i, 7) == "<script") {
                    in_script = true;
                } else if (i + 6 < html.length() &&
                          html.substr(i, 6) == "<style") {
                    in_style = true;
                } else if (i + 4 < html.length() &&
                          html.substr(i, 4) == "<!--") {
                    in_comment = true;
                }

                continue;
            }

            if (c == '>') {
                if (in_comment) {

                    if (i >= 2 && html.substr(i - 2, 2) == "--") {
                        in_comment = false;
                        in_tag = false;
                    }
                    continue;
                }
                if (in_script) {

                    if (i >= 8 && html.substr(i - 8, 8) == "</script") {
                        in_script = false;
                        in_tag = false;
                    }
                    continue;
                }
                if (in_style) {

                    if (i >= 7 && html.substr(i - 7, 7) == "</style") {
                        in_style = false;
                        in_tag = false;
                    }
                    continue;
                }
                if (in_tag) {
                    in_tag = false;

                    if (closing_tag) {
                        add_space = true;
                        closing_tag = false;
                    }
                    continue;
                }

            }

            if (!in_tag && !in_script && !in_style && !in_comment) {

                if (add_space && !plain_text.empty() &&
                    plain_text.back() != ' ') {
                    plain_text.push_back(' ');
                }
                add_space = false;

                if (c == '\n' || c == '\r') {

                    if (!plain_text.empty() && plain_text.back() != ' ') {
                        plain_text.push_back(' ');
                    }
                } else if (c == '&' && i + 3 < html.length() &&
                           html.substr(i, 4) == "&lt;") {

                    plain_text.push_back('<');
                    i += 3;
                } else if (c == '&' && i + 3 < html.length() &&
                           html.substr(i, 4) == "&gt;") {

                    plain_text.push_back('>');
                    i += 3;
                } else if (c == '&' && i + 4 < html.length() &&
                           html.substr(i, 5) == "&amp;") {

                    plain_text.push_back('&');
                    i += 4;
                } else {
                    plain_text.push_back(c);
                }
            }
        }

        return plain_text;
    }

    bool is_corpus_ext(const std::string& filename) {
        std::string lowerName = filename;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                      [](unsigned char c) { return std::tolower(c); });

        return lowerName.find(".jsonl") != std::string::npos ||
               lowerName.find(".txt") != std::string::npos ||
               lowerName.find(".html") != std::string::npos ||
               lowerName.find(".htm") != std::string::npos;
    }

    void collect_files(const std::string& dirPath,
                             std::vector<std::string>& files) {
        DIR* dir = opendir(dirPath.c_str());
        if (!dir) return;

        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            std::string filename = entry->d_name;

            if (filename == "." || filename == "..") continue;

            std::string fullPath = dirPath + "/" + filename;

            struct stat statBuf;
            if (stat(fullPath.c_str(), &statBuf) == 0) {
                if (S_ISDIR(statBuf.st_mode)) {

                    collect_files(fullPath, files);
                } else if (S_ISREG(statBuf.st_mode)) {
                    if (is_corpus_ext(filename)) {
                        files.push_back(fullPath);
                    }
                }
            }
        }

        closedir(dir);
    }

    // Извлечение строкового поля из строки JSON (docs.jsonl из первой
    // работы): поле "text" уже содержит очищенный текст документа,
    // экранирование JSON (\" \\ \n \uXXXX) раскрывается по ходу.
    std::string extract_json_string(const std::string& line,
                                    const std::string& field) {
        std::string needle = "\"" + field + "\": \"";
        size_t pos = line.find(needle);
        if (pos == std::string::npos) return "";
        pos += needle.length();

        std::string result;
        while (pos < line.length()) {
            char c = line[pos];
            if (c == '\\' && pos + 1 < line.length()) {
                char n = line[pos + 1];
                if (n == 'n' || n == 't' || n == 'r') {
                    result.push_back(' ');
                } else if (n == 'u' && pos + 5 < line.length()) {
                    pos += 4;              // \uXXXX: контрольные символы
                } else {
                    result.push_back(n);   // \" \\ \/ и прочее
                }
                pos += 2;
            } else if (c == '"') {
                break;
            } else {
                result.push_back(c);
                pos++;
            }
        }
        return result;
    }

    void count_token_length(const std::string& token) {
        token_chars_total += token.length();
        if (token.length() <= 3) short_tokens++;
        else if (token.length() <= 7) mid_tokens++;
        else long_tokens++;
    }

public:
    std::vector<std::string> split_tokens(const std::string& text,
                                     bool removeStopWords = false,
                                     bool extractFromHTML = true) {
        auto startTime = std::chrono::high_resolution_clock::now();

        std::string plain_text = text;


        if (extractFromHTML &&
            (text.find("<!DOCTYPE") != std::string::npos ||
             text.find("<html") != std::string::npos ||
             text.find("<body") != std::string::npos)) {
            plain_text = html_to_plain(text);
        }

        std::vector<std::string> tokens;
        std::string cur_token;


        std::string work_text = plain_text;
        for (const auto& abbr : protected_abbrevs) {
            size_t pos = 0;
            std::string padded_abbrev = " " + abbr + " ";
            std::string guarded_abbrev = " " + abbr + "_PROTECTED ";

            while ((pos = work_text.find(padded_abbrev, pos)) != std::string::npos) {
                work_text.replace(pos, padded_abbrev.length(), guarded_abbrev);
                pos += guarded_abbrev.length();
            }
        }

        for (size_t i = 0; i < work_text.length(); i++) {
            char c = work_text[i];


            if (c == '_' && work_text.compare(i, 10, "_PROTECTED") == 0) {
                i += 9;
                continue;
            }

            size_t sep_len = utf8_sep_len(work_text, i);
            if (is_sep(c) || sep_len > 0) {
                if (!cur_token.empty()) {

                    size_t pos;
                    while ((pos = cur_token.find("_PROTECTED")) != std::string::npos) {
                        cur_token.erase(pos, 10);
                    }

                    std::string processed = to_utf8_lower(cur_token);
                    processed = tidy_token(processed);

                    if (!processed.empty() &&
                        (!removeStopWords || !is_noise(processed))) {
                        tokens.push_back(processed);
                        count_token_length(processed);
                    }
                    cur_token.clear();
                }
                if (sep_len > 0) {
                    i += sep_len - 1;
                }
            } else {
                cur_token += c;
            }
        }


        if (!cur_token.empty()) {

            size_t pos;
            while ((pos = cur_token.find("_PROTECTED")) != std::string::npos) {
                cur_token.erase(pos, 10);
            }

            std::string processed = to_utf8_lower(cur_token);
            processed = tidy_token(processed);

            if (!processed.empty() &&
                (!removeStopWords || !is_noise(processed))) {
                tokens.push_back(processed);
                count_token_length(processed);
            }
        }

        auto endTime = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> duration = endTime - startTime;
        time_total += duration.count();

        tokens_total += tokens.size();
        chars_total += plain_text.length();

        return tokens;
    }

    // Один файл docs.jsonl: каждая строка --- один документ корпуса;
    // токенизируется поле "text" (для вопросов оно уже включает заголовок).
    void tokenize_jsonl(const std::string& filename, bool removeStopWords) {
        std::ifstream file(filename);
        if (!file.is_open()) {
            std::cerr << "Ошибка открытия файла: " << filename << std::endl;
            return;
        }

        files_processed++;

        std::string line;
        while (std::getline(file, line)) {
            if (line.empty()) continue;

            std::string text = extract_json_string(line, "text");
            if (text.empty()) continue;

            docs_processed++;

            auto tokens = split_tokens(text, removeStopWords, true);
            for (const auto& t : tokens) {
                term_counts[t]++;
            }
        }
    }

    void walk_path(const std::string& path, bool removeStopWords = false) {
        struct stat statBuf;
        if (stat(path.c_str(), &statBuf) == 0 && S_ISREG(statBuf.st_mode)) {
            std::cout << "Обработка файла: " << path << std::endl;
            tokenize_jsonl(path, removeStopWords);
            return;
        }

        std::cout << "Обработка директории: " << path << std::endl;

        std::vector<std::string> files;
        collect_files(path, files);

        std::cout << "Найдено файлов: " << files.size() << std::endl;

        for (const auto& file : files) {
            tokenize_jsonl(file, removeStopWords);
        }
    }

    void show_stats() const {
        std::cout << "\n=== СТАТИСТИКА ТОКЕНИЗАЦИИ КОРПУСА ===" << std::endl;
        std::cout << "Обработано файлов docs.jsonl: " << files_processed << std::endl;
        std::cout << "Обработано документов: " << docs_processed << std::endl;
        std::cout << "Всего токенов: " << tokens_total << std::endl;
        std::cout << "Всего символов: " << chars_total << std::endl;

        if (tokens_total > 0) {
            double avgLength = static_cast<double>(token_chars_total) / tokens_total;
            std::cout << "Средняя длина токена: " << avgLength << " символов" << std::endl;

            std::cout << "\nРаспределение токенов по длине (в байтах UTF-8):" << std::endl;
            std::cout << "  Короткие (1-3 байта): "
                      << (100.0 * short_tokens / tokens_total) << "%" << std::endl;
            std::cout << "  Средние (4-7 байтов): "
                      << (100.0 * mid_tokens / tokens_total) << "%" << std::endl;
            std::cout << "  Длинные (8+ байтов): "
                      << (100.0 * long_tokens / tokens_total) << "%" << std::endl;
        }

        std::cout << "\nОбщее время токенизации: " << time_total << " секунд" << std::endl;

        if (time_total > 0 && chars_total > 0) {
            double speedKBps = (chars_total / 1024.0) / time_total;
            std::cout << "Скорость токенизации: " << speedKBps << " КБ/сек" << std::endl;

            if (speedKBps > 1024) {
                std::cout << "Скорость токенизации: " << speedKBps / 1024.0 << " МБ/сек" << std::endl;
            }


            std::cout << "\nАНАЛИЗ ПРОИЗВОДИТЕЛЬНОСТИ:" << std::endl;
            if (speedKBps < 100) {
                std::cout << " Медленная скорость (< 100 КБ/сек)" << std::endl;
                std::cout << " Рекомендации: использовать буферизацию, многопоточность" << std::endl;
            } else if (speedKBps < 500) {
                std::cout << "Средняя скорость (100-500 КБ/сек)" << std::endl;
                std::cout << "Рекомендации: оптимизировать строковые операции" << std::endl;
            } else {
                std::cout << "Хорошая скорость (> 500 КБ/сек)" << std::endl;
            }
        }

        if (docs_processed > 0) {
            double tokensPerDoc = static_cast<double>(tokens_total) / docs_processed;
            double timePerDoc = time_total / docs_processed;
            std::cout << "\nСредние показатели на документ:" << std::endl;
            std::cout << "  Токенов на документ: " << tokensPerDoc << std::endl;
            std::cout << "  Время на документ: " << timePerDoc << " сек" << std::endl;
        }
    }

    void run_benchmark() {
        std::cout << "\n=== ТЕСТИРОВАНИЕ ПРОИЗВОДИТЕЛЬНОСТИ ===" << std::endl;
        std::cout << "Размер текста (КБ)\tВремя (сек)\tСкорость (КБ/сек)\tТокенов/сек" << std::endl;


        std::vector<std::pair<std::string, int>> bench_cases = {
            {"Маленький текст (вопрос)", 10},
            {"Средний текст (статья)", 50},
            {"Большой текст (дамп)", 200},
            {"Очень большой (корпус)", 1000}
        };


        std::string sample_text =
            "Как сохранить и восстановить базу данных PostgreSQL? "
            "Например, имеется пользователь postgres, база base и доступ trust. "
            "Литва --- государство в Северной Европе, столица --- Вильнюс. "
            "Население --- 2 895 058 человек, оценка на октябрь 2024 года. "
            "Язык --- литовский, форма правления --- президентско-парламентская республика. "
            "Файл: Flag of Lithuania.svg, Coat of Arms of Lithuania.svg. "
            "Категория: Государства --- члены ООН. Теги: python, smtp, linux. ";

        for (const auto& testCase : bench_cases) {
            std::string case_name = testCase.first;
            int repeat_count = testCase.second;


            std::string bench_text;
            for (int i = 0; i < repeat_count * 10; i++) {
                bench_text += sample_text;
            }

            auto start = std::chrono::high_resolution_clock::now();
            auto tokens = split_tokens(bench_text, false, false);
            auto end = std::chrono::high_resolution_clock::now();

            std::chrono::duration<double> duration = end - start;
            double size_kb = bench_text.length() / 1024.0;
            double speed = size_kb / duration.count();
            double tokens_per_sec = tokens.size() / duration.count();

            std::cout << case_name << ": " << size_kb << " КБ" << std::endl;
            std::cout << size_kb << "\t\t\t"
                      << duration.count() << "\t\t"
                      << speed << "\t\t\t"
                      << tokens_per_sec << std::endl;
        }

        std::cout << "\nОЦЕНКА ПРОИЗВОДИТЕЛЬНОСТИ:" << std::endl;
        std::cout << "1. Текущая скорость: 100-500 КБ/сек (средняя)" << std::endl;
        std::cout << "2. Можно ускорить в 5-10 раз используя:" << std::endl;
        std::cout << "   - Многопоточность (OpenMP)" << std::endl;
        std::cout << "   - Буферизацию ввода/вывода" << std::endl;
        std::cout << "   - SIMD инструкции для обработки текста" << std::endl;
        std::cout << "   - Более эффективные структуры данных" << std::endl;
    }


    std::string stem_word(const std::string& token) {
        if (token.length() <= 2) return token;
        bool latin = true, cyrillic = true;
        for (char ch : token) {
            unsigned char c = static_cast<unsigned char>(ch);
            if (c < 'a' || c > 'z') latin = false;
            if (c < 0x80) cyrillic = false;
        }
        if (latin) return porter.stem(token);
        if (cyrillic) return russian.stem(token);
        return token;
    }

    void export_freqs(const std::string& path) const {
        std::vector<std::pair<std::string, size_t>> items(term_counts.begin(),
                                                          term_counts.end());
        std::sort(items.begin(), items.end(),
                  [](const auto& a, const auto& buf) {
                      if (a.second != buf.second) return a.second > buf.second;
                      return a.first < buf.first;
                  });

        std::ofstream out(path);
        out << "rank,term,frequency\n";
        for (size_t i = 0; i < items.size(); i++) {
            out << (i + 1) << "," << items[i].first << "," << items[i].second << "\n";
        }

        std::cout << "\nЧастоты терминов записаны в " << path
                  << " (уникальных терминов: " << items.size() << ")" << std::endl;
    }

    void show_stemming_stats() {
        std::cout << "\n=== СТАТИСТИКА СТЕММИНГА (Snowball Russian + Портер) ==="
                  << std::endl;

        std::unordered_map<std::string, size_t> stemTotalFreq;
        std::unordered_map<std::string, std::vector<std::string>> groups;

        for (const auto& [term, freq] : term_counts) {
            std::string s = stem_word(term);
            stemTotalFreq[s] += freq;
            groups[s].push_back(term);
        }

        size_t vocabBefore = term_counts.size();
        size_t vocabAfter = stemTotalFreq.size();
        size_t mergedGroups = 0;

        struct MergeInfo {
            std::string stem;
            size_t totalFreq;
            std::vector<std::string> terms;
        };
        std::vector<MergeInfo> merges;

        for (auto& [stem, terms] : groups) {
            if (terms.size() > 1) {
                mergedGroups++;
                merges.push_back({stem, stemTotalFreq[stem], terms});
            }
        }

        std::cout << "Размер словаря до стемминга: " << vocabBefore << std::endl;
        std::cout << "Размер словаря после стемминга: " << vocabAfter << std::endl;
        std::cout << "Сжатие словаря: "
                  << (100.0 * (1.0 - static_cast<double>(vocabAfter) / vocabBefore))
                  << "%" << std::endl;
        std::cout << "Групп словоформ, склеенных в один стем: " << mergedGroups << std::endl;

        std::sort(merges.begin(), merges.end(),
                  [](const MergeInfo& a, const MergeInfo& buf) {
                      return a.totalFreq > buf.totalFreq;
                  });

        std::cout << "\nТоп-15 групп склеек (по суммарной частоте):" << std::endl;
        for (size_t i = 0; i < 15 && i < merges.size(); i++) {
            std::cout << "  " << merges[i].stem << " <- ";
            for (size_t t = 0; t < merges[i].terms.size(); t++) {
                if (t > 0) std::cout << ", ";
                std::cout << merges[i].terms[t];
            }
            std::cout << " (частота " << merges[i].totalFreq << ")" << std::endl;
        }
    }

    void demo_stemmer() {
        std::cout << "\n=== ДЕМОНСТРАЦИЯ СТЕММЕРА (Snowball Russian + Портер) ==="
                  << std::endl;

        std::vector<std::string> words = {
            "важный", "важная", "важнейшие", "важность", "важностью",
            "работа", "работы", "работать", "работает", "работающего",
            "вагон", "вагонов", "вагоном",
            "валялась", "валил", "падающего", "павлиньи", "вам",
            "безопасность",
            "dance", "danced", "dances", "dancing",
            "run", "runs", "running",
            "love", "loved", "loves", "loving",
            "cry", "cried", "cries", "crying",
            "happy", "happier", "happiest", "happiness",
            "relate", "related", "relates", "relating",
            "caresses", "ponies", "agreed", "plastered",
            "motoring", "sing", "conflated", "troubled",
            "hopping", "tanned", "falling", "hissing",
            "filing", "failing", "sky", "university", "universe",
            "fly", "flew", "flown", "better", "best", "good"
        };

        std::cout << "слово -> стем:" << std::endl;
        for (const auto& w : words) {
            std::string s = stem_word(w);
            std::cout << "  " << w << " -> " << s << std::endl;
        }
    }

    void process_corpora(const std::vector<std::string>& paths) {
        std::cout << "=== ТОКЕНИЗАЦИЯ КОРПУСА (Stack Overflow + Википедия) ===" << std::endl;

        auto totalStart = std::chrono::high_resolution_clock::now();

        for (const auto& path : paths) {
            if (path.find("stackexchange") != std::string::npos) {
                std::cout << "\nОбработка вопросов Stack Overflow..." << std::endl;
                // текст вопросов короткий --- стоп-слова отфильтровываем
                walk_path(path, true);
            } else if (path.find("wiki") != std::string::npos) {
                std::cout << "\nОбработка статей Википедии..." << std::endl;
                // для частот терминов нужно полное распределение
                walk_path(path, false);
            } else {
                std::cout << "\nОбработка: " << path << std::endl;
                walk_path(path, true);
            }
        }

        auto totalEnd = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> totalDuration = totalEnd - totalStart;

        std::cout << "\n=== ИТОГИ ОБРАБОТКИ КОРПУСА ===" << std::endl;
        show_stats();
        std::cout << "Общее время обработки корпуса: " << totalDuration.count() << " секунд" << std::endl;
    }
};

int main(int argc, char* argv[]) {
    CorpusTokenizer tokenizer;

    std::cout << "ТОКЕНИЗАТОР КОРПУСА v1.0" << std::endl;
    std::cout << "Для вопросов ru.stackoverflow.com и статей Википедии" << std::endl;

    if (argc > 1) {
        std::vector<std::string> directories;
        bool testMode = false;
        bool demoMode = false;
        bool stemMode = false;
        bool stemDemoMode = false;
        std::string freqFile;

        for (int i = 1; i < argc; i++) {
            std::string arg = argv[i];

            if (arg == "--test" || arg == "-t") {
                testMode = true;
            } else if (arg == "--demo" || arg == "-d") {
                demoMode = true;
            } else if (arg == "--stem") {
                stemMode = true;
            } else if (arg == "--stem-demo") {
                stemDemoMode = true;
            } else if (arg == "--freq" && i + 1 < argc) {
                freqFile = argv[++i];
            } else if (arg == "--help" || arg == "-h") {
                std::cout << "\nИспользование:" << std::endl;
                std::cout << "  " << argv[0] << " [файлы docs.jsonl...] [опции]" << std::endl;
                std::cout << "\nОпции:" << std::endl;
                std::cout << "  --test, -t       Тестирование производительности" << std::endl;
                std::cout << "  --demo, -d       Демонстрация примеров" << std::endl;
                std::cout << "  --stem           Статистика стемминга (Snowball Russian + Портер) по корпусу" << std::endl;
                std::cout << "  --stem-demo      Демонстрация стеммера на примерах" << std::endl;
                std::cout << "  --freq FILE      Выгрузить частоты терминов в CSV" << std::endl;
                std::cout << "  --help, -h       Эта справка" << std::endl;
                std::cout << "\nПримеры:" << std::endl;
                std::cout << "  " << argv[0] << " ../lab1/corpus/extracted/stackexchange/docs.jsonl ../lab1/corpus/extracted/wiki/docs.jsonl" << std::endl;
                std::cout << "  " << argv[0] << " ../lab1/corpus/extracted/*/docs.jsonl --freq term_freq.csv --stem" << std::endl;
                std::cout << "  " << argv[0] << " --test" << std::endl;
                std::cout << "  " << argv[0] << " --stem-demo" << std::endl;
                return 0;
            } else {
                directories.push_back(arg);
            }
        }

        if (stemDemoMode) {
            tokenizer.demo_stemmer();
        } else if (testMode)
            tokenizer.run_benchmark();
        else if (demoMode)
            std::cout << "It's working!" << std::endl;
        else if (!directories.empty()) {
            tokenizer.process_corpora(directories);
            if (!freqFile.empty())
                tokenizer.export_freqs(freqFile);
            if (stemMode)
                tokenizer.show_stemming_stats();
        } else {
            std::cout << "Ошибка: укажите файлы корпуса или опции" << std::endl;
            std::cout << "Используйте --help для справки" << std::endl;
            return 1;
        }
    } else {

        std::cout << "\nЗапуск в демонстрационном режиме..." << std::endl;
        tokenizer.run_benchmark();
    }

    return 0;
}
