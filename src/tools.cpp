#include "tools.hpp"

#include <cstdio>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <string>

#include <sys/wait.h>

namespace fs = std::filesystem;

namespace {
// Read file content with optional truncation.
std::string ReadTextFile(const std::string& path, size_t max_chars = 10000) {
  std::ifstream in(path);
  if (!in.is_open()) return "读取文件失败: 无法打开文件";

  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (content.size() > max_chars) {
    return content.substr(0, max_chars) + "\n...[文件内容过长被截断]";
  }
  return content;
}

std::string ShellQuote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out.push_back(c);
    }
  }
  out += "'";
  return out;
}

class ReadFileTool : public BaseTool {
 public:
  ReadFileTool()
      : BaseTool("read_file", "读取指定文件的内容。注意，如果文件太大可能会截断或报错。",
                 nlohmann::json{{"type", "object"},
                                {"properties",
                                 {{"path", {{"type", "string"}, {"description", "要读取的文件的绝对或相对路径"}}}}},
                                {"required", nlohmann::json::array({"path"})}}) {}

  std::string Execute(const nlohmann::json& kwargs) override {
    if (!kwargs.contains("path") || !kwargs["path"].is_string()) {
      return "读取文件失败: 缺少 path 参数";
    }
    return ReadTextFile(kwargs["path"].get<std::string>());
  }
};

class WriteFileTool : public BaseTool {
 public:
  WriteFileTool()
      : BaseTool("write_file", "将内容写入到指定文件中。如果文件不存在则会创建，如果存在则会覆盖。",
                 nlohmann::json{{"type", "object"},
                                {"properties",
                                 {{"path", {{"type", "string"}, {"description", "要写入的文件的绝对或相对路径"}}},
                                  {"content", {{"type", "string"}, {"description", "要写入的内容文本"}}}}},
                                {"required", nlohmann::json::array({"path", "content"})}}) {}

  std::string Execute(const nlohmann::json& kwargs) override {
    try {
      if (!kwargs.contains("path") || !kwargs.contains("content")) return "写入文件失败: 缺少必需参数";

      const std::string path = kwargs["path"].get<std::string>();
      const std::string content = kwargs["content"].get<std::string>();

      fs::path p(path);
      if (p.has_parent_path()) fs::create_directories(p.parent_path());

      std::ofstream out(path);
      if (!out.is_open()) return "写入文件失败: 无法打开目标文件";

      out << content;
      return "成功写入文件: " + path;
    } catch (const std::exception& e) {
      return std::string("写入文件失败: ") + e.what();
    }
  }
};

class EditFileTool : public BaseTool {
 public:
  EditFileTool()
      : BaseTool("edit_file", "编辑指定文件的内容。通过查找旧字符串并替换为新字符串。建议先读取文件内容确认。",
                 nlohmann::json{{"type", "object"},
                                {"properties",
                                 {{"path", {{"type", "string"}, {"description", "要编辑的文件的绝对或相对路径"}}},
                                  {"old_str", {{"type", "string"}, {"description", "要被替换的原始文本字符串"}}},
                                  {"new_str", {{"type", "string"}, {"description", "替换后的新文本字符串"}}}}},
                                {"required", nlohmann::json::array({"path", "old_str", "new_str"})}}) {}

  std::string Execute(const nlohmann::json& kwargs) override {
    try {
      if (!kwargs.contains("path") || !kwargs.contains("old_str") || !kwargs.contains("new_str")) {
        return "编辑文件失败: 缺少必需参数";
      }

      const std::string path = kwargs["path"].get<std::string>();
      const std::string old_str = kwargs["old_str"].get<std::string>();
      const std::string new_str = kwargs["new_str"].get<std::string>();

      if (!fs::exists(path)) return "错误：文件 " + path + " 不存在";

      std::string content = ReadTextFile(path, std::numeric_limits<size_t>::max());
      if (content.find(old_str) == std::string::npos) {
        return "错误：在文件内容中未找到指定的 old_str";
      }

      size_t pos = 0;
      while ((pos = content.find(old_str, pos)) != std::string::npos) {
        content.replace(pos, old_str.size(), new_str);
        pos += new_str.size();
      }

      std::ofstream out(path);
      if (!out.is_open()) return "编辑文件失败: 无法写回文件";
      out << content;

      return "成功编辑文件: " + path;
    } catch (const std::exception& e) {
      return std::string("编辑文件失败: ") + e.what();
    }
  }
};

