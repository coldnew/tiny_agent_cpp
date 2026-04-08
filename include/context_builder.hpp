#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "memory_store.hpp"
#include "skills_loader.hpp"

// ContextBuilder assembles model input messages:
// system prompt + history + current user message.
class ContextBuilder {
 public:
  ContextBuilder(MemoryStore* memory, SkillsLoader* skills, const std::string& workspace_dir);

  // Build the full system prompt used on every turn.
  std::string BuildSystemPrompt() const;

  // Build model message payload for one user turn.
  nlohmann::json BuildMessages(const std::string& user_message) const;

 private:
  // Build runtime identity and operating constraints prompt block.
  std::string GetIdentityBlock() const;

  MemoryStore* memory_;
  SkillsLoader* skills_;
  std::string workspace_dir_;
};
