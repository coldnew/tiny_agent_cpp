#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Skill metadata loaded from SKILL.md files.
struct Skill {
  std::string name;
  std::string description;
  bool active = true;
  bool always_load = false;
  std::string path;
  std::string content;
};

// SkillsLoader discovers and parses skills under workspace/skills.
class SkillsLoader {
 public:
  explicit SkillsLoader(const std::string& workspace_dir);

  // Reload all skills from disk.
  void LoadAllSkills();

  // Build prompt block for always-loaded skills.
  std::string GetAlwaysSkillsPrompt() const;

  // Build prompt summary for optional skills.
  std::string BuildSkillsSummaryPrompt() const;

  // Summary for frontend status list.
  nlohmann::json GetSkillsSummary() const;

 private:
  // Parse a SKILL.md file with optional YAML frontmatter.
  Skill ParseSkillFile(const std::string& skill_name, const std::string& path) const;

  std::string skills_dir_;
  std::vector<Skill> skills_;
};
