#include "core/source_selector.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <string_view>

namespace kazumi {
namespace {

std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            ++i;
            continue;
        }
        if (i + extra >= s.size()) break;
        bool valid = true;
        for (size_t k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!valid) {
            ++i;
            continue;
        }
        out.push_back(cp);
        i += extra + 1;
    }
    return out;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool isIgnoredPunctuation(uint32_t cp) {
    switch (cp) {
        case 0x3000:  // ideographic space
        case 0x3001:  // 、
        case 0x3002:  // 。
        case 0x00B7:  // ·
        case 0x30FB:  // ・
        case 0x2026:  // …
        case 0x2014:  // —
        case 0x2013:  // –
        case 0x2018:
        case 0x2019:
        case 0x201C:
        case 0x201D:
        case 0x3010:
        case 0x3011:
        case 0x300A:
        case 0x300B:
        case 0x300C:
        case 0x300D:
        case 0x300E:
        case 0x300F:
        case 0x2022:
        case 0xFF5E:  // full-width tilde (not always folded by the range below)
            return true;
        default:
            return false;
    }
}

std::string numberForChineseNumeral(uint32_t cp) {
    switch (cp) {
        case 0x96F6:  // 零
        case 0x3007:  // 〇
            return "0";
        case 0x4E00: return "1";   // 一
        case 0x4E8C: return "2";   // 二
        case 0x4E09: return "3";   // 三
        case 0x56DB: return "4";   // 四
        case 0x4E94: return "5";   // 五
        case 0x516D: return "6";   // 六
        case 0x4E03: return "7";   // 七
        case 0x516B: return "8";   // 八
        case 0x4E5D: return "9";   // 九
        case 0x5341: return "10";  // 十
        default: return {};
    }
}

std::string trimCopy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> itemTitles(const BangumiItem& item) {
    std::vector<std::string> out;
    const std::string cn = trimCopy(item.nameCn);
    const std::string orig = trimCopy(item.name);
    if (!cn.empty()) out.push_back(cn);
    if (!orig.empty() && orig != cn) out.push_back(orig);
    return out;
}

std::set<std::string> titleMarkers(const std::string& normalized) {
    std::set<std::string> out;
    auto readDigits = [&](size_t start, size_t& end) {
        size_t i = start;
        while (i < normalized.size() && std::isdigit(static_cast<unsigned char>(normalized[i]))) ++i;
        end = i;
        return normalized.substr(start, i - start);
    };
    const std::string kDi = "第";
    const std::string kSeason = "季";
    const std::string kPart = "部分";
    const std::string kCour = "期";
    for (size_t i = 0; i < normalized.size();) {
        bool consumed = false;
        if (normalized.compare(i, kDi.size(), kDi) == 0) {
            size_t end = 0;
            const std::string digits = readDigits(i + kDi.size(), end);
            if (!digits.empty()) {
                if (normalized.compare(end, kSeason.size(), kSeason) == 0) {
                    out.insert("season:" + digits);
                    consumed = true;
                } else if (normalized.compare(end, kPart.size(), kPart) == 0) {
                    out.insert("part:" + digits);
                    consumed = true;
                } else if (normalized.compare(end, kCour.size(), kCour) == 0) {
                    out.insert("part:" + digits);
                    consumed = true;
                }
            }
        }
        if (!consumed) {
            if (normalized.compare(i, 6, "season") == 0) {
                size_t end = 0;
                const std::string digits = readDigits(i + 6, end);
                if (!digits.empty()) out.insert("season:" + digits);
            } else if (normalized.compare(i, 4, "part") == 0) {
                size_t end = 0;
                const std::string digits = readDigits(i + 4, end);
                if (!digits.empty()) out.insert("part:" + digits);
            }
        }
        ++i;
        (void)consumed;
    }
    const char* tokens[] = {"ova", "oad", "剧场版", "电影", "特别篇", "总集篇", "番外", "前篇", "后篇"};
    for (const char* token : tokens) {
        if (normalized.find(token) != std::string::npos) out.insert(token);
    }
    // 第一季/第一部分 is the unmarked default for a base-title query.
    out.erase("season:1");
    out.erase("part:1");
    return out;
}

