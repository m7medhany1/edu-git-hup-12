#include "ai.h"

#include <drogon/drogon.h>
#include <json/json.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <unistd.h>
#include <thread>
#include <cstdio>

namespace ai {
namespace {

struct Config {
    std::string provider, key, model, baseUrl;
    eq::Endpoint ep;
    bool openai = false, keyOptional = false, autoGrade = true, valid = false;
};

std::string getenvOr(const char *k, const std::string &d) {
    const char *v = std::getenv(k);
    return (v && *v) ? v : d;
}

const Config &cfg() {
    static const Config c = [] {
        Config x;
        x.provider = getenvOr("AI_PROVIDER", "anthropic");
        std::transform(x.provider.begin(), x.provider.end(), x.provider.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        eq::AiPreset p;
        if (!eq::aiPreset(x.provider, p)) {
            LOG_WARN << "Unknown AI_PROVIDER '" << x.provider << "': treating it as a custom OpenAI-compatible service";
            x.provider = "openai";
            eq::aiPreset("openai", p);
        }
        x.key = getenvOr("AI_API_KEY", "");
        x.baseUrl = getenvOr("AI_BASE_URL", p.baseUrl);
        x.model = getenvOr("AI_MODEL", p.model);
        x.openai = p.openai;
        x.keyOptional = p.keyOptional;
        const char *ag = std::getenv("AI_AUTOGRADE");
        x.autoGrade = (ag && *ag) ? (std::string(ag) != "off") : !p.openai;  // non-Claude providers: suggestion-only unless enabled
        x.valid = eq::splitUrl(x.baseUrl, x.ep) && !x.model.empty();
        if ((!x.key.empty() || x.keyOptional) && !x.valid)
            LOG_ERROR << "AI is configured but AI_BASE_URL / AI_MODEL are missing or invalid for provider '" << x.provider << "'";
        return x;
    }();
    return c;
}

}  // namespace

bool enabled() { return cfg().valid && (!cfg().key.empty() || cfg().keyOptional); }
bool autoGradeEnabled() { return cfg().autoGrade; }
const std::string &provider() { return cfg().provider; }

void complete(const std::string &system, const std::vector<eq::ChatMsg> &messages, int maxTokens,
              std::function<void(bool, std::string)> done) {
    if (!enabled() || messages.empty()) { done(false, ""); return; }
    const Config &c = cfg();

    Json::Value body;
    body["model"] = c.model;
    body["max_tokens"] = maxTokens;
    Json::Value arr(Json::arrayValue);
    if (c.openai) {  // OpenAI-compatible: the system prompt is the first message
        Json::Value sys;
        sys["role"] = "system";
        sys["content"] = system;
        arr.append(sys);
    } else {         // Anthropic: separate "system" field
        body["system"] = system;
    }
    for (const auto &m : messages) {
        Json::Value j;
        j["role"] = m.role;
        j["content"] = m.content;
        arr.append(j);
    }
    body["messages"] = arr;

    // curlTransport: Drogon client sent plain HTTP to HTTPS ports in this build,
    // so use curl (proper TLS) in a detached thread; key goes via a temp config file.
    const std::string url = c.ep.origin + c.ep.path + (c.openai ? "/chat/completions" : "/v1/messages");
    Json::StreamWriterBuilder wb; wb["indentation"] = "";
    const std::string payload = Json::writeString(wb, body);
    const std::string key = c.key; const bool openai = c.openai;
    std::thread([url, payload, key, openai, done] {
        char cfgPath[] = "/tmp/eq_ai_cfg_XXXXXX"; int fd = mkstemp(cfgPath);
        std::string out;
        if (fd >= 0) {
            std::string cfg = "silent\nshow-error\nmax-time = 60\nheader = \"Content-Type: application/json\"\n";
            if (openai) { if (!key.empty()) cfg += "header = \"Authorization: Bearer " + key + "\"\n"; }
            else cfg += "header = \"x-api-key: " + key + "\"\nheader = \"anthropic-version: 2023-06-01\"\n";
            (void)!write(fd, cfg.data(), cfg.size()); close(fd);
            char bodyPath[] = "/tmp/eq_ai_body_XXXXXX"; int bfd = mkstemp(bodyPath);
            if (bfd >= 0) { (void)!write(bfd, payload.data(), payload.size()); close(bfd); }
            std::string cmd = "curl -K " + std::string(cfgPath) + " --data-binary @" + bodyPath + " '" + url + "'";
            if (FILE *pp = popen(cmd.c_str(), "r")) {
                char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof buf, pp)) > 0) out.append(buf, n);
                pclose(pp);
            }
            unlink(cfgPath); unlink(bodyPath);
        }
        Json::CharReaderBuilder b; Json::Value v; std::string errs;
        std::unique_ptr<Json::CharReader> rd(b.newCharReader());
        if (!rd->parse(out.data(), out.data() + out.size(), &v, &errs)) {
            LOG_ERROR << "AI reply could not be parsed: " << out.substr(0, 300); done(false, ""); return;
        }
        std::string text;
        if (openai) { const Json::Value &content = v["choices"][0]["message"]["content"]; if (content.isString()) text = content.asString(); }
        else if (v["content"].isArray()) for (const auto &blk : v["content"]) if (blk["type"].asString() == "text") text += blk["text"].asString();
        if (text.empty()) LOG_ERROR << "AI reply had no text: " << out.substr(0, 300);
        done(!text.empty(), text);
    }).detach();
    return;

}

}  // namespace ai
