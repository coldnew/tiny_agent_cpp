#include "context_builder.hpp"

#include <ctime>
#include <filesystem>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

ContextBuilder::ContextBuilder(MemoryStore* memory, SkillsLoader* skills, const std::string& workspace_dir)
    : memory_(memory), skills_(skills), workspace_dir_(workspace_dir) {}

std::string ContextBuilder::GetIdentityBlock() const {
  // Build local timestamp and timezone label for system prompt.
  std::time_t now = std::time(nullptr);
  std::tm local_tm = *std::localtime(&now);

  char time_buf[64] = {0};
  std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &local_tm);

  char tz_buf[32] = {0};
  std::strftime(tz_buf, sizeof(tz_buf), "%Z", &local_tm);

  const std::string workspace = fs::absolute(workspace_dir_).generic_string();

  std::ostringstream out;
  out << "你名叫 tinybot，是一个有用的 AI 助手。\n\n";
  out << "## 当前时间\n" << time_buf << " (" << tz_buf << ")\n\n";
  out << "## 运行环境\nLinux " << sizeof(void*) * 8 << "-bit, C++ agent\n\n";
  out << "## 工作区\n";
  out << "你的工作区位于: " << workspace << "\n";
  out << "- 长期记忆: " << workspace << "/memory/MEMORY.md\n";
  out << "- 历史日志: " << workspace << "/memory/HISTORY.md (支持 grep 搜索)\n";
  out << "- 输出目录: " << workspace << "/outputs/\n";
  out << "- 自定义技能: " << workspace << "/skills/{skill-name}/SKILL.md\n\n";
  out << "> [!IMPORTANT]\n";
  out << "> **绝对强制要求：** 除了读取记忆（`memory/`）和读取技能配置（`skills/`）外，无论是文档、代码、图片、音频、测试文件还是任何工具的执行生成产物，**只要你需要新建或修改目标文件存放结果，你《必须》将它们统统存放在 `"
      << workspace << "/outputs/` 目录内**。\n";
  out << "> **绝不允许**在使用文件操作工具时将其直接放在 `" << workspace
      << "` 根目录或其他未授权位置！如果不指定具体完整路径，请自行在文件名前加上 `" << workspace
      << "/outputs/`。\n\n";

  out << "直接使用文本回复对话。仅在需要发送到特定聊天频道时使用 'message' 工具。\n\n";

  out << "## 工具调用指南\n";
  out << "- 在调用工具之前，你可以简要说明你的意图，但绝不要在收到结果之前预测或描述预期的结果。\n";
  out << "- 不要假设文件或目录存在，先验证。\n";
  out << "- 在使用 edit_file 或 write_file 修改文件之前，请先读取确认其当前内容。\n";
  out << "- 在写入或编辑文件后，如果准确性很重要，请重新读取。\n";
  out << "- 如果工具调用失败，请在尝试不同方法之前分析错误。\n\n";

  out << "## 记忆\n";
  out << "- 记住重要的事实：写入 " << workspace << "/memory/MEMORY.md\n";
  out << "- 回忆过去的事件：使用 grep 搜索 " << workspace << "/memory/HISTORY.md\n";

  return out.str();
}

std::string ContextBuilder::BuildSystemPrompt() const {
  std::vector<std::string> parts;
  parts.push_back(GetIdentityBlock());

  const std::string always_skills = skills_->GetAlwaysSkillsPrompt();
  if (!always_skills.empty()) parts.push_back(always_skills);

  const std::string long_term = memory_->GetLongTermMemory();
  if (!long_term.empty()) {
    parts.push_back("# 工作记忆和参考事实\n\n" + long_term);
  }

  const std::string summary = skills_->BuildSkillsSummaryPrompt();
  if (!summary.empty()) parts.push_back(summary);

  std::ostringstream out;
  for (size_t i = 0; i < parts.size(); ++i) {
    out << parts[i];
    if (i + 1 < parts.size()) out << "\n\n---\n\n";
  }
  return out.str();
}

nlohmann::json ContextBuilder::BuildMessages(const std::string& user_message) const {
  nlohmann::json messages = nlohmann::json::array();

  messages.push_back({{"role", "system"}, {"content", BuildSystemPrompt()}});

  nlohmann::json history = memory_->GetMessages(20);
  for (const auto& m : history) messages.push_back(m);

  messages.push_back({{"role", "user"}, {"content", user_message}});
  return messages;
}
