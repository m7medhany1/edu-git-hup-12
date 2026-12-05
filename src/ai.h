// Thin client for the Anthropic Messages API (configurable by environment variables).
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "ai_logic.h"

namespace ai {

// Configuration (environment variables):
//   AI_PROVIDER  : anthropic (default) | groq | gemini | ollama | openai (any OpenAI-compatible service)
//   AI_API_KEY   : the provider's key (never commit it). Empty => AI features are off (except ollama, which needs no key).
//   AI_MODEL     : overrides the provider's default model.
//   AI_BASE_URL  : overrides the provider's default address (required for AI_PROVIDER=openai).
//   AI_AUTOGRADE : "on" lets the AI finalize confident essay grades, "off" = it only suggests.
//                  Default: on for anthropic, OFF for the other providers (smaller/free models are less reliable).
bool enabled();
bool autoGradeEnabled();
const std::string &provider();  // provider name only, never the key

// Calls the model. done(ok, text) runs on the main event loop; ok=false on any failure.
void complete(const std::string &system, const std::vector<eq::ChatMsg> &messages, int maxTokens,
              std::function<void(bool, std::string)> done);

}  // namespace ai
