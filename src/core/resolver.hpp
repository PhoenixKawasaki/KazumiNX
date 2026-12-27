#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/http.hpp"

namespace kazumi {

struct SubtitleTrack {
    std::string url;
    std::string label;
    std::string language;
};

// Aligned with Kazumi IVideoSourceService abstraction
struct ResolvedStream {
    std::string url;
    HeaderList headers;
    std::string resolverName;
    std::string error;
    // Optional soft subtitle tracks. The player still resolves/downloads them
    // before launching playback when a source promises subtitles.
    std::vector<SubtitleTrack> subtitles;

    [[nodiscard]] bool ok() const { return error.empty() && !url.empty(); }
};

class IVideoSourceResolver {
public:
    virtual ~IVideoSourceResolver() = default;
    [[nodiscard]] virtual std::string name() const = 0;
    virtual ResolvedStream resolve(const std::string& episodeUrl,
                                   const std::string& referer = {}) = 0;
};

// Level 1: Native zero-overhead resolver (player_aaaa JSON + direct m3u8/mp4 HTML scan)
class StaticHtmlResolver : public IVideoSourceResolver {
public:
    explicit StaticHtmlResolver(IHttpClient& http);

    [[nodiscard]] std::string name() const override { return "static-html"; }
    ResolvedStream resolve(const std::string& episodeUrl,
                           const std::string& referer = {}) override;

    // Pure HTML extractor (host-testable)
    static std::string extractMediaUrl(const std::string& html);
    static std::string normalizeUrl(const std::string& raw);

private:
    IHttpClient& http_;
};

// Chained resolver: tries each registered resolver in priority order
class CompositeResolver : public IVideoSourceResolver {
public:
    void add(std::unique_ptr<IVideoSourceResolver> resolver);

    [[nodiscard]] std::string name() const override { return "composite"; }
    ResolvedStream resolve(const std::string& episodeUrl,
                           const std::string& referer = {}) override;

private:
    std::vector<std::unique_ptr<IVideoSourceResolver>> resolvers_;
};

}  // namespace kazumi
