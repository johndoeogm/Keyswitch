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
    // Frequent short words and common forms.
    L"a", L"i", L"is", L"are", L"was", L"were", L"been", L"being", L"am",
    L"has", L"had", L"does", L"did", L"done", L"doing", L"will", L"would",
    L"shall", L"should", L"can", L"could", L"may", L"might", L"must",
    L"this", L"that", L"these", L"those", L"here", L"there", L"where",
    L"when", L"why", L"how", L"who", L"whom", L"whose", L"which", L"what",
    L"and", L"or", L"but", L"if", L"then", L"else", L"because", L"so",
    L"not", L"no", L"yes", L"ok", L"okay", L"kb", L"please", L"thanks", L"thank",
    L"some", L"any", L"all", L"both", L"each", L"every", L"other", L"another",
    L"mine", L"yours", L"hers", L"ours", L"theirs", L"myself", L"yourself",
    L"himself", L"herself", L"itself", L"ourselves", L"themselves",
    L"about", L"above", L"across", L"after", L"against", L"along", L"among",
    L"around", L"before", L"behind", L"below", L"beneath", L"beside", L"between",
    L"beyond", L"during", L"except", L"inside", L"outside", L"through", L"under",
    L"until", L"upon", L"within", L"without", L"toward", L"towards",
    L"already", L"always", L"again", L"still", L"even", L"ever", L"never",
    L"often", L"sometimes", L"usually", L"rarely", L"soon", L"later", L"now",
    L"today", L"tomorrow", L"yesterday", L"maybe", L"perhaps", L"probably",
    L"almost", L"enough", L"too", L"very", L"really", L"quite", L"rather",
    L"quickly", L"slowly", L"easily", L"simply", L"actually", L"finally",
    L"something", L"anything", L"nothing", L"everything", L"someone", L"anyone",
    L"everyone", L"nobody", L"somebody", L"anybody", L"everybody",
    L"think", L"know", L"understand", L"remember", L"forget", L"believe",
    L"want", L"need", L"like", L"love", L"hate", L"prefer", L"choose",
    L"try", L"use", L"make", L"take", L"give", L"get", L"put", L"keep",
    L"find", L"lose", L"leave", L"stay", L"move", L"turn", L"change", L"grow",
    L"begin", L"finish", L"continue", L"stop", L"start", L"open", L"close",
    L"create", L"delete", L"remove", L"add", L"edit", L"update", L"check",
    L"show", L"hide", L"enable", L"disable", L"install", L"uninstall",
    L"run", L"launch", L"execute", L"process", L"handle", L"event", L"error",
    L"warning", L"debug", L"release", L"build", L"source", L"branch", L"commit",
    L"merge", L"push", L"pull", L"clone", L"repository", L"project", L"package",
    L"module", L"class", L"object", L"function", L"method", L"variable",
    L"constant", L"string", L"integer", L"boolean", L"array", L"list", L"map",
    L"vector", L"pointer", L"memory", L"thread", L"mutex", L"lock", L"queue",
    L"stack", L"heap", L"cache", L"buffer", L"input", L"output", L"stream",
    L"server", L"client", L"request", L"response", L"network", L"connection",
    L"password", L"username", L"account", L"profile", L"setting", L"option",
    L"version", L"update", L"download", L"upload", L"install", L"setup",
    L"app", L"application", L"service", L"driver", L"plugin", L"extension",
    L"language", L"layout", L"keyboard", L"mouse", L"screen", L"monitor",
    L"system", L"windows", L"linux", L"android", L"mobile", L"desktop",
    L"laptop", L"tablet", L"server", L"cloud", L"backup", L"restore",
    L"report", L"document", L"spreadsheet", L"presentation", L"folder", L"file",
    L"directory", L"path", L"name", L"size", L"date", L"time", L"year",
    L"month", L"week", L"hour", L"minute", L"second", L"morning", L"evening",
    L"night", L"today", L"tomorrow", L"yesterday", L"weekend", L"holiday",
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
    L"тыква", L"арбуз", L"лук", L"сыр", L"чай", L"кофе", L"мясо", L"яйцо", L"урок", L"лев",
    L"сын", L"сон", L"дочь", L"мышь", L"сайт", L"вкус", L"лампа", L"часы", L"мечта", L"телефон",
    L"счастье", L"продукты", L"фрукты", L"отпуск",
    L"ёж", L"её", L"всё", L"ещё", L"мёд", L"лёд", L"ёлка",
    // Short function words and frequent forms that are easy to mistype.
    L"не", L"ни", L"бы", L"ли", L"же", L"в", L"во", L"к", L"ко", L"с", L"со",
    L"у", L"о", L"об", L"а", L"и", L"но", L"ну", L"вот", L"из", L"до", L"за",
    L"по", L"на", L"от", L"под", L"над", L"при", L"для", L"без", L"через",
    L"между", L"после", L"перед", L"около", L"вокруг", L"так", L"там", L"тут",
    L"где", L"кто", L"что", L"чем", L"тем", L"том", L"этом", L"эта", L"эти",
    L"тех", L"всех", L"всем", L"всей", L"сам", L"сама", L"сами", L"себя",
    L"себе", L"собой", L"мне", L"меня", L"мной", L"тебе", L"тебя", L"тобой",
    L"ему", L"его", L"им", L"нем", L"ней", L"нее", L"них", L"нам", L"нас",
    L"вас", L"вам", L"ими", L"ею", L"она", L"оно", L"они", L"мы", L"вы",
    L"ты", L"он", L"мой", L"моя", L"мои", L"моё", L"твой", L"твоя", L"свой",
    L"своя", L"свои", L"наш", L"наша", L"наши", L"ваш", L"ваша", L"ваши",
    L"этот", L"эта", L"это", L"тот", L"та", L"те", L"такой", L"такая",
    L"такое", L"такие", L"какой", L"какая", L"какое", L"какие", L"каких",
    L"какому", L"который", L"которая", L"которое", L"которые", L"которых",
    L"если", L"или", L"чтобы", L"чтоб", L"потому", L"поэтому", L"зато",
    L"причём", L"причем", L"также", L"тоже", L"только", L"даже", L"уже",
    L"ещё", L"еще", L"всегда", L"никогда", L"иногда", L"часто", L"редко",
    L"сейчас", L"теперь", L"потом", L"сначала", L"потом", L"здесь", L"туда",
    L"сюда", L"оттуда", L"отсюда", L"куда", L"откуда", L"почему", L"зачем",
    L"сколько", L"столько", L"несколько", L"много", L"мало", L"немного",
    L"очень", L"совсем", L"вполне", L"почти", L"вдруг", L"опять", L"снова",
    L"можно", L"нельзя", L"нужно", L"надо", L"должен", L"должна", L"должны",
    L"быть", L"был", L"была", L"было", L"были", L"будет", L"будут", L"буду",
    L"будешь", L"будем", L"будете", L"есть", L"нет", L"да", L"ага", L"угу",
    L"скажи", L"скажите", L"дай", L"дайте", L"иди", L"идите", L"смотри",
    L"смотрите", L"покажи", L"покажите", L"помоги", L"помогите", L"возьми",
    L"возьмите", L"оставь", L"оставьте", L"сделай", L"сделайте", L"делай",
    L"делайте", L"пиши", L"пишите", L"читай", L"читайте", L"пойдём", L"пойдем",
    L"пошли", L"хватит", L"ладно", L"хорошо", L"плохо", L"верно", L"неверно",
    L"правильно", L"неправильно", L"понятно", L"непонятно", L"конечно",
    L"возможно", L"наверное", L"наверно", L"обязательно", L"например",
    L"внимание", L"спасибо", L"пожалуйста", L"извини", L"извините",
    L"прости", L"простите", L"здравствуй", L"здравствуйте", L"привет",
    L"пока", L"до", L"свидания", L"доброе", L"добрый", L"доброе", L"утро",
    L"вечер", L"день", L"ночи",
    // Two-letter Russian words: prepositions, particles, pronouns, notes,
    // interjections and short nouns. They enable auto-switching for tokens
    // such as "fe" -> "ау", "yt" -> "не", "lj" -> "до".
    L"ад", L"аж", L"аи", L"ай", L"ас", L"ах", L"ау", L"ба", L"бы", L"в", L"во",
    L"вы", L"да", L"де", L"до", L"ей", L"ем", L"же", L"за", L"и", L"из", L"ил",
    L"им", L"их", L"к", L"ко", L"ли", L"ля", L"ми", L"на", L"не", L"ни", L"но",
    L"ну", L"о", L"об", L"ой", L"он", L"от", L"ох", L"па", L"пи", L"по", L"ре",
    L"с", L"си", L"со", L"та", L"те", L"то", L"ту", L"ты", L"у", L"уж", L"ум",
    L"ус", L"ух", L"фа", L"ха", L"хи", L"щи", L"эй", L"эх", L"юг", L"яд", L"яр",
    // Three-letter Russian words.
    L"ага", L"акт", L"али", L"аут", L"ахи", L"бай", L"бак", L"бал", L"бан",
    L"бар", L"бас", L"бах", L"бег", L"бек", L"бес", L"бей", L"бит", L"боа",
    L"боб", L"бог", L"бой", L"бок", L"бор", L"бот", L"бра", L"бум", L"бур",
    L"бык", L"быт", L"вар", L"век", L"вес", L"вид", L"вон", L"вор", L"все",
    L"вся", L"вуз", L"вяз", L"гад", L"газ", L"гам", L"ген", L"гид", L"гол",
    L"гон", L"гоп", L"гуж", L"дал", L"дам", L"дар", L"два", L"две", L"дед",
    L"дно", L"дог", L"док", L"дол", L"дом", L"дон", L"дот", L"душ", L"дым",
    L"еда", L"еле", L"ерш", L"ест", L"ешь", L"жар", L"жир", L"жил", L"жук",
    L"зал", L"зев", L"зло", L"зов", L"зря", L"зуб", L"иго", L"иди", L"икс",
    L"или", L"имя", L"ион", L"иск", L"ишь", L"как", L"кал", L"кап", L"кем",
    L"кит", L"код", L"кол", L"ком", L"кон", L"коп", L"кор", L"кот", L"куб",
    L"кум", L"лад", L"лаз", L"лак", L"лев", L"лег", L"лед", L"лей", L"лес",
    L"лет", L"лещ", L"лик", L"лис", L"лоб", L"лов", L"лог", L"лом", L"лот",
    L"луг", L"лук", L"луч", L"маг", L"май", L"мак", L"мал", L"мат", L"мах",
    L"мед", L"меж", L"мел", L"меч", L"миг", L"мир", L"миф", L"мол", L"мор",
    L"муж", L"мул", L"мыс", L"над", L"нам", L"нас", L"наш", L"нем", L"нет",
    L"низ", L"нож", L"нос", L"нут", L"оба", L"ода", L"око", L"она", L"они",
    L"оно", L"оса", L"ось", L"паз", L"пал", L"пан", L"пар", L"пас", L"пей",
    L"пес", L"пик", L"пир", L"пли", L"пол", L"поп", L"пот", L"при", L"про",
    L"пуд", L"пук", L"пуп", L"пыл", L"раб", L"рад", L"раж", L"раз", L"рай",
    L"рак", L"рев", L"рей", L"рис", L"риф", L"ров", L"рог", L"род", L"рок",
    L"ром", L"рос", L"рот", L"ряд", L"сад", L"сан", L"сей", L"сел", L"сет",
    L"сны", L"сок", L"сом", L"сон", L"сор", L"суд", L"сук", L"сыр", L"сыт",
    L"сэр", L"таз", L"так", L"там", L"тик", L"тир", L"тис", L"тих",
    L"тля", L"ток", L"том", L"тон", L"три", L"туг", L"туп", L"тур", L"тут",
    L"тыл", L"тюк", L"увы", L"усы", L"уха", L"ухо", L"уши", L"фан", L"фас",
    L"фат", L"фен", L"фея", L"фон", L"хан", L"ход", L"хор", L"худ", L"хук",
    L"цех", L"чан", L"час", L"чат", L"чей", L"чек", L"чет", L"чин", L"чип",
    L"чуб", L"чум", L"шаг", L"шар", L"шеф", L"шик", L"шип", L"шов", L"шок",
    L"шум", L"шут", L"щит", L"эго", L"эра", L"эхо", L"юла", L"язь", L"як",
    L"яма", L"ямб", L"ярд", L"ять",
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
    // Productive Cyrillic syllable pairs (C+V / V+C, signs). They are valid
    // but weaker evidence than the explicitly listed frequent bigrams, so
    // they contribute only a partial weight to the heuristic score.
    std::unordered_set<std::wstring> ruProductive;

    WordSets() {
        for (const wchar_t* w : kEnWords) en.insert(std::wstring(w));
        for (const wchar_t* w : kRuWords) ru.insert(std::wstring(w));
        for (const wchar_t* b : kEnBigrams) enBigrams.insert(std::wstring(b));
        for (const wchar_t* b : kRuBigrams) ruBigrams.insert(std::wstring(b));

        auto addProd = [this](wchar_t a, wchar_t b) {
            wchar_t pair[3] = {a, b, 0};
            ruProductive.insert(std::wstring(pair));
        };
        static const wchar_t kVowels[] = L"аеёиоуыэюя";
        static const wchar_t kConsonants[] = L"бвгджзйклмнпрстфхцчшщ";
        for (const wchar_t* c = kConsonants; *c; ++c) {
            for (const wchar_t* v = kVowels; *v; ++v) {
                addProd(*c, *v);
                addProd(*v, *c);
            }
            // Signs follow a consonant (ль, нь, бъ, ...).
            addProd(*c, L'ь');
            addProd(*c, L'ъ');
            // A soft sign may be followed by a consonant in derived forms
            // (большой, письмо, кольцо, ...).
            for (const wchar_t* d = kConsonants; *d; ++d) addProd(L'ь', *d);
        }
        // Signs before iotated vowels (ья, ье, ьё, ью, ьи; ъе, ...).
        for (const wchar_t* v = L"еёиюя"; *v; ++v) {
            addProd(L'ь', *v);
            addProd(L'ъ', *v);
        }
        // Common Russian consonant clusters (strong evidence on their own).
        static const wchar_t* kRuClusters[] = {
            L"рт", L"кт", L"фт", L"тв", L"дв", L"кв", L"зл", L"зм", L"зр", L"бл",
            L"гл", L"жд", L"рк", L"лк", L"рг", L"нк", L"нд", L"нт", L"нч", L"рч",
            L"лч", L"мч", L"рж", L"дк", L"тк", L"пт", L"гд", L"бд", L"вт", L"лт",
            L"мт", L"цк", L"цт", L"чк", L"чл", L"шл", L"шв", L"хл", L"хр", L"хв",
            L"пл", L"кл", L"тл", L"дл", L"фл", L"сф", L"вх", L"сх", L"вш", L"вж",
            L"вз", L"нз", L"рз", L"бз", L"мл", L"мр", L"мв", L"мг", L"мк", L"мс",
            L"мт", L"мф", L"мц", L"мш", L"лг", L"лд", L"лм", L"лп", L"лх", L"лж",
            L"лб", L"лз", L"лш", L"рб", L"рв", L"рд", L"рл", L"рм", L"рп", L"рс",
            L"рф", L"рц", L"рш", L"нв", L"нг", L"нж", L"нм", L"нр", L"нф", L"нш",
            L"гз", L"гм", L"гн", L"бс", L"бк", L"бц", L"бч", L"бш", L"вк", L"вп",
            L"вф", L"вц", L"вч", L"вщ", L"зг", L"зк", L"зс", L"зц", L"зч", L"зш",
            L"сг", L"сж", L"сз", L"ср", L"сц", L"сш", L"сщ", L"тс", L"тц", L"тч",
            L"тш", L"тщ", L"цп", L"цв", L"цн", L"чс", L"чш", L"шп", L"шт", L"шр",
            L"щв", L"щн", L"щр", L"пк", L"пс", L"пф", L"пч", L"пш", L"пь", L"фс",
            L"фк", L"фь", L"хс", L"хт", L"хь", L"гв", L"гд", L"бр", L"гр", L"др",
            L"тр", L"фр", L"вр", L"кр", L"пр", L"сл", L"см", L"сн", L"сп", L"св",
            L"зв", L"зд", L"ск", L"шк", L"мн", L"тн", L"дн", L"вн", L"кн", L"гн",
            L"пн", L"бн", L"чн", L"шн", L"жн", L"зн", L"рн", L"лн", L"нс", L"рс",
            L"лс", L"мс", L"вс", L"сд", L"сб", L"сз", L"сй", L"бд", L"вб",
            L"гб", L"дб", L"жб", L"зб", L"кб", L"бж", L"бз", L"вз", L"гз",
            L"дз", L"жз", L"кз", L"мз", L"нз", L"пз", L"рз", L"сз", L"тз",
            L"фз", L"хз", L"цз", L"чз", L"шз", L"щз",
        };
        for (const wchar_t* b : kRuClusters) ruBigrams.insert(std::wstring(b));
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

bool isWordToken(const std::wstring& word) {
    if (word.empty()) return false;
    bool hasLetter = false;
    bool hasConvertibleSymbol = false;
    for (wchar_t c : word) {
        if (isCyr(c) || isLat(c)) {
            hasLetter = true;
            continue;
        }
        if (!converter::isLayoutSymbol(c)) return false;
        // "`;" (ёж), "." (ю), etc.: some tokens consist only of layout
        // punctuation because their letters live on the other layout.
        if (isCyr(converter::mapChar(c, Lang::En, Lang::Ru)))
            hasConvertibleSymbol = true;
    }
    return hasLetter || hasConvertibleSymbol;
}

std::wstring lettersOnly(const std::wstring& word) {
    std::wstring out;
    out.reserve(word.size());
    for (wchar_t c : word)
        if (isCyr(c) || isLat(c)) out.push_back(c);
    return out;
}

std::wstring stripTrailingPunctuation(const std::wstring& word) {
    static const wchar_t kPunct[] = L".,!?;:";
    size_t end = word.size();
    while (end > 0) {
        bool isPunct = false;
        for (const wchar_t* p = kPunct; *p; ++p)
            if (*p == word[end - 1]) {
                isPunct = true;
                break;
            }
        if (!isPunct) break;
        --end;
    }
    return word.substr(0, end);
}

bool allLettersOfScript(const std::wstring& word, Lang lang) {
    if (word.empty()) return false;
    for (wchar_t c : word) {
        if (lang == Lang::Ru ? !isCyr(c) : !isLat(c)) return false;
    }
    return true;
}

bool endsWith(const std::wstring& w, const wchar_t* suffix) {
    size_t len = wcslen(suffix);
    return w.size() > len &&
           w.compare(w.size() - len, len, suffix) == 0;
}

bool startsWith(const std::wstring& w, const wchar_t* prefix) {
    size_t len = wcslen(prefix);
    return w.size() > len && w.compare(0, len, prefix) == 0;
}

bool containsWord(const std::unordered_set<std::wstring>& set,
                  const std::wstring& word) {
    return word.size() >= 2 && set.find(word) != set.end();
}

bool ruMorphMatch(const std::wstring& w,
                  const std::unordered_set<std::wstring>& set) {
    if (w.size() < 2) return false;
    if (set.find(w) != set.end()) return true;

    // Noun/adjective suffix tolerance: "ёжик" = "ёж" + "ик",
    // "привета" = "привет" + "а".
    if (w.size() >= 4) {
        static const wchar_t* kRuSuffixes[] = {
            L"ик", L"ек", L"ок", L"ка", L"ки", L"ку", L"ке", L"иц", L"иха",
            L"ов", L"ев", L"ам", L"ям", L"ах", L"ях", L"ом", L"ем", L"ой",
            L"ей", L"ый", L"ий", L"ая", L"яя", L"ое", L"ее", L"ые", L"ие",
            L"ую", L"юю", L"ого", L"его", L"ому", L"ему", L"ыми", L"ими",
            L"иями", L"ями", L"ами", L"иях", L"ях", L"ах", L"ость", L"есть",
            L"ать", L"ять", L"ить", L"еть", L"ут", L"ют", L"ат", L"ят",
            L"ет", L"ит", L"ал", L"ял", L"ил", L"ел", L"ает", L"яет",
            L"ует", L"ист", L"ник", L"к", L"а", L"я", L"у", L"ю", L"е",
            L"ы", L"и", L"ь",
        };
        for (const wchar_t* suf : kRuSuffixes) {
            if (!endsWith(w, suf)) continue;
            size_t len = wcslen(suf);
            if (w.size() <= len) continue;
            std::wstring base = w.substr(0, w.size() - len);
            if (containsWord(set, base)) return true;
        }
    }
    if (w.size() >= 5) {
        for (size_t cut = 1; cut <= 2; ++cut) {
            std::wstring base = w.substr(0, w.size() - cut);
            if (base.size() >= 4 && set.find(base) != set.end()) return true;
        }
    }
    if (w.size() < 4) return false;

    auto tryStem = [&](size_t cut,
                       std::initializer_list<const wchar_t*> endings) {
        if (w.size() <= cut) return false;
        std::wstring base = w.substr(0, w.size() - cut);
        if (base.size() < 3) return false;
        for (const wchar_t* e : endings)
            if (set.find(base + e) != set.end()) return true;
        return false;
    };
    auto stemOf = [&](size_t cut) {
        return w.substr(0, w.size() - cut);
    };
    auto checkStem = [&](const std::wstring& base,
                         std::initializer_list<const wchar_t*> endings) {
        if (base.size() < 3) return false;
        for (const wchar_t* e : endings)
            if (set.find(base + e) != set.end()) return true;
        return false;
    };

    // Imperatives: "сделай" -> "сделать", "читайте" -> "читать",
    // "рисуй" -> "рисовать", "смотри" -> "смотреть".
    if (endsWith(w, L"ай") && tryStem(2, {L"ать"})) return true;
    if (endsWith(w, L"яй") && tryStem(2, {L"ять"})) return true;
    if (endsWith(w, L"уй") && tryStem(2, {L"овать"})) return true;
    if (endsWith(w, L"юй") && tryStem(2, {L"евать"})) return true;
    if (endsWith(w, L"ей") && tryStem(2, {L"еть", L"ить"})) return true;
    if (endsWith(w, L"ите") && tryStem(3, {L"ить", L"еть", L"ать", L"ять"})) return true;
    if (endsWith(w, L"йте") && tryStem(3, {L"ать", L"ять"})) return true;
    if (endsWith(w, L"и")) {
        if (tryStem(1, {L"ить", L"еть", L"ать"})) return true;
    }

    // Past tense: "сделал" -> "сделать", "говорил" -> "говорить",
    // "смотрел" -> "смотреть", "писал" -> "писать".
    if (endsWith(w, L"ал") && tryStem(2, {L"ать"})) return true;
    if (endsWith(w, L"ял") && tryStem(2, {L"ять"})) return true;
    if (endsWith(w, L"ил") && tryStem(2, {L"ить"})) return true;
    if (endsWith(w, L"ел") && tryStem(2, {L"еть", L"ить"})) return true;
    if (endsWith(w, L"ыл") && tryStem(2, {L"ыть"})) return true;
    if (endsWith(w, L"ол") && tryStem(2, {L"оть"})) return true;
    if (endsWith(w, L"ала") && tryStem(3, {L"ать"})) return true;
    if (endsWith(w, L"яла") && tryStem(3, {L"ять"})) return true;
    if (endsWith(w, L"ила") && tryStem(3, {L"ить"})) return true;
    if (endsWith(w, L"ела") && tryStem(3, {L"еть", L"ить"})) return true;

    // Present/future and plural forms.
    if (endsWith(w, L"ает") || endsWith(w, L"ают") || endsWith(w, L"аешь") ||
        endsWith(w, L"аем") || endsWith(w, L"аете")) {
        size_t cut = endsWith(w, L"аете") ? 4 : (endsWith(w, L"аешь") ? 4 :
                     (endsWith(w, L"ают") || endsWith(w, L"ает") ? 3 : 3));
        if (endsWith(w, L"аем")) cut = 3;
        return checkStem(stemOf(cut), {L"ать"});
    }
    if (endsWith(w, L"яет") || endsWith(w, L"яют") || endsWith(w, L"яешь") ||
        endsWith(w, L"яем") || endsWith(w, L"яете")) {
        size_t cut = endsWith(w, L"яете") ? 4 : (endsWith(w, L"яешь") ? 4 :
                     (endsWith(w, L"яем") ? 3 : 3));
        return checkStem(stemOf(cut), {L"ять"});
    }
    if (endsWith(w, L"ует") || endsWith(w, L"уют") || endsWith(w, L"уешь") ||
        endsWith(w, L"уем") || endsWith(w, L"уете"))
        return tryStem(endsWith(w, L"уешь") || endsWith(w, L"уете") ? 4 : 3,
                       {L"овать"});
    if (endsWith(w, L"юет") || endsWith(w, L"юют") || endsWith(w, L"юешь") ||
        endsWith(w, L"юем") || endsWith(w, L"юете"))
        return tryStem(endsWith(w, L"юешь") || endsWith(w, L"юете") ? 4 : 3,
                       {L"евать"});
    static const wchar_t* kShortVerbEndings[] = {
        L"ишь", L"ешь", L"ите", L"ете", L"ит", L"ет", L"ат", L"ят",
        L"ут", L"ют", L"им", L"ем",
    };
    for (const wchar_t* e : kShortVerbEndings) {
        if (endsWith(w, e))
            return tryStem(wcslen(e), {L"ить", L"еть", L"ать", L"ять",
                                       L"уть", L"оть", L"ыть"});
    }
    return false;
}

bool enMorphMatch(const std::wstring& w,
                  const std::unordered_set<std::wstring>& set) {
    if (w.size() < 3) return false;
    if (set.find(w) != set.end()) return true;
    auto has = [&](const std::wstring& s) {
        return containsWord(set, s);
    };
    auto trim = [&](size_t cut) {
        return w.substr(0, w.size() - cut);
    };
    auto undouble = [](std::wstring s) -> std::wstring {
        if (s.size() >= 3 && s[s.size() - 1] == s[s.size() - 2])
            s.pop_back();
        return s;
    };

    if (endsWith(w, L"ies") && has(trim(3) + L"y")) return true;
    if (endsWith(w, L"s") && !endsWith(w, L"ss")) {
        if (has(trim(1))) return true;
    }
    if (endsWith(w, L"es")) {
        if (has(trim(2))) return true;
    }
    if (endsWith(w, L"ed")) {
        std::wstring base = trim(2);
        if (has(base) || has(base + L"e") || has(undouble(base))) return true;
    }
    if (endsWith(w, L"ing")) {
        std::wstring base = trim(3);
        if (has(base) || has(base + L"e") || has(undouble(base))) return true;
    }
    if (endsWith(w, L"er") || endsWith(w, L"est")) {
        size_t cut = endsWith(w, L"est") ? 3 : 2;
        std::wstring base = trim(cut);
        if (has(base) || has(base + L"e") || has(undouble(base))) return true;
    }
    if (endsWith(w, L"ly")) {
        if (has(trim(2))) return true;
    }
    return false;
}

bool dictLookup(const std::wstring& lowerWord, Lang lang) {
    const auto& s = sets();
    if (lang == Lang::En) return enMorphMatch(lowerWord, s.en);

    if (ruMorphMatch(lowerWord, s.ru)) return true;
    // Verb/noun prefixes: "написал" -> "писал" -> "писать",
    // "переключить" -> "ключить" (if the root is known).
    static const wchar_t* kRuPrefixes[] = {
        L"пере", L"недо", L"пред", L"про", L"при", L"пре", L"раз",
        L"рас", L"воз", L"вос", L"из", L"ис", L"на", L"за", L"по",
        L"под", L"над", L"об", L"от", L"до", L"вы", L"вз", L"вс",
        L"с", L"у", L"в",
    };
    for (const wchar_t* p : kRuPrefixes) {
        if (!startsWith(lowerWord, p)) continue;
        std::wstring rest = lowerWord.substr(wcslen(p));
        if (rest.size() >= 3 && ruMorphMatch(rest, s.ru)) return true;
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

    double known = 0.0;
    int unknown = 0;
    constexpr double kProductiveWeight = 0.35;
    for (size_t i = 0; i + 1 < lowerWord.size(); ++i) {
        wchar_t b[3] = {lowerWord[i], lowerWord[i + 1], 0};
        std::wstring bg(b);
        if (bigrams.find(bg) != bigrams.end()) {
            known += 1.0;
        } else if (lang == Lang::Ru && s.ruProductive.find(bg) != s.ruProductive.end()) {
            known += kProductiveWeight;
        } else {
            ++unknown;
        }
    }
    int pairs = static_cast<int>(lowerWord.size()) - 1;
    double score = (known - 0.8 * unknown) / pairs;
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

void warmUp() {
    // Build the dictionary sets ahead of time so the first real lookup never
    // stalls the UI/hook thread after startup.
    (void)sets();
}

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
    if (!isWordToken(word)) return Decision::Keep;

    bool cyr = converter::hasCyrillic(word);
    bool lat = converter::hasLatin(word);
    if (cyr && lat) return Decision::Keep; // mixed script, do not touch

    Lang script = cyr ? Lang::Ru : Lang::En;
    Lang other = converter::opposite(script);
    std::wstring ownLetters = lower(lettersOnly(word));

    // If the word already looks like a real word in its own script, keep it.
    // Layout punctuation is ignored here: "hello." is a valid English word,
    // while "ufl.rf" (letters "uflrf") is not.
    if (dictLookup(ownLetters, script) ||
        heuristicScore(ownLetters, script) >= 0.55)
        return Decision::Keep;

    if (word.size() < 2) return Decision::Keep;

    // Convert the whole token, including layout punctuation: "ufl.rf" ->
    // "гадюка", "ghbdtn/" -> "привет.".
    std::wstring candidate = lower(converter::convert(word, script, other));
    std::wstring core = stripTrailingPunctuation(candidate);
    // Trailing sentence punctuation is allowed, internal non-letters (paths,
    // domains, etc.) are not.
    if (!allLettersOfScript(core, other)) return Decision::Keep;

    bool candidateOk = false;
    if (dictLookup(core, other)) {
        candidateOk = true;
    } else if (core.size() >= 4) {
        // Heuristic-only switching is reserved for longer words: short
        // ambiguous sequences such as "xyz" must not be guessed.
        double sc = heuristicScore(ownLetters, script);
        double cc = heuristicScore(core, other);
        candidateOk = (cc >= 0.6 && sc <= 0.15 && (cc - sc) >= 0.45);
    }
    if (!candidateOk) return Decision::Keep;

    return (other == Lang::Ru) ? Decision::SwitchToRu : Decision::SwitchToEn;
}

} // namespace detector
