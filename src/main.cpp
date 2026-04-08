#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <httplib.h>
#include <nlohmann/json.hpp>
#include <yaml-cpp/yaml.h>
#include <curl/curl.h>

#include "tiny_agent.hpp"

namespace fs = std::filesystem;

namespace {
std::string ReadAllText(const std::string& path) {
  std::ifstream in(path);
  if (!in.is_open()) return "";
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string JsonSSE(const nlohmann::json& event) {
  return "data: " + event.dump() + "\n\n";
}

bool IsSafeFilename(const std::string& name) {
  return name.find("..") == std::string::npos && name.find('/') == std::string::npos &&
         name.find('\\') == std::string::npos;
}
}  // namespace

int main() {
  curl_global_init(CURL_GLOBAL_DEFAULT);

  const std::string config_path = "config.yaml";

  std::string api_key;
  std::string model = "gpt-4o-mini";
  std::string base_url = "https://api.openai.com/v1";

  if (fs::exists(config_path)) {
    try {
      YAML::Node cfg = YAML::LoadFile(config_path);
      if (cfg["llm"]) {
        YAML::Node llm = cfg["llm"];
        if (llm["api_key"]) api_key = llm["api_key"].as<std::string>();
        if (llm["model"]) model = llm["model"].as<std::string>();
        if (llm["base_url"]) base_url = llm["base_url"].as<std::string>();
      }
    } catch (const std::exception& e) {
      std::cerr << "Failed to parse config.yaml: " << e.what() << std::endl;
      return 1;
    }
  }

  if (api_key.empty()) {
    const char* env_key = std::getenv("OPENAI_API_KEY");
    if (env_key) api_key = env_key;
  }

  const std::string workspace_path = "./workspace";
  const std::string outputs_path = (fs::path(workspace_path) / "outputs").string();
  const std::string static_path = "./static";

  fs::create_directories(outputs_path);

  TinyAgent agent(workspace_path, api_key, base_url, model);

  httplib::Server svr;

  // Static directories for frontend assets and generated output files.
  svr.set_mount_point("/static", static_path);
  svr.set_mount_point("/outputs", outputs_path);

  svr.Get("/", [&](const httplib::Request&, httplib::Response& res) {
    const std::string body = ReadAllText((fs::path(static_path) / "index.html").string());
    if (body.empty()) {
      res.status = 404;
      res.set_content("index.html not found", "text/plain");
      return;
    }
    res.set_content(body, "text/html; charset=utf-8");
  });

  svr.Post("/api/chat", [&](const httplib::Request& req, httplib::Response& res) {
    std::string message;
    try {
      nlohmann::json body = nlohmann::json::parse(req.body);
      message = body.value("message", "");
    } catch (...) {
      res.status = 400;
      res.set_content(R"({"error":"invalid json"})", "application/json");
      return;
    }

    res.set_header("Cache-Control", "no-cache");
    res.set_header("Connection", "keep-alive");
    res.set_chunked_content_provider(
        "text/event-stream",
        [&, message](size_t, httplib::DataSink& sink) {
          bool sink_open = true;
          auto emit = [&](const nlohmann::json& event) {
            if (!sink_open) return;
            const std::string line = JsonSSE(event);
            if (!sink.write(line.data(), line.size())) {
              sink_open = false;
            }
          };

          try {
            agent.ChatStream(message, emit);
          } catch (const std::exception& e) {
            emit({{"type", "error"}, {"content", std::string("服务异常: ") + e.what()}});
          }

          sink.done();
          return false;
        });
  });

  svr.Get("/api/status", [&](const httplib::Request&, httplib::Response& res) {
    nlohmann::json out = {
        {"skills", agent.GetSkillsSummary()},
        {"tools", agent.GetToolsSummary()},
    };
    res.set_content(out.dump(), "application/json");
  });

  svr.Get("/api/memory", [&](const httplib::Request&, httplib::Response& res) {
    const std::string ltm = agent.GetLongTermMemory();

    nlohmann::json stats = {
        {"total_messages_in_window", static_cast<int>(agent.GetAllMessages().size())},
        {"has_long_term_memory", !ltm.empty()},
    };

    nlohmann::json out = {
        {"stats", stats},
        {"long_term_memory", ltm},
    };
    res.set_content(out.dump(), "application/json");
  });

  svr.Get("/api/history", [&](const httplib::Request&, httplib::Response& res) {
    nlohmann::json out = {
        {"messages", agent.GetAllMessages()},
        {"tokens", agent.GetTokens()},
    };
    res.set_content(out.dump(), "application/json");
  });

  svr.Get("/api/outputs", [&](const httplib::Request&, httplib::Response& res) {
    nlohmann::json files = nlohmann::json::array();

    if (fs::exists(outputs_path)) {
      for (const auto& entry : fs::directory_iterator(outputs_path)) {
        if (!entry.is_regular_file()) continue;

        auto ftime = entry.last_write_time();
        auto seconds = std::chrono::duration_cast<std::chrono::seconds>(ftime.time_since_epoch()).count();

        files.push_back({
            {"name", entry.path().filename().string()},
            {"size", static_cast<long long>(entry.file_size())},
            {"mtime", seconds},
        });
      }

      std::sort(files.begin(), files.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
        return a["mtime"].get<long long>() > b["mtime"].get<long long>();
      });
    }

    res.set_content(nlohmann::json{{"files", files}}.dump(), "application/json");
  });

  svr.Delete(R"(/api/outputs/(.+))", [&](const httplib::Request& req, httplib::Response& res) {
    const std::string filename = req.matches[1].str();

    if (!IsSafeFilename(filename)) {
      res.set_content(R"({"status":"error","message":"Invalid filename"})", "application/json");
      return;
    }

    const fs::path file_path = fs::path(outputs_path) / filename;
    if (!fs::exists(file_path) || !fs::is_regular_file(file_path)) {
      res.set_content(R"({"status":"error","message":"File not found"})", "application/json");
      return;
    }

    std::error_code ec;
    fs::remove(file_path, ec);
    if (ec) {
      res.set_content(nlohmann::json{{"status", "error"}, {"message", ec.message()}}.dump(), "application/json");
      return;
    }

    res.set_content(nlohmann::json{{"status", "success"}, {"message", "Deleted " + filename}}.dump(), "application/json");
  });

  svr.Post("/api/upload", [&](const httplib::Request& req, httplib::Response& res) {
    if (!req.has_file("file")) {
      res.status = 400;
      res.set_content(R"({"status":"error","message":"Missing file"})", "application/json");
      return;
    }

    const auto file = req.get_file_value("file");
    const fs::path path = fs::path(outputs_path) / file.filename;

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
      res.set_content(R"({"status":"error","message":"Cannot open destination"})", "application/json");
      return;
    }
    out << file.content;

    res.set_content(nlohmann::json{{"status", "success"}, {"filename", file.filename}}.dump(), "application/json");
  });

  svr.Post("/api/clear", [&](const httplib::Request&, httplib::Response& res) {
    agent.ClearMemory();
    res.set_content(R"({"status":"ok"})", "application/json");
  });

  std::cout << "Starting Tiny Agent C++ server on http://0.0.0.0:8000" << std::endl;
  svr.listen("0.0.0.0", 8000);
  curl_global_cleanup();
  return 0;
}