double lcsSimilarity(const std::string& a, const std::string& b) {
    const auto x = decodeUtf8(a);
    const auto y = decodeUtf8(b);
    if (x.empty() || y.empty()) return 0.0;
    std::vector<int> prev(y.size() + 1, 0);
    std::vector<int> cur(y.size() + 1, 0);
    for (size_t i = 1; i <= x.size(); ++i) {
        for (size_t j = 1; j <= y.size(); ++j) {
            if (x[i - 1] == y[j - 1]) {
                cur[j] = prev[j - 1] + 1;
            } else {
                cur[j] = std::max(prev[j], cur[j - 1]);
            }
        }
        std::swap(prev, cur);
        std::fill(cur.begin(), cur.end(), 0);
    }
    const double ratio = static_cast<double>(prev[y.size()]) /
                         static_cast<double>(std::max(x.size(), y.size()));
    return ratio;
}

TitleMatch matchNormalized(const std::string& q, const std::string& c) {
    TitleMatch result;
    if (q.empty() || c.empty()) return result;
    if (q == c) {
        result.score = 100;
        result.kind = TitleMatchKind::Exact;
        return result;
    }
    const bool conflict = titleMarkers(q) != titleMarkers(c);
    const bool containment = c.find(q) != std::string::npos || q.find(c) != std::string::npos;
    if (containment) {
        if (conflict) {
            result.seasonConflict = true;
            return result;
        }
        const double ratio = static_cast<double>(std::min(q.size(), c.size())) /
                             static_cast<double>(std::max(q.size(), c.size()));
        result.kind = TitleMatchKind::Fuzzy;
        result.score = std::min(89, 80 + static_cast<int>(ratio * 9.0));
        return result;
    }
    const double sim = lcsSimilarity(q, c);
    if (conflict && sim >= 0.55) {
        result.seasonConflict = true;
        return result;
    }
    if (sim >= 0.72) {
        const int score = std::min(85, static_cast<int>(sim * 86.0));
        if (score >= 50) {
            result.kind = TitleMatchKind::Fuzzy;
            result.score = score;
        }
    }
    return result;
}

}  // namespace

std::string normalizeTitleForMatch(const std::string& title) {
    std::string out;
    const auto cps = decodeUtf8(title);
    out.reserve(title.size());
    for (uint32_t cp : cps) {
        if (cp >= 0xFF01 && cp <= 0xFF5E) cp -= 0xFEE0;
        const std::string numeral = numberForChineseNumeral(cp);
        if (!numeral.empty()) {
            out += numeral;
            continue;
        }
        if (cp < 0x80) {
            const unsigned char c = static_cast<unsigned char>(cp);
            if (std::isalnum(c)) {
                out.push_back(static_cast<char>(std::tolower(c)));
            }
            // ASCII whitespace and punctuation are separators only.
            continue;
        }
        if (isIgnoredPunctuation(cp)) continue;
        appendUtf8(out, cp);
    }
    return out;
}

TitleMatch matchAnimeTitle(const std::vector<std::string>& queryTitles,
                           const std::string& candidateTitle) {
    const std::string candidate = normalizeTitleForMatch(candidateTitle);
    TitleMatch best;
    for (const auto& queryTitle : queryTitles) {
        const std::string query = normalizeTitleForMatch(queryTitle);
        const TitleMatch match = matchNormalized(query, candidate);
        if (match.kind == TitleMatchKind::Exact) return match;
        if (match.score > best.score ||
            (match.score == best.score && match.seasonConflict && !best.seasonConflict)) {
            best = match;
        }
    }
    return best;
}

TitleMatch matchAnimeTitle(const BangumiItem& item, const std::string& candidateTitle) {
    return matchAnimeTitle(itemTitles(item), candidateTitle);
}

HitChoice chooseBestHit(const std::vector<std::string>& queryTitles,
                        const std::vector<SearchHit>& hits) {
    HitChoice choice;
    for (size_t i = 0; i < hits.size(); ++i) {
        const TitleMatch match = matchAnimeTitle(queryTitles, hits[i].title);
        if (choice.index < 0 || match.score > choice.match.score) {
            choice.index = static_cast<int>(i);
            choice.match = match;
        }
    }
    return choice;
}

HitChoice chooseBestHit(const BangumiItem& item, const std::vector<SearchHit>& hits) {
    return chooseBestHit(itemTitles(item), hits);
}

