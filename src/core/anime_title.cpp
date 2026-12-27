#include "core/anime_title.hpp"

#include <cctype>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <unordered_map>

#include "core/chinese_conversion.hpp"

namespace kazumi {
namespace {

using json = nlohmann::json;

std::string monthName(int month) {
    static const char* kMonths[] = {"January", "February", "March", "April", "May", "June",
                                    "July", "August", "September", "October", "November",
                                    "December"};
    return month >= 1 && month <= 12 ? kMonths[month - 1] : std::string{};
}

std::string translateYearMonthTag(const std::string& tag) {
    // 2023年10月 -> October 2023
    if (tag.size() < 7) return {};
    if (!std::isdigit(static_cast<unsigned char>(tag[0])) ||
        !std::isdigit(static_cast<unsigned char>(tag[1])) ||
        !std::isdigit(static_cast<unsigned char>(tag[2])) ||
        !std::isdigit(static_cast<unsigned char>(tag[3]))) {
        return {};
    }
    if (tag.compare(4, std::string("年").size(), "年") != 0) return {};
    size_t monthStart = 4 + std::string("年").size();
    size_t monthEnd = monthStart;
    while (monthEnd < tag.size() && std::isdigit(static_cast<unsigned char>(tag[monthEnd])) &&
           monthEnd - monthStart < 2) {
        ++monthEnd;
    }
    if (monthEnd == monthStart || tag.compare(monthEnd, std::string("月").size(), "月") != 0) {
        return {};
    }
    if (monthEnd + std::string("月").size() != tag.size()) return {};
    const int month = std::atoi(tag.substr(monthStart, monthEnd - monthStart).c_str());
    const std::string name = monthName(month);
    if (name.empty()) return {};
    return name + " " + tag.substr(0, 4);
}

const std::unordered_map<std::string, std::string>& englishTagMap() {
    static const std::unordered_map<std::string, std::string> map = {
        {"公路片", "Road Trip"},
        {"旅行", "Travel"},
        {"寿命论", "Longevity"},
        {"漫画改", "Manga Adaptation"},
        {"漫改", "Manga Adaptation"},
        {"小说改", "Novel Adaptation"},
        {"轻改", "Light Novel Adaptation"},
        {"游戏改", "Game Adaptation"},
        {"轻小说改", "Light Novel Adaptation"},
        {"原创动画", "Original Anime"},
        {"冒险", "Adventure"},
        {"科幻", "Sci-Fi"},
        {"音乐", "Music"},
        {"运动", "Sports"},
        {"剧情", "Drama"},
        {"催泪", "Tearjerker"},
        {"群像", "Ensemble Cast"},
        {"恋爱喜剧", "Rom-Com"},
        {"致郁", "Dark"},
        {"欢乐向", "Comedy"},
        {"历史", "History"},
        {"魔法", "Magic"},
        {"超能力", "Supernatural"},
        {"推理", "Mystery"},
        {"恐怖", "Horror"},
        {"职场", "Workplace"},
        {"美食", "Food"},
        {"萌系", "Moe"},
        {"战争", "War"},
        {"乙女向", "Otome"},
        {"少年向", "Shounen"},
        {"青年向", "Seinen"},
        {"子供向", "Kids"},
        {"泡面番", "Short-Form Anime"},
        {"国创", "Chinese Animation"},
        {"国产", "Chinese Animation"},
        {"日本", "Japan"},
        {"中国", "China"},
        {"美国", "United States"},
        {"战斗", "Action"},
        {"励志", "Inspirational"},
        {"青春", "Youth"},
        {"成长", "Coming of Age"},
        {"亲情", "Family"},
        {"友情", "Friendship"},
        {"爱情", "Romance"},
        {"穿越", "Isekai"},
        {"转生", "Reincarnation"},
        {"机娘", "Mecha Musume"},
        {"兽耳", "Animal Ears"},
        {"吸血鬼", "Vampire"},
        {"妖怪", "Yokai"},
        {"神明", "Gods"},
        {"恶魔", "Demons"},
        {"魔法少女", "Magical Girl"},
        {"特摄", "Tokusatsu"},
        {"定格", "Stop Motion"},
        {"歌舞", "Musical"},
        {"料理", "Cooking"},
        {"商战", "Business"},
        {"政治", "Politics"},
        {"军事", "Military"},
        {"竞技", "Competition"},
        {"赛车", "Racing"},
        {"棒球", "Baseball"},
        {"足球", "Soccer"},
        {"篮球", "Basketball"},
        {"网球", "Tennis"},
        {"排球", "Volleyball"},
        {"高尔夫", "Golf"},
        {"拳击", "Boxing"},
        {"游泳", "Swimming"},
        {"田径", "Track and Field"},
        {"滑冰", "Skating"},
        {"滑雪", "Skiing"},
        {"登山", "Mountaineering"},
        {"钓鱼", "Fishing"},
        {"骑行", "Cycling"},
        {"摄影", "Photography"},
        {"游戏", "Games"},
        {"电竞", "Esports"},
        {"桌游", "Board Games"},
        {"卡牌", "Card Games"},
        {"玩具", "Toys"},
        {"模型", "Models"},
        {"铁道", "Railways"},
        {"航空", "Aviation"},
        {"航海", "Sailing"},
        {"太空", "Space"},
        {"赛博朋克", "Cyberpunk"},
        {"蒸汽朋克", "Steampunk"},
        {"末日", "Post-Apocalyptic"},
        {"末世", "Post-Apocalyptic"},
        {"怪兽", "Kaiju"},
        {"机甲", "Mecha"},
        {"惊悚", "Thriller"},
        {"灾难", "Disaster"},
        {"僵尸", "Zombie"},
        {"超自然", "Supernatural"},
        {"悬疑", "Mystery"},
        {"推理片", "Mystery"},
        {"恐怖片", "Horror"},
        {"动作", "Action"},
        {"电影", "Movie"},
        {"剧场版", "Movie"},
        {"TV动画", "TV Anime"},
        {"网络动画", "ONA"},
        {"短片", "Short"},
        {"日本动画", "Japanese Animation"},
        {"中国动画", "Chinese Animation"},
        {"欧美动画", "Western Animation"},
        {"恋爱", "Romance"},
        {"校园", "School"},
        {"日常", "Slice of Life"},
        {"热血", "Action"},
        {"搞笑", "Comedy"},
        {"百合", "Yuri"},
        {"机战", "Mecha"},
        {"偶像", "Idol"},
        {"后宫", "Harem"},
        {"异世界", "Isekai"},
        {"悬疑", "Mystery"},
        {"原创", "Original"},
        {"治愈", "Healing"},
        {"奇幻", "Fantasy"},
        {"续集", "Sequel"},
        {"续作", "Sequel"},
        {"续篇", "Sequel"},
        {"前传", "Prequel"},
        {"前作", "Prequel"},
        {"番外篇", "Side Story"},
        {"角色出演", "Character Appearance"},
        {"主线故事", "Main Story"},
        {"同一系列", "Same Series"},
        {"关联", "Related"},
        {"相关", "Related"},
        {"本篇", "Main Story"},
        {"衍生", "Spin-off"},
        {"外传", "Spin-off"},
        {"联动", "Crossover"},
        {"客串", "Cameo"},
        {"特别篇", "Special"},
        {"京都动画", "Kyoto Animation"},
        {"骨头社", "Bones"},
        {"飞碟社", "ufotable"},
        {"吉卜力", "Studio Ghibli"},
        {"新海诚", "Makoto Shinkai"},
        {"宫崎骏", "Hayao Miyazaki"},
        {"斋藤圭一郎", "Keiichiro Saito"},
        {"汤浅政明", "Masaaki Yuasa"},
        {"庵野秀明", "Hideaki Anno"},
        {"新房昭之", "Akiyuki Shinbo"},
        {"虚渊玄", "Gen Urobuchi"},
        {"大河内一楼", "Ichiro Okouchi"},
        {"富坚义博", "Yoshihiro Togashi"},
        {"尾田荣一郎", "Eiichiro Oda"},
    };
    return map;
}

}  // namespace

std::string parseAnimekoEnglishAlias(const std::string& jsonText) {
    try {
        const json root = json::parse(jsonText);
        if (root.contains("aliases") && root["aliases"].is_array()) {
            for (const auto& alias : root["aliases"]) {
                if (!alias.is_string()) continue;
                const std::string value = alias.get<std::string>();
                if (looksLikeEnglishText(value)) return value;
            }
        }
        if (root.contains("name") && root["name"].is_string()) {
            const std::string value = root["name"].get<std::string>();
            if (looksLikeEnglishText(value)) return value;
        }
    } catch (const std::exception&) {
    }
    return {};
}

std::string fetchAnimekoEnglishTitle(IHttpClient& http, int subjectId, std::string* error) {
    if (subjectId <= 0) {
        if (error) *error = "invalid subject id";
        return {};
    }
    HttpRequest request;
    request.url = "https://api.animeko.org/v2/subjects/" + std::to_string(subjectId);
    request.timeoutSec = 15;
    request.headers = {{"Accept", "application/json"}};
    const HttpResponse response = http.send(request);
    if (!response.ok()) {
        if (error) {
            *error = response.error.empty() ? "HTTP " + std::to_string(response.statusCode)
                                            : response.error;
        }
        return {};
    }
    std::string title = parseAnimekoEnglishAlias(response.body);
    if (title.empty() && error) *error = "no English alias";
    return title;
}

std::string localizeAnimeTag(const std::string& tag) {
    if (tag.empty()) return {};
    if (uiLanguage() == UiLanguage::ZhHant) {
        // Prefer the hand-curated UI entry (for example 治愈 -> 治癒); the
        // generated s2t map is a character fallback for the remaining tags.
        const std::string mapped = uiText(tag);
        return mapped != tag ? mapped : toTraditionalChinese(tag);
    }
    if (uiLanguage() != UiLanguage::English) return toSimplifiedChinese(tag);

    const std::string mapped = uiText(tag);
    if (mapped != tag) return mapped;
    const auto& map = englishTagMap();
    const auto it = map.find(tag);
    if (it != map.end()) return it->second;
    const std::string date = translateYearMonthTag(tag);
    if (!date.empty()) return date;
    if (looksLikeEnglishText(tag)) return tag;
    return tag;
}

std::string localizeAnimeRelation(const std::string& relation) {
    if (relation.empty()) return {};
    const std::string localized = localizeAnimeTag(relation);
    if (uiLanguage() == UiLanguage::English && !looksLikeEnglishText(localized)) {
        return localizeAnimeTag("关联");
    }
    return localized;
}

}  // namespace kazumi
