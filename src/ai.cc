#include "ai.h"

#include <drogon/drogon.h>
#include <json/json.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>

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

    auto client = drogon::HttpClient::newHttpClient(c.ep.origin, drogon::app().getLoop());
    auto req = drogon::HttpRequest::newHttpJsonRequest(body);
    req->setMethod(drogon::Post);
    if (c.openai) {
        req->setPath(c.ep.path + "/chat/completions");
        if (!c.key.empty()) req->addHeader("Authorization", "Bearer " + c.key);
    } else {
        req->setPath(c.ep.path + "/v1/messages");
        req->addHeader("x-api-key", c.key);
        req->addHeader("anthropic-version", "2023-06-01");
    }

    const bool openai = c.openai;
    const double timeout = (c.provider == "ollama") ? 180.0 : 60.0;  // local CPU models can be slow
    // `client` is captured so the connection object lives until the callback has run.
    client->sendRequest(
        req,
        [client, done, openai](drogon::ReqResult result, const drogon::HttpResponsePtr &resp) {
            if (result != drogon::ReqResult::Ok || !resp) {
                LOG_ERROR << "AI request failed (network/timeout), code " << static_cast<int>(result);
                done(false, "");
                return;
            }
            std::string payload(resp->body());
            if (resp->statusCode() != drogon::k200OK) {
                LOG_ERROR << "AI request returned HTTP " << static_cast<int>(resp->statusCode()) << ": " << payload.substr(0, 300);
                done(false, "");
                return;
            }
            Json::CharReaderBuilder b;
            Json::Value v;
            std::string errs;
            std::unique_ptr<Json::CharReader> rd(b.newCharReader());
            if (!rd->parse(payload.data(), payload.data() + payload.size(), &v, &errs)) {
                LOG_ERROR << "AI reply could not be parsed";
                done(false, "");
                return;
            }
            std::string text;
            if (openai) {
                const Json::Value &content = v["choices"][0]["message"]["content"];
                if (content.isString()) text = content.asString();
            } else if (v["content"].isArray()) {
                for (const auto &blk : v["content"])
                    if (blk["type"].asString() == "text") text += blk["text"].asString();
            }
            if (text.empty()) LOG_ERROR << "AI reply had no text";
            done(!text.empty(), text);
        },
        timeout);
}

}  // namespace ai