RuleQueryResult queryRuleForSubject(RuleEngine& engine, const KazumiRule& rule,
                                    std::size_t ruleIndex, const BangumiItem& item) {
    RuleQueryResult out;
    out.ruleIndex = ruleIndex;
    out.ruleName = rule.name;
    out.staticUnsupported = rule.staticVideoUnsupported;

    const std::vector<std::string> titles = itemTitles(item);
    if (titles.empty()) {
        out.error = "番剧标题为空";
        return out;
    }

    std::vector<std::string> keywords;
    keywords.push_back(item.displayName());
    if (!item.name.empty() && item.name != keywords.front()) keywords.push_back(item.name);

    SearchResult sr;
    bool searched = false;
    for (const auto& keyword : keywords) {
        if (keyword.empty()) continue;
        sr = engine.search(rule, keyword);
        searched = true;
        if (!sr.ok() || !sr.hits.empty()) break;
    }
    if (!searched) {
        out.error = "番剧标题为空";
        return out;
    }
    if (!sr.ok()) {
        out.error = "搜索失败：" + sr.error;
        return out;
    }
    if (sr.hits.empty()) {
        out.error = "未搜索到番剧";
        return out;
    }

    const HitChoice choice = chooseBestHit(titles, sr.hits);
    if (choice.index < 0) {
        out.error = "未搜索到番剧";
        return out;
    }
    out.matchedTitle = sr.hits[static_cast<size_t>(choice.index)].title;
    out.match = choice.match;
    if (choice.match.seasonConflict) {
        out.error = "仅找到不同季度/版本：" + out.matchedTitle;
        return out;
    }
    if (choice.match.kind == TitleMatchKind::None) {
        out.error = "未找到标题匹配的结果（最接近：" + out.matchedTitle + "）";
        return out;
    }

    auto roads = engine.fetchRoads(rule, sr.hits[static_cast<size_t>(choice.index)].detailUrl);
    if (!roads.ok()) {
        out.error = "线路获取失败：" + roads.error;
        return out;
    }
    if (roads.roads.empty()) {
        out.error = "未解析到播放线路";
        return out;
    }
    out.roads = std::move(roads.roads);
    return out;
}

std::vector<std::size_t> rankEligibleRules(const std::vector<RuleQueryResult>& results) {
    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < results.size(); ++i) {
        const auto& r = results[i];
        if (r.ok() && !r.staticUnsupported && !r.match.seasonConflict &&
            r.match.kind != TitleMatchKind::None) {
            indices.push_back(i);
        }
    }
    std::stable_sort(indices.begin(), indices.end(), [&](std::size_t a, std::size_t b) {
        const auto& ra = results[a];
        const auto& rb = results[b];
        const bool ea = ra.match.kind == TitleMatchKind::Exact;
        const bool eb = rb.match.kind == TitleMatchKind::Exact;
        if (ea != eb) return ea;
        if (ra.match.score != rb.match.score) return ra.match.score > rb.match.score;
        return ra.ruleIndex < rb.ruleIndex;
    });
    return indices;
}

std::size_t chooseAutoSource(const std::vector<RuleQueryResult>& results,
                             const std::string& preferredRuleName) {
    if (!preferredRuleName.empty()) {
        for (std::size_t i = 0; i < results.size(); ++i) {
            const auto& r = results[i];
            if (r.ok() && !r.staticUnsupported && !r.match.seasonConflict &&
                r.match.kind != TitleMatchKind::None &&
                r.ruleName == preferredRuleName) {
                return i;
            }
        }
    }
    const auto ranked = rankEligibleRules(results);
    return ranked.empty() ? results.size() : ranked.front();
}

