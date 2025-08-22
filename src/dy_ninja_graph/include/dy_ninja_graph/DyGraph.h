// src/dy_ninja_graph/include/dy_ninja_graph/DyGraph.h
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace dy_ninja_graph {

/**
 * @brief Dynamic Ninja graph builder and executor
 *
 * Provides a programmatic interface for building and executing ninja build
 * graphs.
 *
 * Note: This class is not copyable or movable due to the underlying ninja state
 * management. Create instances where needed and use them in place.
 */
class DyGraph {
 public:
  /**
   * @brief Construct a new DyGraph object
   */
  DyGraph();

  /**
   * @brief Destroy the DyGraph object
   */
  ~DyGraph();

  /**
   * @brief Move constructor
   */
  DyGraph(DyGraph&& other) noexcept;

  /**
   * @brief Move assignment operator
   */
  DyGraph& operator=(DyGraph&& other) noexcept;

  static DyGraph fromState(const std::filesystem::path& path);
  static DyGraph fromNinjaFile(const std::filesystem::path& build_dir);
  static DyGraph fromProject(const std::filesystem::path& build_dir);

  /**
   * @brief Add a build rule
   *
   * @param rule_name Name of the rule
   * @param rule_command Command to execute
   * @throws std::runtime_error if rule already exists or command is invalid
   */
  void add_rule(const std::string& rule_name, const std::string& rule_command);

  /**
   * @brief Add a build edge (dependency relationship)
   *
   * @param edge_inputs Input files
   * @param edge_outputs Output files
   * @param rule_name Name of the rule to use
   * @throws std::runtime_error if rule not found or edge creation fails
   */
  void add_edge(const std::vector<std::string>& edge_inputs,
                const std::vector<std::string>& edge_outputs,
                const std::string& rule_name);

  /**
   * @brief Get dependencies for a target
   *
   * @param target Target to analyze
   * @return std::vector<std::string> List of dependencies
   * @throws std::runtime_error if target not found
   */
  [[nodiscard]] std::vector<std::string> get_dependencies(
      const std::string& target) const;

  void saveState(const std::filesystem::path& path) const;

  /**
   * @brief Build a target
   *
   * @param target Target to build
   * @throws std::runtime_error if build fails
   */
  void build(const std::string& target);

  /**
   * @brief Generate GraphViz DOT representation
   *
   * @param targets Targets to include (empty for all)
   * @return std::string DOT format string
   */
  [[nodiscard]] std::string generate_graphviz(
      const std::vector<std::string>& targets = {}) const;

  /**
   * @brief Create a visual graph representation
   *
   * @param filename Output image filename
   * @param targets Targets to include (empty for all)
   * @throws std::runtime_error if visualization generation fails
   */
  void visualize_graph(const std::string& filename,
                       const std::vector<std::string>& targets = {}) const;

  /**
   * @brief Export graph as PNG image
   *
   * @param filename Output PNG filename
   * @param targets Targets to include (empty for all)
   * @throws std::runtime_error if export fails
   */
  void export_graph_png(const std::string& filename,
                        const std::vector<std::string>& targets = {}) const;

  /**
   * @brief Clear build flags
   */
  void clear();

  /**
   * @brief Reset the entire graph
   */
  void reset();

 private:
  class Impl;
  DyGraph(std::unique_ptr<Impl> pimpl);
  std::unique_ptr<Impl> pimpl_;
};

} // namespace dy_ninja_graph