class ShellTool : public BaseTool {
 public:
  explicit ShellTool(int timeout_sec)
      : BaseTool("exec", "执行 Shell 命令并返回输出。谨慎使用。",
                 nlohmann::json{{"type", "object"},
                                {"properties",
                                 {{"command", {{"type", "string"}, {"description", "要执行的 Shell 命令"}}},
                                  {"working_dir", {{"type", "string"}, {"description", "可选的执行目录"}}}}},
                                {"required", nlohmann::json::array({"command"})}}),
        timeout_sec_(timeout_sec) {
    deny_patterns_ = {
        R"(\brm\s+-[rf]{1,2}\b)",
        R"(\bdel\s+/[fq]\b)",
        R"(\brmdir\s+/s\b)",
        R"((?:^|[;&|]\s*)format\b)",
        R"(\b(mkfs|diskpart)\b)",
        R"(\bdd\s+if=)",
        R"(>\s*/dev/sd)",
        R"(\b(shutdown|reboot|poweroff)\b)",
        R"(:\(\)\s*\{.*\};\s*:)",
    };
  }

  std::string Execute(const nlohmann::json& kwargs) override {
    if (!kwargs.contains("command") || !kwargs["command"].is_string()) {
      return "错误: 缺少 command 参数";
    }

    const std::string command = kwargs["command"].get<std::string>();
    std::string lower = command;
    for (char& c : lower) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));

    for (const auto& pattern : deny_patterns_) {
      if (std::regex_search(lower, std::regex(pattern))) {
        return "错误: 命令被安全策略拦截 (检测到危险模式)";
      }
    }

    std::string cwd = fs::current_path().string();
    if (kwargs.contains("working_dir") && kwargs["working_dir"].is_string()) {
      cwd = kwargs["working_dir"].get<std::string>();
    }

    // Use the OS timeout utility to limit long-running commands.
    const std::string inner = "cd " + ShellQuote(cwd) + " && " + command + " 2>&1";
    const std::string full_cmd = "timeout " + std::to_string(timeout_sec_) + "s bash -lc " + ShellQuote(inner);

    FILE* pipe = popen(full_cmd.c_str(), "r");
    if (!pipe) return "执行命令时发生异常: 无法启动子进程";

    std::string output;
    char buffer[4096];
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
      output += buffer;
      if (output.size() > 10000) {
        output = output.substr(0, 10000) + "\n... (截断，剩余输出已省略)";
        break;
      }
    }

    int status = pclose(pipe);
    int exit_code = -1;
    if (WIFEXITED(status)) exit_code = WEXITSTATUS(status);

    if (output.empty()) output = "(无输出)";

    if (exit_code == 124) {
      return "错误：命令执行超时（超过 " + std::to_string(timeout_sec_) + " 秒）";
    }

    if (exit_code != 0) {
      output += "\n退出状态码: " + std::to_string(exit_code);
    }

    return output;
  }

 private:
  int timeout_sec_;
  std::vector<std::string> deny_patterns_;
};
}  // namespace

nlohmann::json BaseTool::ToOpenAIFunction() const {
  return {
      {"type", "function"},
      {"function", {{"name", Name()}, {"description", Description()}, {"parameters", Parameters()}}},
  };
}

ToolRegistry::ToolRegistry() {
  Register(std::make_unique<ReadFileTool>());
  Register(std::make_unique<WriteFileTool>());
  Register(std::make_unique<EditFileTool>());
  Register(std::make_unique<ShellTool>(60));
}

void ToolRegistry::Register(std::unique_ptr<BaseTool> tool) {
  tools_[tool->Name()] = std::move(tool);
}

nlohmann::json ToolRegistry::GetDefinitions() const {
  nlohmann::json arr = nlohmann::json::array();
  for (const auto& kv : tools_) {
    arr.push_back(kv.second->ToOpenAIFunction());
  }
  return arr;
}

std::string ToolRegistry::Execute(const std::string& name, const std::string& arguments_json) const {
  auto it = tools_.find(name);
  if (it == tools_.end()) {
    return "错误：未找到名为 '" + name + "' 的工具";
  }

  try {
    nlohmann::json args = nlohmann::json::parse(arguments_json);
    return it->second->Execute(args);
  } catch (const nlohmann::json::parse_error&) {
    return "错误：提供的参数不是有效的 JSON 格式";
  } catch (const std::exception& e) {
    return "执行工具 '" + name + "' 时发生异常: " + std::string(e.what());
  }
}

nlohmann::json ToolRegistry::GetToolsSummary() const {
  nlohmann::json out = nlohmann::json::array();
  for (const auto& kv : tools_) {
    out.push_back({{"name", kv.second->Name()}, {"description", kv.second->Description()}});
  }
  return out;
}
