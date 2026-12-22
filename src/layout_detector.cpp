#include "layout_detector.h"

#include <algorithm>
#include <unordered_set>
#include <vector>

#include "unicode_case.h"

namespace detector {

namespace {

const wchar_t* kEnWords[] = {
    L"the", L"be", L"to", L"of", L"and", L"in", L"that", L"have", L"it", L"for",
    L"not", L"on", L"with", L"he", L"as", L"you", L"do", L"at", L"this", L"but",
    L"his", L"by", L"from", L"they", L"we", L"say", L"her", L"she", L"or", L"an",
    L"will", L"my", L"one", L"all", L"would", L"there", L"their", L"what", L"so", L"up",
    L"out", L"if", L"about", L"who", L"get", L"which", L"go", L"me", L"when", L"make",
    L"can", L"like", L"time", L"no", L"just", L"him", L"know", L"take", L"people", L"into",
    L"year", L"your", L"good", L"some", L"could", L"them", L"see", L"other", L"than", L"then",
    L"now", L"look", L"only", L"come", L"its", L"over", L"think", L"also", L"back", L"after",
    L"use", L"two", L"how", L"our", L"work", L"first", L"well", L"way", L"even", L"new",
    L"want", L"because", L"any", L"these", L"give", L"day", L"most", L"us", L"hello", L"world",
    L"word", L"test", L"text", L"keyboard", L"switch", L"layout", L"program", L"computer", L"window", L"message",
    L"file", L"help", L"please", L"thanks", L"thank", L"yes", L"morning", L"evening", L"night", L"house",
    L"home", L"school", L"friend", L"family", L"name", L"water", L"bread", L"milk", L"coffee", L"tea",
    L"book", L"phone", L"email", L"internet", L"website", L"password", L"user", L"login", L"enter", L"space",
    L"error", L"success", L"open", L"close", L"start", L"stop", L"play", L"pause", L"search", L"find",
    L"read", L"write", L"send", L"receive", L"call", L"wait", L"run", L"walk", L"talk", L"speak",
    L"listen", L"learn", L"teach", L"buy", L"sell", L"pay", L"cost", L"price", L"money", L"city",
    L"country", L"street", L"road", L"car", L"train", L"plane", L"weather", L"sun", L"moon", L"star",
    L"sky", L"rain", L"snow", L"wind", L"light", L"dark", L"red", L"green", L"blue", L"black",
    L"white", L"yellow", L"big", L"small", L"long", L"short", L"high", L"low", L"old", L"young",
    L"fast", L"slow", L"hot", L"cold", L"hard", L"easy", L"right", L"left", L"true", L"false",
    L"same", L"different", L"every", L"each", L"many", L"much", L"more", L"less", L"few", L"little",
    L"great", L"best", L"better", L"bad", L"nice", L"happy", L"sad", L"love", L"hate", L"feel",
    L"need", L"live", L"life", L"dead", L"death", L"man", L"woman", L"boy", L"girl", L"child",
    L"children", L"mother", L"father", L"brother", L"sister", L"dog", L"cat", L"bird", L"fish", L"tree",
    L"flower", L"food", L"drink", L"eat", L"sleep", L"wake", L"mind", L"body", L"head", L"hand",
    L"eye", L"ear", L"mouth", L"heart", L"letter", L"number", L"page", L"line", L"list", L"group",
    L"part", L"place", L"point", L"end", L"side", L"top", L"bottom", L"front", L"middle", L"center",
    L"room", L"door", L"wall", L"floor", L"table", L"chair", L"bed", L"kitchen", L"garden", L"park",
    L"shop", L"store", L"market", L"office", L"company", L"business", L"job", L"boss", L"team", L"game",
    L"sport", L"music", L"song", L"movie", L"film", L"photo", L"picture", L"color", L"shape", L"size",
    L"weight", L"height", L"length", L"width", L"speed", L"power", L"energy", L"force", L"pressure", L"temperature",
    L"degree", L"level", L"rate", L"value", L"result", L"reason", L"cause", L"effect", L"problem", L"question",
    L"answer", L"idea", L"plan", L"goal", L"rule", L"law", L"order", L"system", L"process", L"method",
    L"style", L"form", L"type", L"kind", L"sort", L"class", L"category", L"example", L"sample", L"model",
    L"copy", L"original", L"real", L"fake", L"public", L"private", L"secret", L"safe", L"danger", L"risk",
    L"chance", L"luck", L"fate", L"future", L"past", L"present", L"history", L"culture", L"language", L"nation",
    L"government", L"president", L"war", L"peace", L"army", L"police", L"doctor", L"nurse", L"teacher", L"student",
    L"university", L"science", L"art", L"math", L"physics", L"chemistry", L"biology", L"geography", L"english", L"russian",
    L"monday", L"tuesday", L"wednesday", L"thursday", L"friday", L"saturday", L"sunday", L"january", L"february", L"march",
    L"april", L"may", L"june", L"july", L"august", L"september", L"october", L"november", L"december", L"zero",
    L"three", L"four", L"five", L"six", L"seven", L"eight", L"nine", L"ten", L"hundred", L"thousand",
    L"million", L"billion", L"windows", L"notepad", L"browser", L"console", L"folder", L"desktop", L"settings", L"key",
    L"keys", L"press", L"click", L"save", L"load", L"exit", L"quit", L"true", L"false", L"null",
    L"void", L"main", L"return", L"include", L"define", L"while", L"switch", L"case", L"break", L"continue",
};

const wchar_t* kRuWords[] = {
    L"привет", L"пока", L"здравствуйте", L"спасибо", L"пожалуйста", L"да", L"нет", L"хорошо", L"плохо", L"как",
    L"дела", L"что", L"это", L"то", L"я", L"ты", L"он", L"она", L"оно", L"мы",
    L"вы", L"они", L"мой", L"твой", L"наш", L"ваш", L"его", L"ее", L"их", L"кто",
    L"где", L"когда", L"почему", L"зачем", L"потому", L"какой", L"какая", L"какое", L"какие", L"который",
    L"которая", L"которое", L"которые", L"весь", L"вся", L"все", L"быть", L"есть", L"был", L"была",
    L"было", L"были", L"буду", L"будешь", L"будет", L"будем", L"будете", L"будут", L"делать", L"сделать",
    L"идти", L"ходить", L"ехать", L"жить", L"работать", L"учиться", L"учить", L"читать", L"писать", L"говорить",
    L"сказать", L"слушать", L"слышать", L"смотреть", L"видеть", L"знать", L"понимать", L"думать", L"помнить", L"забыть",
    L"любить", L"хотеть", L"мочь", L"должен", L"нужно", L"надо", L"можно", L"нельзя", L"очень", L"много",
    L"мало", L"больше", L"меньше", L"самый", L"тоже", L"также", L"только", L"уже", L"еще", L"сейчас",
    L"сегодня", L"вчера", L"завтра", L"утро", L"вечер", L"ночь", L"день", L"неделя", L"месяц", L"год",
    L"время", L"час", L"минута", L"секунда", L"дом", L"работа", L"школа", L"университет", L"город", L"страна",
    L"улица", L"дорога", L"машина", L"поезд", L"самолет", L"погода", L"солнце", L"луна", L"звезда", L"небо",
    L"дождь", L"снег", L"ветер", L"свет", L"темно", L"красный", L"зеленый", L"синий", L"черный", L"белый",
    L"желтый", L"большой", L"маленький", L"длинный", L"короткий", L"высокий", L"низкий", L"старый", L"новый", L"молодой",
    L"быстрый", L"медленный", L"горячий", L"холодный", L"твердый", L"мягкий", L"легкий", L"трудный", L"правильный", L"левый",
    L"правый", L"одинаковый", L"разный", L"каждый", L"хороший", L"лучший", L"плохой", L"красивый", L"счастливый", L"грустный",
    L"любовь", L"ненависть", L"жизнь", L"смерть", L"человек", L"люди", L"мужчина", L"женщина", L"мальчик", L"девочка",
    L"ребенок", L"дети", L"мать", L"отец", L"брат", L"сестра", L"друг", L"подруга", L"собака", L"кошка",
    L"птица", L"рыба", L"дерево", L"цветок", L"еда", L"напиток", L"пить", L"спать", L"просыпаться", L"голова",
    L"рука", L"глаз", L"ухо", L"рот", L"сердце", L"слово", L"буква", L"число", L"страница", L"строка",
    L"список", L"группа", L"часть", L"место", L"точка", L"конец", L"сторона", L"верх", L"низ", L"перед",
    L"зад", L"середина", L"центр", L"комната", L"дверь", L"стена", L"пол", L"потолок", L"окно", L"стол",
    L"стул", L"кровать", L"кухня", L"сад", L"парк", L"магазин", L"рынок", L"офис", L"компания", L"бизнес",
    L"дело", L"начальник", L"команда", L"игра", L"спорт", L"музыка", L"песня", L"фильм", L"фотография", L"картина",
    L"цвет", L"форма", L"размер", L"вес", L"высота", L"длина", L"ширина", L"скорость", L"сила", L"энергия",
    L"давление", L"температура", L"уровень", L"значение", L"результат", L"причина", L"следствие", L"проблема", L"вопрос", L"ответ",
    L"идея", L"план", L"цель", L"правило", L"закон", L"порядок", L"система", L"процесс", L"метод", L"способ",
    L"стиль", L"тип", L"вид", L"класс", L"пример", L"модель", L"копия", L"оригинал", L"настоящий", L"открытый",
    L"секретный", L"безопасный", L"опасность", L"риск", L"шанс", L"удача", L"судьба", L"будущее", L"прошлое", L"настоящее",
    L"история", L"культура", L"язык", L"народ", L"государство", L"правительство", L"президент", L"война", L"мир", L"армия",
    L"полиция", L"врач", L"медсестра", L"учитель", L"студент", L"наука", L"искусство", L"математика", L"физика", L"химия",
    L"биология", L"география", L"русский", L"английский", L"понедельник", L"вторник", L"среда", L"четверг", L"пятница", L"суббота",
    L"воскресенье", L"январь", L"февраль", L"март", L"апрель", L"май", L"июнь", L"июль", L"август", L"сентябрь",
    L"октябрь", L"ноябрь", L"декабрь", L"ноль", L"один", L"два", L"три", L"четыре", L"пять", L"шесть",
    L"семь", L"восемь", L"девять", L"десять", L"сто", L"тысяча", L"миллион", L"клавиатура", L"раскладка", L"переключить",
    L"программа", L"компьютер", L"сообщение", L"файл", L"помощь", L"доброе", L"добрый", L"извините", L"простите", L"конечно",
    L"наверное", L"возможно", L"обязательно", L"потом", L"всегда", L"никогда", L"иногда", L"часто", L"редко", L"вместе",
    L"отдельно", L"здесь", L"там", L"тут", L"куда", L"откуда", L"сколько", L"чей", L"свой", L"этот",
    L"тот", L"такой", L"любой", L"другой", L"иной", L"сам", L"единственный", L"первый", L"второй", L"третий",
    L"последний", L"следующий", L"прошлый", L"будущий", L"худший", L"сейчас", L"настройки", L"окно", L"кнопка", L"текст",
    L"слово", L"буквы", L"нажмите", L"введите", L"поиск", L"найти", L"открыть", L"закрыть", L"сохранить", L"выход",
    L"запуск", L"звук", L"включить", L"выключить", L"автозапуск", L"помогите", L"подскажите", L"ответьте", L"напишите", L"скажите",
};

const wchar_t* kEnBigrams[] = {
    L"th", L"he", L"in", L"er", L"an", L"re", L"on", L"at", L"en", L"nd",
    L"ti", L"es", L"or", L"te", L"of", L"ed", L"is", L"it", L"al", L"ar",
    L"st", L"to", L"nt", L"ng", L"se", L"ha", L"as", L"ou", L"io", L"le",
    L"ve", L"co", L"me", L"de", L"hi", L"ri", L"ro", L"ic", L"ne", L"ea",
    L"ra", L"ce", L"li", L"ch", L"ll", L"be", L"ma", L"si", L"om", L"ur",
    L"ca", L"el", L"ta", L"la", L"ns", L"di", L"fo", L"ho", L"pe", L"ec",
    L"pr", L"no", L"ct", L"us", L"ac", L"il", L"tr", L"ly", L"we", L"ge",
    L"lo", L"ri", L"ss", L"oo", L"tt", L"ee", L"dd", L"rr", L"ff", L"mm",
    L"nn", L"pp", L"cc", L"bb", L"gg", L"zz", L"kk", L"ay", L"ai", L"au",
    L"aw", L"ay", L"ew", L"ey", L"ow", L"oy", L"uy", L"gh", L"ph", L"wh",
    L"sh", L"ck", L"qu", L"wr", L"kn", L"gh", L"ght", L"igh", L"tion", L"ing",
    L"ght", L"ull", L"ell", L"all", L"ill", L"oll", L"ight", L"ould", L"ound", L"ance",
};

const wchar_t* kRuBigrams[] = {
    L"ст", L"но", L"то", L"на", L"ен", L"ов", L"ни", L"ра", L"во", L"ко",
    L"ро", L"пр", L"ос", L"го", L"по", L"че", L"ре", L"не", L"те", L"ал",
    L"ер", L"ол", L"ан", L"ин", L"ор", L"ла", L"ли", L"ль", L"ле", L"ло",
    L"ва", L"ве", L"ви", L"вы", L"да", L"де", L"ди", L"до", L"ду", L"ка",
    L"ке", L"ки", L"ко", L"ку", L"ма", L"ме", L"ми", L"мо", L"му", L"ны",
    L"са", L"се", L"си", L"со", L"су", L"та", L"ти", L"ту", L"ты", L"ха",
    L"хо", L"ху", L"ца", L"це", L"ци", L"ча", L"чи", L"чу", L"ша", L"ше",
    L"ши", L"шо", L"щу", L"ща", L"ще", L"щи", L"жа", L"же", L"жи", L"жо",
    L"жу", L"за", L"зе", L"зи", L"зо", L"зу", L"ба", L"бе", L"би", L"бо",
    L"бу", L"га", L"ге", L"ги", L"го", L"гу", L"па", L"пе", L"пи", L"пу",
    L"пл", L"кр", L"бр", L"гр", L"др", L"тр", L"фр", L"вр", L"сл", L"см",
    L"сн", L"сп", L"св", L"зв", L"зд", L"ск", L"шк", L"мн", L"тн", L"дн",
    L"вн", L"кн", L"гн", L"пн", L"бн", L"чн", L"шн", L"жн", L"зн", L"рн",
    L"лн", L"сн", L"тс", L"дс", L"нс", L"рс", L"лс", L"мс", L"вс", L"бс",
    L"нн", L"сс", L"тт", L"лл", L"мм", L"кк", L"пп", L"рр", L"вв", L"дд",
    L"ее", L"ии", L"аа", L"оо", L"уу", L"ыы", L"яя", L"юю", L"ёё", L"ээ",
    L"ри", L"ив", L"ве", L"ет", L"ру", L"аж", L"ей", L"ий",
    L"ой", L"ый", L"ей", L"ая", L"яя", L"ое", L"ее", L"ые", L"ие", L"ую",
    L"юю", L"ого", L"его", L"ому", L"ему", L"ыми", L"ими", L"ать", L"ять", L"ить",
    L"еть", L"уть", L"оть", L"ться", L"тся", L"ешь", L"ишь", L"ает", L"яет", L"ует",
    L"ист", L"ость", L"есть", L"ение", L"ание", L"ство", L"тель", L"ник", L"ов", L"ев",
};

bool isCyr(wchar_t c) { return c >= 0x0400 && c <= 0x04FF; }
bool isLat(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}
bool isRuVowel(wchar_t c) {
    return c == L'а' || c == L'е' || c == L'ё' || c == L'и' || c == L'о' ||
           c == L'у' || c == L'ы' || c == L'э' || c == L'ю' || c == L'я';
}
bool isEnVowel(wchar_t c) {
    return c == L'a' || c == L'e' || c == L'i' || c == L'o' || c == L'u' ||
           c == L'y';
}

struct WordSets {
    std::unordered_set<std::wstring> en;
    std::unordered_set<std::wstring> ru;
    std::unordered_set<std::wstring> enBigrams;
    std::unordered_set<std::wstring> ruBigrams;