std::string friendlySourceError(const std::string& rawError) {
    if (rawError.empty()) return "未知错误，请点击该规则重试";
    // Native English source errors are already localized and explain the
    // precise reason (for example a missing English caption track), so keep
    // that actionable text instead of collapsing it into a generic failure.
    if (rawError.find("AnikotoTV") != std::string::npos ||
        rawError.find("MegaPlay") != std::string::npos ||
        rawError.find("英语") != std::string::npos ||
        rawError.find("英語") != std::string::npos ||
        rawError.find("英文字幕") != std::string::npos ||
        rawError.find("English") != std::string::npos) {
        return rawError;
    }
    std::string lower = rawError;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto has = [&lower](const char* text) { return lower.find(text) != std::string::npos; };
    // Already-written UX copy from RuleEngine / source matching.
    if (has("不同季度") || has("未找到标题匹配") || has("未搜索到番剧") || has("未解析到播放线路")) {
        return rawError;
    }
    if (has("验证码") || has("浏览器环境")) {
        return "该源需要验证码/浏览器环境，暂不支持";
    }
    if (has("timeout") || has("timed out") || has("超时")) {
        return "网络超时，请检查网络或代理后重试";
    }
    if (has("403") || has("401") || has("unauthorized") || has("forbidden") || has("拒绝访问")) {
        return "源拒绝访问（可能需要验证码或凭证）";
    }
    if (has("404") || has("not found")) {
        return "源页面不存在（404）";
    }
    if (has("http 5") || has("502") || has("503") || has("504") || has("服务器错误")) {
        return "源服务器暂时不可用，请稍后重试";
    }
    if (has("ssl") || has("tls") || has("rst") || has("reset") || has("connection") ||
        has("connect") || has("resolve") || has("dns") || has("拒绝连接") || has("无法解析")) {
        return "网络连接失败，请检查网络或代理后重试";
    }
    return "该源暂时不可用，请点击该规则重试";
}

std::vector<EpisodeResolveCandidate> buildEpisodeFallbackPlan(
    const std::vector<KazumiRule>& rules, const std::vector<RuleQueryResult>& results,
    std::size_t currentRuleIndex, const EpisodeItem& currentEpisode,
    std::size_t maxCandidates) {
    std::vector<EpisodeResolveCandidate> plan;
    if (maxCandidates == 0 || currentRuleIndex >= rules.size() ||
        currentRuleIndex >= results.size()) {
        return plan;
    }
    std::set<std::string> seenUrls;
    auto add = [&](std::size_t ruleIndex, const EpisodeItem& ep) {
        if (plan.size() >= maxCandidates || ruleIndex >= rules.size()) return;
        if (ep.playUrl.empty() || !seenUrls.insert(ep.playUrl).second) return;
        EpisodeResolveCandidate c;
        c.ruleIndex = ruleIndex;
        c.ruleName = rules[ruleIndex].name;
        c.baseUrl = rules[ruleIndex].baseUrl;
        c.playUrl = ep.playUrl;
        c.episodeTitle = ep.title;
        c.episodeIndex = ep.index;
        plan.push_back(std::move(c));
    };
    auto sameEpisode = [&](const Road& road) -> const EpisodeItem* {
        for (const auto& ep : road.episodes) {
            if (ep.index == currentEpisode.index) return &ep;
        }
        return nullptr;
    };

    const bool currentSupported = !rules[currentRuleIndex].staticVideoUnsupported &&
                                  !results[currentRuleIndex].staticUnsupported;
    // The user's current choice is first, unless it is a known dynamic-only
    // rule. Then go straight to another playable source at the same episode.
    if (currentSupported) add(currentRuleIndex, currentEpisode);

    // Interleave sources before extra roads: if a source's first road cannot
    // be played by mpv, try the first road of the next eligible source quickly.
    // This avoids spending the whole candidate budget on six roads from one
    // failing CDN (observed with Fantuan -> TLS failure in mpv).
    for (const std::size_t idx : rankEligibleRules(results)) {
        if (idx == currentRuleIndex || idx >= rules.size()) continue;
        for (const auto& road : results[idx].roads) {
            if (const EpisodeItem* ep = sameEpisode(road)) {
                add(idx, *ep);
                break;
            }
        }
        if (plan.size() >= maxCandidates) break;
    }
    // Then alternate roads of the current rule (same site, different CDN may
    // still help) and any remaining roads of the other sources.
    if (currentSupported) {
        for (const auto& road : results[currentRuleIndex].roads) {
            if (const EpisodeItem* ep = sameEpisode(road)) add(currentRuleIndex, *ep);
        }
    }
    for (const std::size_t idx : rankEligibleRules(results)) {
        if (idx == currentRuleIndex || idx >= rules.size()) continue;
        for (const auto& road : results[idx].roads) {
            if (const EpisodeItem* ep = sameEpisode(road)) add(idx, *ep);
            if (plan.size() >= maxCandidates) break;
        }
        if (plan.size() >= maxCandidates) break;
    }
    return plan;
}

}  // namespace kazumi
