#pragma once

#include <functional>
#include <string>

#include <nlohmann/json.hpp>

// OpenAIStreamClient performs streaming chat-completion calls using libcurl.
class OpenAIStreamClient {
 public:
  OpenAIStreamClient(std::string api_key, std::string base_url);

  // Stream one chat completion request.
  // on_chunk receives each parsed JSON object from server-sent "data:" lines.
  // on_error receives error text if request fails.
  bool StreamChatCompletions(
      const nlohmann::json& request_body,
      const std::function<void(const nlohmann::json&)>& on_chunk,
      const std::function<void(const std::string&)>& on_error) const;

 private:
  std::string api_key_;
  std::string base_url_;
};
