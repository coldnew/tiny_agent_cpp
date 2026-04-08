#pragma once

#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// MemoryStore persists short-term conversation history and token usage on disk.
// It mirrors the Python behavior in core/memory.py.
class MemoryStore {
 public:
  explicit MemoryStore(const std::string& workspace_dir, const std::string& session_id = "default");

  // Add a single message and persist immediately.
  void AddMessage(const nlohmann::json& message);

  // Return a safe history window that avoids breaking tool-call chains.
  nlohmann::json GetMessages(int window_size = 20) const;

  // Read and write long-term markdown memory.
  std::string GetLongTermMemory() const;
  void SaveLongTermMemory(const std::string& text);

  // Track cumulative prompt/completion token usage.
  void AddTokens(int prompt_tokens, int completion_tokens);
  nlohmann::json GetTokens() const;

  // Clear all short-term history and reset token counters.
  void ClearHistory();

  // Return all raw messages for /api/history.
  nlohmann::json AllMessages() const;

 private:
  void LoadHistory();
  void SaveHistory() const;
  void LoadTokens();
  void SaveTokens() const;

  std::string memory_dir_;
  std::string history_file_;
  std::string tokens_file_;
  std::string long_term_file_;

  nlohmann::json messages_;
  nlohmann::json tokens_;

  mutable std::mutex mu_;
};