    WordSets() {
        for (const wchar_t* w : kEnWords) en.insert(std::wstring(w));
        for (const wchar_t* w : kRuWords) ru.insert(std::wstring(w));
        for (const wchar_t* b : kEnBigrams) enBigrams.insert(std::wstring(b));
        for (const wchar_t* b : kRuBigrams) ruBigrams.insert(std::wstring(b));
    }
};

const WordSets& sets() {
    static const WordSets s;
    return s;
}

std::wstring lower(const std::wstring& w) {
    std::wstring out;
    out.reserve(w.size());
    for (wchar_t c : w) out.push_back(uc::toLower(c));
    return out;
}

bool dictLookup(const std::wstring& lowerWord, Lang lang) {
    const auto& s = sets();
    const auto& set = (lang == Lang::En) ? s.en : s.ru;
    if (set.find(lowerWord) != set.end()) return true;
    // stem / short suffix tolerance for longer words
    if (lowerWord.size() >= 5) {
        for (size_t cut = 1; cut <= 2; ++cut) {
            std::wstring base = lowerWord.substr(0, lowerWord.size() - cut);
            if (base.size() >= 4 && set.find(base) != set.end()) return true;
        }
    }
    return false;
}

// Heuristic score in [-1, 1]: share of known bigrams with penalty for unknown
// ones, and a penalty for words without vowels.
double heuristicScore(const std::wstring& lowerWord, Lang lang) {
    if (lowerWord.size() < 2) return 0.0;
    const auto& s = sets();
    const auto& bigrams = (lang == Lang::En) ? s.enBigrams : s.ruBigrams;
    bool (*isVowel)(wchar_t) = (lang == Lang::En) ? isEnVowel : isRuVowel;

    int known = 0;
    int unknown = 0;
    for (size_t i = 0; i + 1 < lowerWord.size(); ++i) {
        wchar_t b[3] = {lowerWord[i], lowerWord[i + 1], 0};
        std::wstring bg(b);
        if (bigrams.find(bg) != bigrams.end())
            ++known;
        else
            ++unknown;
    }
    int pairs = known + unknown;
    double score = (unknown == 0 && pairs > 0)
                       ? 1.0
                       : (static_cast<double>(known) - 0.8 * unknown) / pairs;
    bool hasVowel = false;
    for (wchar_t c : lowerWord)
        if (isVowel(c)) {
            hasVowel = true;
            break;
        }
    if (!hasVowel) score -= 0.5;
    if (score > 1.0) score = 1.0;
    if (score < -1.0) score = -1.0;
    return score;
}

} // namespace

bool isLetterWord(const std::wstring& word) {
    if (word.empty()) return false;
    for (wchar_t c : word)
        if (!isCyr(c) && !isLat(c)) return false;
    return true;
}

bool looksValid(const std::wstring& word, Lang lang) {
    if (!isLetterWord(word)) return false;
    if (lang == Lang::Ru && !converter::hasCyrillic(word)) return false;
    if (lang == Lang::En && !converter::hasLatin(word)) return false;
    std::wstring lw = lower(word);
    if (dictLookup(lw, lang)) return true;
    return heuristicScore(lw, lang) >= 0.55;
}

Decision detect(const std::wstring& word, Lang currentLayout) {
    (void)currentLayout;
    if (!isLetterWord(word)) return Decision::Keep;

    bool cyr = converter::hasCyrillic(word);
    bool lat = converter::hasLatin(word);
    if (cyr && lat) return Decision::Keep; // mixed script, do not touch

    Lang script = cyr ? Lang::Ru : Lang::En;
    Lang other = converter::opposite(script);
    std::wstring lw = lower(word);

    // If the word already looks like a real word in its own script, keep it.
    if (dictLookup(lw, script) || heuristicScore(lw, script) >= 0.55)
        return Decision::Keep;

    if (word.size() < 3) return Decision::Keep;

    std::wstring candidate = lower(converter::convert(word, script, other));
    bool candidateOk = false;
    if (dictLookup(candidate, other)) {
        candidateOk = true;
    } else if (word.size() >= 4) {
        double sc = heuristicScore(lw, script);
        double cc = heuristicScore(candidate, other);
        candidateOk = (cc >= 0.6 && sc <= 0.15 && (cc - sc) >= 0.45);
    }
    if (!candidateOk) return Decision::Keep;

    return (other == Lang::Ru) ? Decision::SwitchToRu : Decision::SwitchToEn;
}

} // namespace detector
